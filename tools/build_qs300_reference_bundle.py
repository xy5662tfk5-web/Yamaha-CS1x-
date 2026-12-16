#!/usr/bin/env python3
"""Build a QS300 voice-bank audition bundle for the existing SWP00 RuntimeSession.

This is a diagnostic cross-model harness, not a native CS1x preset bank.
It reuses the existing RuntimeBundle, AWM2 sample/voice maps and SWP00 renderer.
Sample data comes from QS300 firmware/Wave ROM. The neutral 0x0800 SWP00 pitch
baseline is cross-checked against the verified SubCPU 0-cent LUT entry when a
full ROM set is supplied; voice/part tuning, control profiles, release speeds
and CS1x logical bus placement remain incomplete or evidence-gated.
"""
from __future__ import annotations

import argparse
import json
import pathlib
import struct
import zipfile
import zlib

from build_qs300_sample_map import (
    SampleBuildError,
    build_sample_map,
    calculate_sample_window,
    load_wave_rom_pair,
)
from audit_qs300_mame_rom_set import (
    Qs300RomAuditError,
    audit_qs300_rom_set,
)

PROFILE = (
    0x27, 0xFF, 0x00, 0x00, 0x80, 0x00, 0xFF, 0x00,
    0x03, 0x10, 0xFF, 0x00, 0xFF, 0xFF, 0x00, 0x00,
)
BANK_SIZE = 128
# Private selector namespace for cross-model QS300 audition. MSB 127 prevents
# the CS1x XG voice catalogue from imposing unrelated factory EL element counts
# on community QS300 voice records. This is not a Yamaha MIDI bank mapping.
TRANSPORT_BANK_MSB = 0x7F
TRANSPORT_EMPTY_BANK_LSB = 0x7F


class BundleBuildError(ValueError):
    pass


def checksum(data: bytes) -> int:
    return (-sum(data)) & 0x7F


def packet(data: list[int], high: int, middle: int, low: int) -> bytes:
    if len(data) > 0x7F or any(x < 0 or x > 0x7F for x in data):
        raise BundleBuildError("CS1x Performance SysEx data must be 7-bit")
    body = bytes([len(data), high, middle, low, *data])
    return bytes([0xF0, 0x43, 0x00, 0x4B, 0x00]) + body + bytes([checksum(body), 0xF7])


def midi_variable_length(value: int) -> bytes:
    if value < 0:
        raise BundleBuildError("MIDI delta time cannot be negative")
    buffer = [value & 0x7F]
    value >>= 7
    while value:
        buffer.insert(0, 0x80 | (value & 0x7F))
        value >>= 7
    return bytes(buffer)


def build_program_selection_audition_midi() -> bytes:
    """Create a Type-0 MIDI file that exercises bank/slot selection and keys."""
    events: list[bytes] = []

    def add(delta: int, message: bytes) -> None:
        events.append(midi_variable_length(delta) + message)

    # 120 BPM, 480 PPQ.
    add(0, bytes((0xFF, 0x51, 0x03, 0x07, 0xA1, 0x20)))
    selections = (
        (0, 0),    # bank 1, slot 1
        (0, 63),   # bank 1, slot 64
        (3, 32),   # bank 4, slot 33
        (7, 127),  # bank 8, slot 128
        (8, 63),   # bank 9, slot 64 (last playable slot)
    )
    for bank_index, program in selections:
        add(0, bytes((0xB0, 0x00, bank_index)))
        add(0, bytes((0xC0, program)))
        for note in (36, 60, 84):
            add(0, bytes((0x90, note, 100)))
        for index, note in enumerate((36, 60, 84)):
            add(480 if index == 0 else 0, bytes((0x80, note, 0)))
        add(240, bytes((0xB0, 0x7B, 0)))  # All Notes Off before the next slot

    add(0, bytes((0xFF, 0x2F, 0x00)))
    track = b"".join(events)
    return (
        b"MThd" + struct.pack(">IHHH", 6, 0, 1, 480)
        + b"MTrk" + struct.pack(">I", len(track)) + track
    )


def make_performance_record(
    name: str, bank_lsb: int, program_slot: int, *, active: bool = True
) -> bytes:
    """Make one seven-packet CS1x Performance selector wrapper.

    The wrapper is only a transport mechanism for QS300 community voice rows.
    It uses private bank MSB 127 so the shared RuntimeSession does not confuse
    the QS300 element list with the CS1x/XG factory voice EL catalogue. Empty
    tail slots receive an active but deliberately unmapped sentinel selector,
    making them unavailable rather than falsely appearing playable.
    """
    safe_name = name.strip()[:8].encode("ascii", "replace")[:8].ljust(8, b" ")
    common = [0x40] * 0x2E
    common[:8] = list(safe_name)
    common[8] = 0x12
    common[9] = 0x64
    common[41:46] = [0, 0x65, 0x09, 0x07, 0x01]

    fx = [0] * 0x15
    fx[0:6] = [1, 0, 0x41, 0, 5, 0]
    fx[19:21] = [0x40, 0x30]

    controls = [0x40] * 9
    controls[0:4] = [0x40, 0x0A, 0, 0x42]
    controls[7:9] = [1, 0x32]

    result = bytearray()
    result.extend(packet(common, 0x70, program_slot, 0))
    result.extend(packet(fx, 0x70, program_slot, 0x30))
    result.extend(packet(controls, 0x70, program_slot, 0x50))

    for layer in range(4):
        data = [0x40] * 0x29
        is_primary = layer == 0
        if is_primary and active:
            layer_bank_lsb = bank_lsb
            layer_program = program_slot
            receives_notes = True
        elif is_primary:
            # The slot exists structurally but must be disabled by the loader's
            # voice-zone compatibility check. No matching sentinel zone exists.
            layer_bank_lsb = TRANSPORT_EMPTY_BANK_LSB
            layer_program = program_slot
            receives_notes = True
        else:
            layer_bank_lsb = bank_lsb
            layer_program = 0
            receives_notes = False

        data[0:8] = [
            TRANSPORT_BANK_MSB, layer_bank_lsb, layer_program,
            1, 0x40, 0x08, 0, 0x64
        ]
        # Every layer spans the complete MIDI keyboard; original per-element
        # note/velocity splits are retained independently in voices.psv.
        data[11] = 0
        data[12] = 0x7F
        data[22] = 1 if receives_notes else 0
        data[27:32] = [1, 0x7F, 0x40, 0x40, 3]
        data[35] = 0x40
        data[40] = 0x40
        result.extend(packet(data, 0x71 + layer, program_slot, 0))

    if len(result) != 317:
        raise BundleBuildError(f"Performance wrapper has {len(result)} bytes; expected 317")
    return bytes(result)


