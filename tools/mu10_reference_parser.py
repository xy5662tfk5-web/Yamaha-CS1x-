#!/usr/bin/env python3
"""Inspect the MU10 firmware's AWM2/XG reference tables.

This is a cross-model research tool, not a CS1x firmware parser. The offsets
and record semantics are transcribed from TaleTN/MUTable's MU10 table listing.
The input is a locally supplied 512 KiB MU10 firmware dump; it is never
downloaded, modified, or redistributed by this utility.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import pathlib
import zlib

MU10_FIRMWARE_BYTES = 0x80000
MU10_REFERENCE_CRC32 = "6438C5A7"
MU10_REFERENCE_SHA1 = "4C2BB0C53A756D64CF6315B85642CAB3B86E39FC"

SAMPLE_DESCRIPTOR_OFFSET = 0x46A70
SAMPLE_DESCRIPTOR_COUNT = 1141
SAMPLE_DESCRIPTOR_BYTES = 16

SAMPLE_SET_REFERENCE_OFFSET = 0x4B1C0
SAMPLE_SET_REFERENCE_COUNT = 247
SAMPLE_SET_REFERENCE_BYTES = 2

FORMAT_NAMES = {
    0: "unknown",
    1: "pcm12",
    2: "pcm8",
    3: "dpcm",
}

NORMAL_VOICE_OFFSET = 0x246FA
NORMAL_VOICE_COUNT = 743
NORMAL_VOICE_HEADER_BYTES = 10
NORMAL_VOICE_ELEMENT_BYTES = 80

PROGRAM_BANK_OFFSET = 0x3D600
PROGRAM_BANK_COUNT = 71
PROGRAM_BANK_PROGRAM_COUNT = 128
PROGRAM_BANK_ENTRY_BYTES = 2

BANK_LIST_OFFSET = 0x41D00
BANK_LIST_FAMILY_COUNT = 3
BANK_LIST_PROGRAM_COUNT = 128
BANK_FAMILY_NAMES = ("TG300B", "XG", "SFX")


def word_swap_16(data: bytes) -> bytes:
    """Apply the per-16-bit-word byte swap used by MUTable when reading MU10 firmware."""
    if len(data) % 2:
        raise ValueError("MU10 firmware size must be even for 16-bit word swapping")
    swapped = bytearray(data)
    for offset in range(0, len(swapped), 2):
        swapped[offset], swapped[offset + 1] = data[offset + 1], data[offset]
    return bytes(swapped)


def u16be(data: bytes, offset: int) -> int:
    return int.from_bytes(data[offset:offset + 2], "big")


def u24be(data: bytes, offset: int) -> int:
    return int.from_bytes(data[offset:offset + 3], "big")


def s8(value: int) -> int:
    return value - 256 if value & 0x80 else value


def digest(data: bytes) -> dict[str, object]:
    return {
        "size_bytes": len(data),
        "crc32": f"{zlib.crc32(data) & 0xFFFFFFFF:08X}",
        "sha1": hashlib.sha1(data).hexdigest().upper(),
        "sha256": hashlib.sha256(data).hexdigest().upper(),
    }


def parse_sample_descriptor(record: bytes, index: int) -> dict[str, object]:
    if len(record) != SAMPLE_DESCRIPTOR_BYTES:
        raise ValueError(f"sample descriptor {index} must be 16 bytes")
    control = record[12]
    format_code = (control >> 6) & 0x03
    loop_point = u24be(record, 9)
    return {
        "index": index,
        "firmware_offset": SAMPLE_DESCRIPTOR_OFFSET + index * SAMPLE_DESCRIPTOR_BYTES,
        "attenuation": record[0],
        "pitch_coarse_signed": s8(record[1]),
        "pitch_fine_signed_cents": s8(record[2]),
        "reserved_03": record[3],
        "attack_length_samples": u16be(record, 4),
        "reserved_06": record[6],
        "loop_length_samples": u16be(record, 7),
        "loop_point_address_24bit": loop_point,
        "sample_control_raw": control,
        "sample_format_code": format_code,
        "sample_format": FORMAT_NAMES[format_code],
        "format_fraction_or_dpcm_parameters": control & 0x3F,
        "loop_fraction_6bit": (control & 0x3F) if format_code in (1, 2) else None,
        "dpcm_scale_code": ((control >> 2) & 0x07) if format_code == 3 else None,
        "dpcm_offset_code": (control & 0x03) if format_code == 3 else None,
        "unknown_13": record[13],
        "note_limit_low": record[14],
        "note_limit_high_raw": record[15],
        "note_limit_high_is_all_notes_sentinel": record[15] == 0xFF,
        "loop_point_within_4mib_wave_region": loop_point < 0x400000,
    }


def parse_normal_voice_records(
    data: bytes,
    *,
    offset: int = NORMAL_VOICE_OFFSET,
    count: int = NORMAL_VOICE_COUNT,
    next_table_offset: int = PROGRAM_BANK_OFFSET,
) -> tuple[list[dict[str, object]], dict[int, int]]:
    """Parse MUTable's variable-length MU10 normal-voice records."""
    records: list[dict[str, object]] = []
    offset_to_index: dict[int, int] = {}
    cursor = offset
    for voice_index in range(count):
        if cursor + NORMAL_VOICE_HEADER_BYTES > min(len(data), next_table_offset):
            raise ValueError(f"normal voice {voice_index} header exceeds the MU10 voice-table region")
        header = data[cursor:cursor + NORMAL_VOICE_HEADER_BYTES]
        element_flags = header[1]
        element_count = element_flags.bit_length() or 1
        if element_count > 2:
            raise ValueError(
                f"normal voice {voice_index} has unsupported element-switch value 0x{element_flags:02X}"
            )
        record_bytes = NORMAL_VOICE_HEADER_BYTES + element_count * NORMAL_VOICE_ELEMENT_BYTES
        record_end = cursor + record_bytes
        if record_end > min(len(data), next_table_offset):
            raise ValueError(f"normal voice {voice_index} elements exceed the MU10 voice-table region")

        name_bytes = header[2:10]
        elements = []
        for element_index in range(element_count):
            element_offset = cursor + NORMAL_VOICE_HEADER_BYTES + element_index * NORMAL_VOICE_ELEMENT_BYTES
            element = data[element_offset:element_offset + NORMAL_VOICE_ELEMENT_BYTES]
            wave_id_msb, wave_id_lsb = element[0], element[1]
            wave_id = (wave_id_msb << 7) | wave_id_lsb
            elements.append({
                "element_index": element_index,
                "firmware_offset": element_offset,
                "wave_id_msb": wave_id_msb,
                "wave_id_lsb": wave_id_lsb,
                "wave_id": wave_id,
                "note_limit_low": element[2],
                "note_limit_high": element[3],
                "velocity_limit_low": element[4],
                "velocity_limit_high": element[5],
                "filter_eg_velocity_curve_raw": element[6],
                "lfo_wave_raw": element[7],
                "lfo_phase_init_raw": element[8],
                "lfo_speed_raw": element[9],
                "vibrato_delay_raw": element[10],
                "vibrato_fade_raw": element[11],
                "lfo_pitch_mod_depth_raw": element[12],
                "lfo_filter_mod_depth_raw": element[13],
                "lfo_amp_mod_depth_raw": element[14],
                "note_shift_semitones": element[15] - 64,
                "detune_cents": element[16] - 64,
                "raw_element_prefix_hex": element[:17].hex().upper(),
            })

        records.append({
            "voice_index": voice_index,
            "firmware_offset": cursor,
            "voice_table_relative_offset": cursor - offset,
            "record_bytes": record_bytes,
            "voice_level_raw": header[0],
            "element_switch_raw": element_flags,
            "element_count": element_count,
            "name": name_bytes.decode("ascii", errors="replace").rstrip(" \\x00"),
            "name_raw_hex": name_bytes.hex().upper(),
            "elements": elements,
        })
        offset_to_index[cursor - offset] = voice_index
        cursor = record_end

    if cursor > next_table_offset:
        raise ValueError("normal voice table overlaps the MU10 program-bank table")
    return records, offset_to_index