def build_voice_and_sample_maps(
    catalog: dict,
    sample_report: dict,
    wave_rom_size: int,
) -> tuple[str, str, dict]:
    """Create evidence-tagged samples.psv and voices.psv.

    QS300 element Address Offset is applied to the descriptor's pre-loop count,
    not to the physical sample byte address. Sample rows are deduplicated by
    (descriptor index, Address Offset) because two elements can use the same
    sample with different attack/pre-loop positions.
    """
    if catalog.get("schema") != "qs300_voice_catalog_v1":
        raise BundleBuildError("Voice catalogue must use qs300_voice_catalog_v1")

    descriptors = {
        int(d["descriptor_index"]): d
        for d in sample_report.get("descriptors", [])
    }
    if not descriptors:
        raise BundleBuildError("Sample map contains no decoded descriptors")

    groups = sample_report.get("wave_groups_by_number", {})
    sample_rows: dict[str, str] = {}
    zone_lines = [
        "# QS300 community voice database mapped to the shared AWM2 RuntimeBundle schema.",
        "# Private experimental selector namespace: MSB 127, LSB is transport bank index; not Yamaha XG/CS1x MIDI banks.",
        "# Root pitch 0x0800 is the neutral LUT entry when full ROM-set audit is attached; voice/part tuning and 16-register profile are not fully ported.",
        "# V3: id|bankMSB|bankLSB|program|keyLow|keyHigh|velLow|velHigh|rootKey|fineTuneCents|rootPitchWord|sampleId|evidence|source|controlEvidence|controlSource|r0..r15|elementIndex",
    ]
    used_sample_ids: set[str] = set()
    missing_groups = []
    missing_descriptors = []
    no_key_overlap = []
    profiles = [f"0x{x:02X}" for x in PROFILE]
    zone_count = 0
    active_elements = 0

    voices = catalog.get("voices", [])
    if not voices:
        raise BundleBuildError("Voice catalogue is empty")

    for voice_index, voice in enumerate(voices):
        bank_index = voice_index // BANK_SIZE
        slot = voice_index % BANK_SIZE
        if bank_index > 0x7F:
            raise BundleBuildError("QS300 voice catalogue exceeds 128 transport banks")
        program_number = slot + 1

        for element in voice.get("elements", []):
            active_elements += 1
            wave_number = int(element["wave_number"])
            descriptor_indices = groups.get(str(wave_number))
            if descriptor_indices is None:
                missing_groups.append({
                    "voice": voice.get("name"),
                    "element": element.get("element"),
                    "wave_number": wave_number,
                })
                continue

            element_address_offset = int(element.get("address_offset_raw", 0))
            for descriptor_index in descriptor_indices:
                descriptor_index = int(descriptor_index)
                sample = descriptors.get(descriptor_index)
                if sample is None:
                    missing_descriptors.append({
                        "voice": voice.get("name"),
                        "wave_number": wave_number,
                        "descriptor_index": descriptor_index,
                    })
                    continue

                low = max(int(element["key_low"]), int(sample["key_low"]))
                high = min(int(element["key_high"]), int(sample["key_high"]))
                if low > high:
                    continue

                # QS300 routine 0x00B8BC subtracts the element Address Offset
                # from the pre-loop sample count, flooring it at zero.
                adjusted_preloop = max(
                    0, int(sample["pre_loop_samples"]) - element_address_offset
                )
                descriptor_for_window = dict(sample)
                descriptor_for_window["attack_samples"] = adjusted_preloop
                window = calculate_sample_window(descriptor_for_window)
                start = int(window["data_address"])
                end = start + int(window["encoded_byte_length"])
                if start < 0 or end > wave_rom_size:
                    raise BundleBuildError(
                        f"QS300 descriptor {descriptor_index} + element Address Offset "
                        f"0x{element_address_offset:X} produces out-of-ROM span "
                        f"[0x{start:X},0x{end:X})"
                    )

                sample_id = (
                    f"qs300-sample-{descriptor_index:04d}-ao{element_address_offset:04X}"
                )
                if sample_id not in sample_rows:
                    sample_source = (
                        f"QS300 xq056e0.ic09 descriptor {descriptor_index}, Wave Number "
                        f"{wave_number}; element Address Offset 0x{element_address_offset:X}; "
                        "descriptor format/address decoded from QS300 firmware; CS1x bus is hypothesis"
                    )
                    sample_rows[sample_id] = "|".join([
                        sample_id,
                        f"QS300 WN{wave_number:03d} desc {descriptor_index:04d} AO {element_address_offset:04X}",
                        f"0x{start:06X}",
                        f"0x{int(window['encoded_byte_length']):X}",
                        f"0x{int(window['loop_anchor_address']):06X}",
                        str(adjusted_preloop),
                        str(int(sample["loop_samples"])),
                        str(sample["format_name"]),
                        f"0x{int(sample['format_control']):02X}",
                        "hypothesis",
                        sample_source,
                    ])
                used_sample_ids.add(sample_id)

                note_shift = int(element["note_shift_raw"]) - 64
                detune = int(element["detune_raw"]) - 64
                root = max(0, min(127, int(sample["root_key"]) - note_shift))
                fine = int(sample["fine_tune_cents"]) + detune
                zone_id = (
                    f"qs300-b{bank_index:02d}-p{program_number:03d}-"
                    f"e{int(element['element']) - 1}-s{descriptor_index:04d}-"
                    f"ao{element_address_offset:04X}"
                )
                voice_name = str(voice.get("name", "QS300 voice")).replace("|", "/")
                zone_source = (
                    f"QS300 community voice {voice_name}; Element {element['element']}; "
                    f"Wave Number {wave_number}; descriptor {descriptor_index}; "
                    "QS300 sample directory confirmed; neutral pitch LUT entry verified when full ROM audit is attached; voice/part tuning and controls incomplete"
                )
                fields = [
                    zone_id, str(TRANSPORT_BANK_MSB), str(bank_index), str(program_number),
                    str(low), str(high),
                    str(int(element["velocity_low"])), str(int(element["velocity_high"])),
                    str(root), str(fine), "0x0800", sample_id,
                    "hypothesis", zone_source,
                    "hypothesis", "QS300 voice-control conversion not fully ported; provisional dry profile",
                    *profiles, str(int(element["element"]) - 1)
                ]
                if len(fields) != 33:
                    raise BundleBuildError(
                        f"Voice zone has {len(fields)} fields, expected 33"
                    )
                zone_lines.append("|".join(fields))
                zone_count += 1

            if not any(
                max(int(element["key_low"]), int(descriptors[int(di)]["key_low"]))
                <= min(int(element["key_high"]), int(descriptors[int(di)]["key_high"]))
                for di in descriptor_indices if int(di) in descriptors
            ):
                no_key_overlap.append({
                    "voice": voice.get("name"),
                    "element": element.get("element"),
                    "wave_number": wave_number,
                })

    if missing_groups:
        raise BundleBuildError(f"{len(missing_groups)} active elements have no Wave Number group")
    if missing_descriptors:
        raise BundleBuildError(f"{len(missing_descriptors)} directory pointers have no sample descriptor")
    if no_key_overlap:
        raise BundleBuildError(f"{len(no_key_overlap)} active elements have no descriptor/key-zone overlap")
    if not zone_count or not sample_rows:
        raise BundleBuildError("No playable voice zones were produced")

    sample_lines = [
        "# QS300 AWM2 descriptor-derived SWP00 sample records.",
        "# Address Offset variants are separate records; all evidence is hypothesis for CS1x bus use.",
        "# id|name|dataAddress|encodedByteLength|loopAnchorAddress|preLoopSamples|loopSamples|format|formatControl|evidence|sourceNote",
        *sample_rows.values(),
    ]
    return "\n".join(sample_lines) + "\n", "\n".join(zone_lines) + "\n", {
        "voice_count": len(voices),
        "active_element_count": active_elements,
        "zone_count": zone_count,
        "sample_record_count": len(sample_rows),
        "sample_ids_referenced": len(used_sample_ids),
        "transport_banks": (len(voices) + BANK_SIZE - 1) // BANK_SIZE,
        "transport_bank_msb": TRANSPORT_BANK_MSB,
        "transport_selector_semantics": "private experimental namespace; does not alias CS1x XG factory selectors",
        "missing_wave_groups": 0,
        "missing_descriptor_records": 0,
        "elements_without_key_overlap": 0,
    }