def parse_program_banks(
    data: bytes,
    voice_offset_to_index: dict[int, int],
) -> list[dict[str, object]]:
    end = PROGRAM_BANK_OFFSET + PROGRAM_BANK_COUNT * PROGRAM_BANK_PROGRAM_COUNT * PROGRAM_BANK_ENTRY_BYTES
    if end > len(data):
        raise ValueError("MU10 program-bank table range exceeds firmware image")
    banks = []
    for bank_index in range(PROGRAM_BANK_COUNT):
        entries = []
        base = PROGRAM_BANK_OFFSET + bank_index * PROGRAM_BANK_PROGRAM_COUNT * PROGRAM_BANK_ENTRY_BYTES
        for program in range(PROGRAM_BANK_PROGRAM_COUNT):
            raw_word = u16be(data, base + program * PROGRAM_BANK_ENTRY_BYTES)
            voice_table_offset = raw_word << 1
            voice_index = voice_offset_to_index.get(voice_table_offset)
            entries.append({
                "program": program,
                "raw_voice_offset_word": raw_word,
                "voice_table_relative_offset": voice_table_offset,
                "voice_firmware_offset": (
                    NORMAL_VOICE_OFFSET + voice_table_offset
                    if voice_index is not None else None
                ),
                "voice_record_index": voice_index,
            })
        banks.append({"program_bank_index": bank_index, "entries": entries})
    return banks