def build_bundle(catalog: dict, directory: dict, wave_rom_source: pathlib.Path,
                 output: pathlib.Path, *, dsp_preview: str = "off",
                 dsp_preview_mix: int = 28,
                 qs300_rom_set: pathlib.Path | None = None) -> dict:
    if dsp_preview not in ("off", "room", "hall", "chorus", "hall_chorus"):
        raise BundleBuildError("DSP preview must be off, room, hall, chorus or hall_chorus")
    if not 0 <= dsp_preview_mix <= 60:
        raise BundleBuildError("DSP preview mix must be in 0..60 percent")
    wave_rom, wave_meta = load_wave_rom_pair(wave_rom_source)

    # Optional full-set mode binds the Wave ROM and extracted AWM2 directory
    # to one exact MAME QS300 ZIP. CPU ROMs remain source evidence, never
    # substitute CS1x firmware or enter the CS1x runtime's CPU model.
    rom_set_audit = None
    if qs300_rom_set is not None:
        try:
            rom_set_audit = audit_qs300_rom_set(qs300_rom_set)
        except (Qs300RomAuditError, OSError) as exception:
            raise BundleBuildError(f"QS300 MAME ROM-set audit failed: {exception}") from exception

        source_rom = directory.get("source_rom")
        if not isinstance(source_rom, dict) or not isinstance(source_rom.get("raw"), dict):
            raise BundleBuildError(
                "AWM2 directory JSON must include source_rom.raw from extract_qs300_awm2_tables.py"
            )
        subcpu_load = rom_set_audit["regions"]["subcpu"]["loads"][0]
        expected_raw = subcpu_load["raw_fingerprint"]
        expected_loaded = rom_set_audit["regions"]["subcpu"]["image_fingerprint"]
        if source_rom["raw"].get("crc32", "").upper() != expected_raw["crc32"] or \
           source_rom["raw"].get("sha1", "").lower() != expected_raw["sha1"].lower():
            raise BundleBuildError(
                "AWM2 directory was not extracted from the SubCPU ROM in --qs300-rom-set"
            )
        if source_rom.get("normalized_sha256", "").lower() != expected_loaded["sha256"].lower():
            raise BundleBuildError(
                "Normalized AWM2 directory source does not match the audited QS300 SubCPU region"
            )

        wave_region = rom_set_audit["regions"]["swp00"]["image_fingerprint"]
        if wave_meta.get("crc32", "").upper() != wave_region["crc32"] or \
           wave_meta.get("sha1", "").lower() != wave_region["sha1"].lower():
            raise BundleBuildError(
                "Wave ROM source is not the SWP00 region from --qs300-rom-set"
            )
        if not isinstance(rom_set_audit.get("pitch_curve"), dict) or not \
           rom_set_audit["pitch_curve"].get("verified_all_entries"):
            raise BundleBuildError(
                "Full QS300 ROM-set audit did not verify the SubCPU cents-to-pitch LUT"
            )
        if not isinstance(rom_set_audit.get("meg_register_index_tables"), dict) or not \
           isinstance(rom_set_audit.get("meg_effect_parameter_maps"), dict):
            raise BundleBuildError(
                "Full QS300 ROM-set audit did not attach SubCPU MEG register/effect lookup metadata"
            )

    _, sample_report = build_sample_map(directory, wave_rom)
    sample_report["wave_groups_by_number"] = {
        str(int(group["wave_number"])): [
            int(d["descriptor_index"]) for d in group.get("descriptors", [])
        ]
        for group in directory.get("wave_groups", [])
    }
    samples_psv, voices_psv, voice_summary = build_voice_and_sample_maps(
        catalog, sample_report, len(wave_rom)
    )

    output.mkdir(parents=True, exist_ok=True)
    banks_dir = output / "banks"
    banks_dir.mkdir(parents=True, exist_ok=True)
    for stale in banks_dir.glob("*.bank"):
        stale.unlink()

    (output / "wave1.bin").write_bytes(wave_rom)
    (output / "samples.psv").write_text(samples_psv, encoding="utf-8")
    (output / "voices.psv").write_text(voices_psv, encoding="utf-8")
    midi_audition = build_program_selection_audition_midi()
    (output / "QS300-RuntimeBundle-Program-Selection-Audition.mid").write_bytes(
        midi_audition
    )

    voices = catalog.get("voices", [])
    bank_count = (len(voices) + BANK_SIZE - 1) // BANK_SIZE
    for bank_index in range(bank_count):
        bank_bytes = bytearray()
        for slot in range(BANK_SIZE):
            voice_index = bank_index * BANK_SIZE + slot
            active = voice_index < len(voices)
            voice_name = str(voices[voice_index].get("name", "Empty")) if active else "Empty"
            bank_bytes.extend(
                make_performance_record(voice_name, bank_index, slot, active=active)
            )
        if len(bank_bytes) != BANK_SIZE * 317:
            raise BundleBuildError("Generated Performance bank is not 128 × 317 bytes")
        bank_name = f"{bank_index + 1:02d}_QS300_Reference_{bank_index + 1:02d}.bank"
        (banks_dir / bank_name).write_bytes(bank_bytes)

    total_performance_slots = bank_count * BANK_SIZE
    playable_performance_slots = len(voices)
    unavailable_performance_slots = total_performance_slots - playable_performance_slots
    bank_map = {
        "schema": "qs300_experimental_performance_bank_map_v1",
        "transport_bank_msb": TRANSPORT_BANK_MSB,
        "transport_bank_semantics": "private internal selector namespace, not Yamaha CS1x/XG factory bank mapping",
        "external_performance_midi": {
            "cc0": "selects sorted RuntimeBundle bank-directory index 0..N-1",
            "program_change": "selects slot 1..128 using MIDI values 0..127",
            "note": "CC0 is a RuntimeBundle library-navigation extension; it is not the original CS1x factory Bank Select map."
        },
        "banks": [
            {
                "bank_index": bank_index,
                "bank_lsb": bank_index,
                "file": f"{bank_index + 1:02d}_QS300_Reference_{bank_index + 1:02d}.bank",
                "slot_count": BANK_SIZE,
                "playable_slot_count": max(0, min(BANK_SIZE, playable_performance_slots - bank_index * BANK_SIZE)),
                "unavailable_slot_count": BANK_SIZE - max(0, min(BANK_SIZE, playable_performance_slots - bank_index * BANK_SIZE)),
                "program_slot_range": [1, BANK_SIZE]
            }
            for bank_index in range(bank_count)
        ],
        "summary": {
            "bank_count": bank_count,
            "performance_slots": total_performance_slots,
            "playable_slots": playable_performance_slots,
            "unavailable_slots": unavailable_performance_slots
        }
    }
    (output / "performance-bank-map.json").write_text(
        json.dumps(bank_map, indent=2) + "\n", encoding="utf-8"
    )
    range_audit = {
        "status": "all generated QS300 transport Performance layers cover MIDI 0..127",
        "bank_files": bank_count,
        "performance_slots": total_performance_slots,
        "layer_packets": total_performance_slots * 4,
        "key_limit_low": 0,
        "key_limit_high": 127,
        "playable_slots": playable_performance_slots,
        "unavailable_slots": unavailable_performance_slots,
        "unavailable_slot_policy": "primary layer uses an unmapped sentinel selector; RuntimeSession marks the slot unavailable",
        "yamaha_sysex_checksums": "computed by the generator for every packet"
    }
    (output / "performance-note-range-audit.json").write_text(
        json.dumps(range_audit, indent=2) + "\n", encoding="utf-8"
    )

    validation_report = {
        "status": "structurally_validated QS300 MAME SWP00 RuntimeBundle; experimental cross-model audition",
        "wave_rom1": wave_meta,
        "wave_rom2": {"status": "NO_DUMP", "placeholder_file_written": False},
        "voice_count": len(voices),
        "active_elements": voice_summary["active_element_count"],
        "voice_zone_count": voice_summary["zone_count"],
        "sample_record_count": voice_summary["sample_record_count"],
        "descriptor_count": sample_report["summary"]["descriptor_count"],
        "banks": bank_count,
        "performance_slots": total_performance_slots,
        "playable_performance_slots": playable_performance_slots,
        "unavailable_performance_slots": unavailable_performance_slots,
        "sample_spans_outside_wave_rom": sample_report["summary"]["invalid_span_count"],
        "sample_zone_missing_sample_refs": 0,
        "transport_selector_bank_msb": TRANSPORT_BANK_MSB,
        "midi_key_window": [0, 127],
        "dsp_preview": dsp_preview,
        "midi_audition": {
            "file": "QS300-RuntimeBundle-Program-Selection-Audition.mid",
            "bank_select_cc0_messages": 5,
            "program_change_messages": 5,
            "note_on_events": 15,
            "note_off_events": 15
        },
        "runtime_loader_execution_tested": False,
        "native_meg_dsp": "not restored; ROM MEG index/effect maps are analysis metadata only",
        "limitations": [
            "QS300 community voice database, not Yamaha factory voice ROM",
            "QS300 Wave ROM1 is a MAME content match; CS1x IC20 physical readback and bus decode remain unverified",
            "CS1x IC21 remains NO_DUMP",
            "Root pitch and 16-byte SWP00 voice control profile are provisional",
            "Native QS300/CS1x MEG runtime coefficients are not restored",
            "release_by_layer and release_by_part are provisional experimental values"
        ]
    }
    (output / "validation-report.json").write_text(
        json.dumps(validation_report, indent=2) + "\n", encoding="utf-8"
    )
    (output / "runtime-bundle-validation.json").write_text(
        json.dumps(validation_report, indent=2) + "\n", encoding="utf-8"
    )

    manifest = (
        "format=CS1X_RUNTIME_BUNDLE_V3\n"
        "wave_rom_1=wave1.bin\n"
        f"wave_rom_1_crc32=0x{wave_meta['crc32']}\n"
        "wave_rom_2=NO_DUMP\n"
        "wave_rom_2_crc32=NO_DUMP\n"
        "performance=banks\n"
        "wave_windows=wave_windows.psv\n"
        "samples=samples.psv\n"
        "voices=voices.psv\n"
        "release_by_layer=0x35,0x35,0x35,0x35\n"
        "release_by_part=" + ",".join(["0x35"] * 16) + "\n"
        + ("" if dsp_preview == "off" else
           f"dsp_preview={dsp_preview}\n"
           f"dsp_preview_mix={dsp_preview_mix}\n"
           "dsp_preview_provenance=software_preview_post_swp00_not_native_meg\n")
    )
    (output / "runtime.ini").write_text(manifest, encoding="utf-8")
    (output / "wave_windows.psv").write_text(
        "# QS300 Wave ROM1 reference window; not a CS1x board trace.\n"
        "# chip|busBase|chipOffset|length|evidence|sourceNote\n"
        "wave1|0x000000|0x000000|0x400000|hypothesis|QS300/MU50 shared 4-MiB ROM reference; CS1x IC20 bus decode unverified\n",
        encoding="utf-8",
    )
    summary = {
        "status": "QS300 Reference Runtime Bundle; experimental cross-model audition",
        "origin_model": "Yamaha QS300",
        "rom": wave_meta,
        "mame_wave_rom_source": wave_meta,
        "mame_qs300_rom_set_audit": rom_set_audit,
        "qs300_pitch_curve": (rom_set_audit or {}).get("pitch_curve"),
        "qs300_meg_register_index_tables": (rom_set_audit or {}).get("meg_register_index_tables"),
        "qs300_meg_effect_parameter_maps": (rom_set_audit or {}).get("meg_effect_parameter_maps"),
        "voice_catalog": {
            "voices": len(voices),
            "active_elements": catalog["summary"]["active_element_count"],
            "wave_numbers": catalog["summary"]["wave_number_count"],
        },
        "sample_map": sample_report["summary"],
        "voice_map": voice_summary,
        "performance_banks": bank_count,
        "performance_slots": total_performance_slots,
        "playable_performance_slots": playable_performance_slots,
        "unavailable_performance_slots": unavailable_performance_slots,
        "performance_layer_note_range": range_audit,
        "performance_bank_map": bank_map,
        "unused_wave2": {
            "status": "NO_DUMP",
            "capacity_bytes": 0x80000,
            "placeholder_file_written": False,
        },
        "bus_map": "hypothesis: Wave ROM1 at SWP00 0x000000; CS1x chip-select/address decode not confirmed",
        "root_pitch": (
            "0x0800 is the neutral SWP00 pitch word and matches the 0-cent entry "
            "of the verified QS300 SubCPU pitch LUT; sample/element root, fine tune "
            "and shift are applied. Full QS300 H8 voice/part tuning accumulation, "
            "exponent normalization and positive-octave mode bounds remain incomplete."
            if rom_set_audit is not None else
            "0x0800 neutral SWP00 baseline; QS300 ROM pitch LUT has not been source-audited in this bundle."
        ),
        "voice_controls": "shared provisional dry profile; QS300 H8 AEG/FEG/LFO/mixer conversion still being traced",
        "selector_transport": (
            "private bank MSB 127 prevents collision with CS1x XG factory element-count metadata; "
            "RuntimeBundle directory bank indexes are selected with CC0 0..N-1 and slots with Program Change 0..127. "
            "This is an experimental library-navigation extension, not Yamaha CS1x factory Bank Select mapping."
        ),
        "midi_audition": {
            "file": "QS300-RuntimeBundle-Program-Selection-Audition.mid",
            "bank_select_cc0_messages": 5,
            "program_change_messages": 5,
            "note_on_events": 15,
            "note_off_events": 15,
            "bank_indexes": [0, 3, 7, 8],
            "notes": [36, 60, 84]
        },
        "dsp_preview": {
            "preset": dsp_preview,
            "wet_percent": dsp_preview_mix if dsp_preview != "off" else 0,
            "implementation": "software post-SWP00 preview; not native MEG" if dsp_preview != "off" else "off",
        },
        "warnings": [
            "This is not a CS1x factory PRE bank or an authentic QS300 machine emulator.",
            "Voice SysEx records are community-collected QS300 sounds, not Yamaha factory voice ROM.",
            "QS300 Wave Number directory and the 4-MiB Wave ROM bytes are firmware-derived/reference-matched.",
            ("The 1,201-entry QS300 cents-to-mantissa LUT is verified against xq056e0.ic09. "
             "Full H8 voice/part tuning accumulation and final exponent/mode bounds are not yet ported."
             if rom_set_audit is not None else
             "QS300 pitch LUT provenance is not attached to this bundle."),
            ("QS300 MEG ROM index/effect-parameter tables are attached, but runtime coefficient values and a complete MEG image are not extracted."
             if rom_set_audit is not None else
             "QS300 MEG ROM index/effect-parameter maps are not attached to this bundle."),
            "The 16 SWP00 channel-control bytes, release speeds and logical CS1x bus placement remain hypothesis-only.",
            "Unused slots in the final bank use an unmapped sentinel selector and are reported unavailable by RuntimeSession.",
            "All synthetic transport Performance layer key windows are 0..127; original per-element AWM2 key/velocity splits remain intact.",
            (f"Software DSP Preview {dsp_preview} at {dsp_preview_mix}% wet is post-SWP00 only, not a native MEG coefficient image."
             if dsp_preview != "off" else
             "DSP Preview is OFF so the initial audition isolates the SWP00/Wave ROM sample path."),
            "Do not mix this reference bundle with an evidence-verified CS1x runtime bundle."
        ]
    }
    if rom_set_audit is not None:
        (output / "qs300-romset-audit.json").write_text(
            json.dumps(rom_set_audit, indent=2) + "\n", encoding="utf-8"
        )
    (output / "bundle-manifest.json").write_text(
        json.dumps(summary, indent=2) + "\n", encoding="utf-8"
    )
    (output / "README.txt").write_text(
        "# QS300 Reference Runtime Bundle — experimental\n\n"
        "This bundle uses the existing AWM2 RuntimeSession and SWP00 renderer as a diagnostic host for QS300 voice data. "
        "The SWP00 4-MiB Wave ROM input may come from any content-verified MAME QS300/EOS B900, MU50, MU10, DB50XG or DB60XG ROM layout. "
        "It is not a native QS300 machine emulation and is not a CS1x factory bank.\n\n"
        f"- {len(voices)} QS300 community voice records\n"
        f"- {voice_summary['zone_count']} note/velocity/element zones\n"
        f"- {voice_summary['sample_record_count']} descriptor + Address Offset sample records\n"
        f"- {sample_report['summary']['descriptor_count']} QS300 firmware sample descriptors\n"
        f"- 4-MiB MAME SWP00 Wave ROM source: {wave_meta['layout_id']} ({', '.join(wave_meta['members'])}), CRC32 {wave_meta['crc32']}\n"
        + (f"- DSP Preview: {dsp_preview} at {dsp_preview_mix}% wet, post-SWP00 only; not native MEG.\n"
           if dsp_preview != "off" else
           "- DSP Preview is OFF: initial audition isolates the SWP00/Wave ROM signal.\n")
        + "- Synthetic selector namespace uses bank MSB 127 so QS300 community element lists are not compared with unrelated CS1x XG factory EL counts.\n"
        + f"- {playable_performance_slots} playable transport slots / {total_performance_slots} total slots across {bank_count} banks; empty tail slots are unavailable, not silent-but-selectable.\n"
        + "- MIDI Performance library navigation: CC0 = sorted bank index 0..N-1; Program Change = slot 1..128. This is a RuntimeBundle extension, not an official Yamaha factory bank map.\n"
        + "- Every generated Performance layer covers MIDI notes 0..127; authentic AWM2 element key/velocity splits are preserved in voices.psv.\n"
        + "- QS300-RuntimeBundle-Program-Selection-Audition.mid demonstrates CC0/Program Change navigation and low/mid/high notes.\n"
        + ("- Pitch LUT: 1,201 QS300 SubCPU ROM entries verified; 0-cent baseline is 0x0800. Full H8 tuning/exponent/mode path is not yet ported.\n"
           if rom_set_audit is not None else
           "- Pitch LUT source audit is not attached to this bundle.\n")
        + ("- QS300 MEG ROM index/effect maps attached; runtime RAM coefficient values and a complete MEG image are not included.\n"
           if rom_set_audit is not None else
           "- QS300 MEG lookup metadata is not attached.\n")
        + "- 16-register voice-control profile, release speeds and CS1x SWP00 bus placement remain provisional.\n"
        "- IC21 / Wave ROM2 is NO_DUMP (512 KiB); no placeholder bytes or file are created or mapped.\n\n"
        "Standalone: File -> Load Experimental Reference Runtime Bundle... and select this directory.\n"
        "AU: set CS1X_RUNTIME_BUNDLE to this directory or install its contents in "
        "~/Library/Application Support/Yamaha CS1x/RuntimeBundle/ and restart Logic.\n"
        "Bank/program selection: CC0 selects sorted RuntimeBundle bank index 0..8; Program Change 0..127 selects slot 1..128. This is an experimental RuntimeBundle library extension, not Yamaha factory Bank Select.\n\n"
        "DSP Preview is OFF; QS300 ROM MEG register maps are included as analysis only. Native runtime MEG coefficients are not restored yet.\n"
        "The Wave ROM bus window, root-pitch tuning and 16-byte SWP00 voice-control profile are hypothesis-only for CS1x.\n"
        "The release_by_layer and release_by_part values are provisional audition values.\n"
        "Run Install-QS300-Experimental-RuntimeBundle.command for AU installation (the script backs up an existing RuntimeBundle).\n"
        "Standalone: File -> Load Experimental Reference Runtime Bundle... and choose this folder.\n"
        "Logic/AU: install to Application Support, restart Logic, then use the Performance preset list.\n"
        "Use 44.1 kHz audio. This package is cross-model experimental data, not verified CS1x factory ROM.\n"
        "Do not mix this package with an evidence-verified CS1x runtime.\n",
        encoding="utf-8",
    )
    readme_ru = """YAMAHA CS1x — ЭКСПЕРИМЕНТАЛЬНЫЙ QS300 RUNTIMEBUNDLE

Это cross-model audition bundle: реальный 4-МиБ Wave ROM из MAME QS300 и
AWM2-каталог, извлечённый из matching SubCPU ROM. Это не заводской CS1x ROM
и не полная эмуляция QS300.

Содержимое: wave1.bin, samples.psv, voices.psv, 9 банков Performance,
runtime.ini, wave_windows.psv, ROM/pitch/MEG аудиты и MIDI-файл выбора программ.

ПРОГРАММЫ:
- 9 банков, 1 152 структурных слота.
- 1 088 доступных QS300 community voices.
- 64 хвостовых слота банка 9 помечены недоступными.
- В Performance: CC0 = индекс банка RuntimeBundle 0..8; Program Change 0..127
  выбирает слот 1..128. Это экспериментальное расширение, не factory Bank Select.
- Каждый Performance layer имеет диапазон MIDI 0..127; AWM2 split-зоны сохранены.

LOGIC/AU: закрой Logic, запусти Install-QS300-Experimental-RuntimeBundle.command,
затем перезапусти Logic. Предыдущий RuntimeBundle будет сохранён в backup.
STANDALONE: File -> Load Experimental Reference Runtime Bundle... и выбери
папку, в которой расположен runtime.ini.
Используй 44,1 кГц.

IC21/Wave ROM2 остаётся NO_DUMP; никакого fake-файла нет. Окно Wave ROM1
для CS1x и 16-byte voice-control/release профили остаются hypothesis/provisional.
Pitch LUT QS300 подтверждена, но полный H8 tuning path ещё не перенесён.
MEG ROM index/effect таблицы приложены для анализа, однако runtime DSP
coefficients и полный native MEG image не восстановлены. DSP Preview выключен.

Не смешивай этот пакет с evidence-verified CS1x RuntimeBundle.
Подробности: validation-report.json, qs300-romset-audit.json,
qs300-meg-rom-table-audit.json и runtime-bundle-validation.json.
"""
    (output / "README-RU.txt").write_text(readme_ru, encoding="utf-8")

    if rom_set_audit is not None:
        (output / "pitch-curve-audit.json").write_text(
            json.dumps(rom_set_audit["pitch_curve"], indent=2) + "\n",
            encoding="utf-8"
        )
        meg_audit = {
            "format": "YAMAHA_QS300_SUBCPU_MEG_ROM_TABLE_AUDIT_V1",
            "source_rom_set": "MAME qs300.zip",
            "source_rom": rom_set_audit["regions"]["subcpu"]["loads"][0]["raw_fingerprint"],
            "meg_register_index_tables": rom_set_audit["meg_register_index_tables"],
            "meg_effect_parameter_maps": rom_set_audit["meg_effect_parameter_maps"],
            "runtime_coefficients_extracted": False,
            "complete_meg_image_extracted": False,
            "note": "Static ROM lookup/index evidence only; live SubCPU RAM coefficients are not reconstructed."
        }
        (output / "qs300-meg-rom-table-audit.json").write_text(
            json.dumps(meg_audit, indent=2) + "\n",
            encoding="utf-8"
        )

    write_macos_installer(output)
    return summary