def parse_bank_lists(
    data: bytes,
    program_banks: list[dict[str, object]],
    normal_voice_records: list[dict[str, object]] | None = None,
) -> list[dict[str, object]]:
    end = BANK_LIST_OFFSET + BANK_LIST_FAMILY_COUNT * BANK_LIST_PROGRAM_COUNT
    if end > len(data):
        raise ValueError("MU10 bank-list table range exceeds firmware image")
    families = []
    for family_index, family_name in enumerate(BANK_FAMILY_NAMES):
        base = BANK_LIST_OFFSET + family_index * BANK_LIST_PROGRAM_COUNT
        programs = []
        for program in range(BANK_LIST_PROGRAM_COUNT):
            bank_index = data[base + program]
            voice_entry = None
            if bank_index < len(program_banks):
                voice_entry = program_banks[bank_index]["entries"][program]
            voice_index = voice_entry["voice_record_index"] if voice_entry else None
            voice_name = (
                normal_voice_records[voice_index]["name"]
                if normal_voice_records is not None and voice_index is not None
                else None
            )
            programs.append({
                "program": program,
                "program_bank_index": bank_index,
                "voice_table_relative_offset": voice_entry["voice_table_relative_offset"] if voice_entry else None,
                "voice_firmware_offset": voice_entry["voice_firmware_offset"] if voice_entry else None,
                "voice_record_index": voice_index,
                "voice_name": voice_name,
            })
        families.append({
            "family_index": family_index,
            "family": family_name,
            "programs": programs,
        })
    return families


def parse_sample_set_reference(data: bytes, index: int) -> dict[str, object]:
    if len(data) != SAMPLE_SET_REFERENCE_BYTES:
        raise ValueError("sample-set reference must be 2 bytes")
    return {
        "wave_id": index,
        "firmware_offset": SAMPLE_SET_REFERENCE_OFFSET + index * SAMPLE_SET_REFERENCE_BYTES,
        "raw_reference_word": u16be(data, 0),
    }