def write_macos_installer(output: pathlib.Path) -> None:
    script = """#!/bin/bash
set -euo pipefail
SOURCE_DIR="$(cd "$(dirname "$0")" && pwd)"
RUNTIME_INI="$SOURCE_DIR/runtime.ini"
DEST="$HOME/Library/Application Support/Yamaha CS1x/RuntimeBundle"

fail() { echo "Install preflight failed: $*" >&2; exit 1; }

[[ -f "$RUNTIME_INI" ]] || fail "runtime.ini is missing."
[[ -f "$SOURCE_DIR/wave1.bin" ]] || fail "wave1.bin is missing."
[[ -f "$SOURCE_DIR/samples.psv" && -f "$SOURCE_DIR/voices.psv" ]] || fail "samples.psv or voices.psv is missing."
[[ -d "$SOURCE_DIR/banks" ]] || fail "banks/ directory is missing."

grep -qx 'format=CS1X_RUNTIME_BUNDLE_V3' "$RUNTIME_INI" || fail "unsupported RuntimeBundle format."
grep -qx 'wave_rom_2=NO_DUMP' "$RUNTIME_INI" || fail "wave_rom_2 must remain NO_DUMP."
grep -qx 'wave_rom_2_crc32=NO_DUMP' "$RUNTIME_INI" || fail "wave_rom_2_crc32 must remain NO_DUMP."
grep -qx 'performance=banks' "$RUNTIME_INI" || fail "performance must point to banks."
[[ "$(wc -c < "$SOURCE_DIR/wave1.bin" | tr -d ' ')" == "4194304" ]] || fail "wave1.bin is not 4 MiB."

if find "$SOURCE_DIR" -type f \\( -iname 'wave2.bin' -o -iname '*ic21*' \\) | grep -q .; then
  fail "a Wave ROM2/IC21 placeholder or unverified image is present."
fi

BANK_COUNT="$(find "$SOURCE_DIR/banks" -maxdepth 1 -type f \\( -iname '*.bank' -o -iname '*.syx' -o -iname '*.sx' \\) | wc -l | tr -d ' ')"
[[ "$BANK_COUNT" == "9" ]] || fail "expected 9 Performance banks, found $BANK_COUNT."

python3 - "$SOURCE_DIR" <<'PY'
import pathlib, sys, zlib
root = pathlib.Path(sys.argv[1])
wave = (root / "wave1.bin").read_bytes()
if f"{zlib.crc32(wave) & 0xffffffff:08X}" != "4261C0BC":
    raise SystemExit("wave1.bin CRC32 does not match QS300/MAME SWP00")
voices = [line for line in (root / "voices.psv").read_text().splitlines()
          if line and not line.startswith("#")]
if len(voices) != 12167:
    raise SystemExit(f"expected 12167 voice zones, found {len(voices)}")
for number, line in enumerate(voices, 1):
    fields = line.split("|")
    if len(fields) != 33 or fields[1] != "127":
        raise SystemExit(f"voices.psv line {number}: invalid QS300 private selector")
if (root / "wave2.bin").exists():
    raise SystemExit("wave2.bin must not exist while IC21 is NO_DUMP")
PY

mkdir -p "$(dirname "$DEST")"
if [[ -e "$DEST" ]]; then
  BACKUP="${DEST}.backup.$(date +%Y%m%d-%H%M%S)"
  mv "$DEST" "$BACKUP"
  echo "Existing RuntimeBundle backed up to: $BACKUP"
fi
ditto "$SOURCE_DIR" "$DEST"

echo
echo "Experimental QS300 RuntimeBundle installed:"
echo "$DEST"
echo "Restart Logic so the Audio Unit loads it."
echo "For Standalone, use File -> Load Experimental Reference Runtime Bundle..."
echo "Cross-model data only; not verified CS1x factory ROM or native MEG DSP."
read -r -p "Press Return to close this window..." _
"""
    installer = output / "Install-QS300-Experimental-RuntimeBundle.command"
    installer.write_text(script, encoding="utf-8")
    installer.chmod(0o755)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("voice_catalog", type=pathlib.Path)
    parser.add_argument("awm2_directory", type=pathlib.Path)
    parser.add_argument("wave_rom_source", type=pathlib.Path,
                        help="MAME QS300/EOS B900, MU50, MU10, DB50XG or DB60XG ROM ZIP / raw SWP00 region")
    parser.add_argument("--output", type=pathlib.Path, required=True)
    parser.add_argument("--qs300-rom-set", type=pathlib.Path,
                        help="optional full MAME qs300.zip; verify MainCPU, SubCPU, SWP00 and LCD regions and bind AWM2 metadata to its SubCPU ROM")
    parser.add_argument("--dsp-preview", choices=("off", "room", "hall", "chorus", "hall_chorus"), default="off")
    parser.add_argument("--dsp-preview-mix", type=int, default=28)
    args = parser.parse_args()
    try:
        catalog = json.loads(args.voice_catalog.read_text(encoding="utf-8"))
        directory = json.loads(args.awm2_directory.read_text(encoding="utf-8"))
        summary = build_bundle(catalog, directory, args.wave_rom_source, args.output,
                               dsp_preview=args.dsp_preview,
                               dsp_preview_mix=args.dsp_preview_mix,
                               qs300_rom_set=args.qs300_rom_set)
    except (OSError, json.JSONDecodeError, zipfile.BadZipFile,
            SampleBuildError, BundleBuildError) as exc:
        parser.error(str(exc))
    print(json.dumps(summary, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