def parse_firmware(raw_firmware: bytes, *, include_records: bool = True) -> dict[str, object]:
    if len(raw_firmware) != MU10_FIRMWARE_BYTES:
        raise ValueError(
            f"MU10 firmware must be exactly 0x{MU10_FIRMWARE_BYTES:X} bytes "
            f"({MU10_FIRMWARE_BYTES}); got {len(raw_firmware)}"
        )

    raw_digest = digest(raw_firmware)
    normalized = word_swap_16(raw_firmware)
    sample_end = SAMPLE_DESCRIPTOR_OFFSET + SAMPLE_DESCRIPTOR_COUNT * SAMPLE_DESCRIPTOR_BYTES
    set_end = SAMPLE_SET_REFERENCE_OFFSET + SAMPLE_SET_REFERENCE_COUNT * SAMPLE_SET_REFERENCE_BYTES
    if sample_end > len(normalized) or set_end > len(normalized):
        raise ValueError("MU10 reference table range exceeds firmware image")

    sample_records = [
        parse_sample_descriptor(
            normalized[offset:offset + SAMPLE_DESCRIPTOR_BYTES], index
        )
        for index, offset in enumerate(
            range(SAMPLE_DESCRIPTOR_OFFSET, sample_end, SAMPLE_DESCRIPTOR_BYTES)
        )
    ]
    sample_set_records = [
        parse_sample_set_reference(
            normalized[offset:offset + SAMPLE_SET_REFERENCE_BYTES], index
        )
        for index, offset in enumerate(
            range(SAMPLE_SET_REFERENCE_OFFSET, set_end, SAMPLE_SET_REFERENCE_BYTES)
        )
    ]

    normal_voice_records, voice_offset_to_index = parse_normal_voice_records(normalized)
    for voice in normal_voice_records:
        for element in voice["elements"]:
            wave_id = element["wave_id"]
            element["sample_set_reference_word"] = (
                sample_set_records[wave_id]["raw_reference_word"]
                if wave_id < len(sample_set_records) else None
            )
    program_bank_records = parse_program_banks(normalized, voice_offset_to_index)
    bank_list_records = parse_bank_lists(normalized, program_bank_records, normal_voice_records)

    report: dict[str, object] = {
        "format": "MU10_AWM2_REFERENCE_TABLE_AUDIT_V1",
        "source_model": "Yamaha MU10",
        "target_model": None,
        "applicability": (
            "Cross-model reference only. These are MU10 firmware table offsets and "
            "record semantics; they are not asserted to be CS1x firmware offsets "
            "or CS1x sample-directory contents."
        ),
        "raw_firmware": raw_digest,
        "mame_reference": {
            "filename": "xs289a0.ic07",
            "size_bytes": MU10_FIRMWARE_BYTES,
            "crc32": MU10_REFERENCE_CRC32,
            "sha1": MU10_REFERENCE_SHA1,
            "matches_crc32": raw_digest["crc32"] == MU10_REFERENCE_CRC32,
            "matches_sha1": raw_digest["sha1"] == MU10_REFERENCE_SHA1,
        },
        "normalization": "byte swap each 16-bit word before table parsing",
        "tables": {
            "normal_voices": {
                "offset": NORMAL_VOICE_OFFSET,
                "offset_hex": f"0x{NORMAL_VOICE_OFFSET:05X}",
                "count": NORMAL_VOICE_COUNT,
                "record_layout": "10-byte header + one or two 80-byte elements",
                "end_of_parsed_records_exclusive": normal_voice_records[-1]["firmware_offset"] + normal_voice_records[-1]["record_bytes"],
            },
            "program_banks": {
                "offset": PROGRAM_BANK_OFFSET,
                "offset_hex": f"0x{PROGRAM_BANK_OFFSET:05X}",
                "bank_count": PROGRAM_BANK_COUNT,
                "programs_per_bank": PROGRAM_BANK_PROGRAM_COUNT,
                "record_bytes": PROGRAM_BANK_PROGRAM_COUNT * PROGRAM_BANK_ENTRY_BYTES,
                "end_exclusive": PROGRAM_BANK_OFFSET + PROGRAM_BANK_COUNT * PROGRAM_BANK_PROGRAM_COUNT * PROGRAM_BANK_ENTRY_BYTES,
            },
            "bank_lists": {
                "offset": BANK_LIST_OFFSET,
                "offset_hex": f"0x{BANK_LIST_OFFSET:05X}",
                "families": list(BANK_FAMILY_NAMES),
                "programs_per_family": BANK_LIST_PROGRAM_COUNT,
                "end_exclusive": BANK_LIST_OFFSET + BANK_LIST_FAMILY_COUNT * BANK_LIST_PROGRAM_COUNT,
            },
            "sample_descriptors": {
                "offset": SAMPLE_DESCRIPTOR_OFFSET,
                "offset_hex": f"0x{SAMPLE_DESCRIPTOR_OFFSET:05X}",
                "count": SAMPLE_DESCRIPTOR_COUNT,
                "record_bytes": SAMPLE_DESCRIPTOR_BYTES,
                "end_exclusive": sample_end,
                "end_exclusive_hex": f"0x{sample_end:05X}",
            },
            "sample_set_references": {
                "offset": SAMPLE_SET_REFERENCE_OFFSET,
                "offset_hex": f"0x{SAMPLE_SET_REFERENCE_OFFSET:05X}",
                "count": SAMPLE_SET_REFERENCE_COUNT,
                "record_bytes": SAMPLE_SET_REFERENCE_BYTES,
                "end_exclusive": set_end,
                "end_exclusive_hex": f"0x{set_end:05X}",
            },
        },
        "normal_voice_records": normal_voice_records if include_records else [],
        "program_bank_records": program_bank_records if include_records else [],
        "bank_list_records": bank_list_records if include_records else [],
        "sample_descriptor_records": sample_records if include_records else [],
        "sample_set_reference_records": sample_set_records if include_records else [],
    }
    return report


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("firmware", type=pathlib.Path, help="local 512 KiB MU10 firmware dump")
    parser.add_argument("--json-report", type=pathlib.Path, help="write full JSON report")
    parser.add_argument("--summary-only", action="store_true", help="omit record arrays from JSON")
    args = parser.parse_args()

    if not args.firmware.is_file():
        parser.error(f"firmware file not found: {args.firmware}")
    try:
        raw = args.firmware.read_bytes()
        report = parse_firmware(raw, include_records=not args.summary_only)
    except (OSError, ValueError) as exc:
        parser.error(str(exc))

    ref = report["mame_reference"]
    print("Source model: MU10 (cross-model reference only)")
    print(f"Firmware bytes: {report['raw_firmware']['size_bytes']}")
    print(f"CRC32: {report['raw_firmware']['crc32']}")
    print(f"SHA1: {report['raw_firmware']['sha1']}")
    print(f"SHA256: {report['raw_firmware']['sha256']}")
    print(f"MAME firmware hash match: {ref['matches_crc32'] and ref['matches_sha1']}")
    print(
        f"Sample descriptors: {SAMPLE_DESCRIPTOR_COUNT} x {SAMPLE_DESCRIPTOR_BYTES} bytes "
        f"at 0x{SAMPLE_DESCRIPTOR_OFFSET:05X}"
    )
    print(
        f"Wave/sample reference words: {SAMPLE_SET_REFERENCE_COUNT} x "
        f"{SAMPLE_SET_REFERENCE_BYTES} bytes at 0x{SAMPLE_SET_REFERENCE_OFFSET:05X}"
    )

    if args.json_report is not None:
        try:
            if args.json_report.resolve() == args.firmware.resolve():
                parser.error("--json-report must not overwrite the source firmware")
            if args.json_report.exists():
                try:
                    if args.json_report.samefile(args.firmware):
                        parser.error("--json-report must not overwrite the source firmware")
                except OSError:
                    pass
            if not args.json_report.parent.exists():
                parser.error(f"JSON report directory does not exist: {args.json_report.parent}")
            args.json_report.write_text(
                json.dumps(report, indent=2, sort_keys=True) + "\n",
                encoding="utf-8",
            )
        except OSError as exc:
            parser.error(f"unable to write JSON report: {exc}")
        print(f"JSON report: {args.json_report}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
