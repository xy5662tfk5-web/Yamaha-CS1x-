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
import zipfile
import zlib

MU10_FIRMWARE_BYTES = 0x80000
MU10_REFERENCE_CRC32 = "6438C5A7"
MU10_REFERENCE_SHA1 = "4C2BB0C53A756D64CF6315B85642CAB3B86E39FC"
MU10_WAVE_ROM_BYTES = 0x400000
MU10_SYSTEM_ROM_FILENAME = "xs289a0.ic07"
MU10_WAVE_ROM_FILENAME = "xr709a0.ic11"
MU10_WAVE_ROM_REFERENCE_CRC32 = "4261C0BC"
MU10_WAVE_ROM_REFERENCE_SHA1 = "5286B933976F9E3A9CA82523B8D591B616CF9479"

SAMPLE_DESCRIPTOR_OFFSET = 0x46A70
SAMPLE_DESCRIPTOR_COUNT = 1141
SAMPLE_DESCRIPTOR_BYTES = 16

SAMPLE_SET_REFERENCE_OFFSET = 0x4B1C0
SAMPLE_SET_REFERENCE_COUNT = 247
SAMPLE_SET_REFERENCE_BYTES = 2

# MUTable's extractor implements only formats 1..3. Keep code 0 unknown
# in this extractor-facing view: MAME's SWP00 device model independently
# maps format code 0 to 16-bit PCM.
FORMAT_NAMES = {
    0: "unknown",
    1: "pcm12",
    2: "pcm8",
    3: "dpcm",
}
SWP00_FORMAT_NAMES = {
    0: "pcm16",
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

DRUM_BANK_OFFSET = 0x42890
DRUM_BANK_FAMILY_COUNT = 3
DRUM_BANK_PROGRAM_COUNT = 128
DRUM_VOICE_OFFSET = 0x42A12
DRUM_VOICE_COUNT = 353
DRUM_VOICE_BYTES = 30
DRUM_KIT_OFFSET = 0x45370
DRUM_KIT_COUNT = 23
DRUM_KIT_NOTE_COUNT = 128
DRUM_KIT_ENTRY_BYTES = 2
DRUM_KIT_NAMES = (
    "TG300B Standard Kit", "TG300B Room Kit", "TG300B Power Kit",
    "TG300B Electro Kit", "TG300B Analog Kit", "TG300B Jazz Kit",
    "TG300B Brush Kit", "TG300B Orchestra Kit", "TG300B C/M Kit",
    "TG300B SFX Set", "XG Standard Kit", "XG Room Kit", "XG Rock Kit",
    "XG Electro Kit", "XG Analog Kit", "XG Jazz Kit", "XG Brush Kit",
    "XG Symphony Kit", "XG SFX Kit 1", "XG SFX Kit 2", "Silent Kit",
    "XG Standard Kit 2", "DOC C/M Kit",
)
SFX_VOICE_REFERENCE_OFFSET = 0x4E324
SFX_VOICE_REFERENCE_COUNT = 87
SFX_VOICE_REFERENCE_BYTES = 4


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



def describe_sample_payload_window(
    format_code: int,
    loop_point_address: int,
    attack_length_samples: int,
    loop_length_samples: int,
    *,
    wave_rom_bytes: int = MU10_WAVE_ROM_BYTES,
) -> dict[str, object]:
    """Describe the MU10 sample byte window used by MUTable's extractor.

    The descriptor address is the loop-point address. MUTable reads the
    attack portion immediately before it. 12-bit PCM packs two samples into
    three bytes; 8-bit PCM and DPCM use one byte per sample. Its extractor
    reads three extra guard samples after attack + loop.
    """
    result: dict[str, object] = {
        "address_semantics": "loop_point_byte_address",
        "loop_point_address_byte": loop_point_address,
        "attack_length_samples": attack_length_samples,
        "loop_length_samples": loop_length_samples,
        "extractor_guard_samples": 3,
        "wave_rom_bytes": wave_rom_bytes,
    }

    if format_code not in (1, 2, 3):
        result.update({
            "format_supported_by_reference_extractor": False,
            "payload_start_byte": None,
            "payload_end_byte_exclusive": None,
            "payload_byte_count": None,
            "window_status": "unsupported_format",
        })
        return result

    if attack_length_samples == 0 and loop_length_samples == 0:
        result.update({
            "format_supported_by_reference_extractor": True,
            "payload_start_byte": None,
            "payload_end_byte_exclusive": None,
            "payload_byte_count": 0,
            "window_status": "empty",
        })
        return result

    total_samples = attack_length_samples + loop_length_samples + 3
    if format_code == 1:
        # Mirrors MUTable: buf - (attack >> 1) * 3, then two 12-bit
        # samples are read from each 3-byte packed pair.
        preroll_bytes = (attack_length_samples // 2) * 3
        payload_bytes = (total_samples // 2) * 3 + (2 if total_samples & 1 else 0)
    else:
        # 8-bit PCM and 8-bit log DPCM are byte-addressed in MUTable.
        preroll_bytes = attack_length_samples
        payload_bytes = total_samples

    payload_start = loop_point_address - preroll_bytes
    payload_end = payload_start + payload_bytes
    if payload_start < 0:
        status = "underflow"
    elif payload_end > wave_rom_bytes:
        status = "overflow"
    else:
        status = "in_range"

    result.update({
        "format_supported_by_reference_extractor": True,
        "sample_count_with_guard": total_samples,
        "attack_preroll_bytes": preroll_bytes,
        "payload_start_byte": payload_start,
        "payload_end_byte_exclusive": payload_end,
        "payload_byte_count": payload_bytes,
        "window_status": status,
    })
    return result



def minimum_swp00_encoded_bytes(sample_count: int, format_code: int) -> int:
    """Return conservative SWP00 byte coverage for consecutive sample positions.

    PCM12 is addressed in packed groups of four samples per six bytes, as in
    the MAME SWP00 read path. Other formats use their native per-sample byte
    widths. This is a span-size calculation, not a ROM-chip address mapping.
    """
    if sample_count <= 0:
        return 0
    if format_code == 0:  # 16-bit PCM
        return sample_count * 2
    if format_code == 1:  # packed 12-bit PCM
        return ((sample_count + 3) // 4) * 6
    if format_code in (2, 3):  # 8-bit PCM / compressed 8-bit DPCM
        return sample_count
    return 0


def build_swp00_sample_candidate(
    descriptor: dict[str, object],
    descriptor_index: int,
) -> dict[str, object]:
    """Convert a MU10 sample descriptor to a SWP00-only candidate record.

    Candidate data addresses are relative to the MU10 4-MiB Wave ROM 1
    reference. They are not CS1x-verified logical bus addresses.
    """
    format_code = int(descriptor["sample_format_code"])
    loop_anchor = int(descriptor["loop_point_address_24bit"])
    pre_loop_samples = int(descriptor["attack_length_samples"])
    loop_samples = int(descriptor["loop_length_samples"])

    pre_loop_bytes = minimum_swp00_encoded_bytes(pre_loop_samples, format_code)
    if pre_loop_samples == 0 and loop_samples == 0:
        post_anchor_bytes = minimum_swp00_encoded_bytes(2, format_code)
    else:
        post_anchor_bytes = minimum_swp00_encoded_bytes(loop_samples + 1, format_code)

    if format_code not in SWP00_FORMAT_NAMES:
        status = "unsupported_format"
        data_address = None
        encoded_length = None
    elif post_anchor_bytes == 0 or (pre_loop_samples > 0 and pre_loop_bytes == 0):
        status = "invalid_span"
        data_address = None
        encoded_length = None
    elif loop_anchor < pre_loop_bytes:
        status = "address_underflow"
        data_address = None
        encoded_length = None
    else:
        data_address = loop_anchor - pre_loop_bytes
        encoded_length = pre_loop_bytes + post_anchor_bytes
        status = (
            "outside_mu10_wave_rom"
            if data_address + encoded_length > MU10_WAVE_ROM_BYTES
            else "candidate_only"
        )

    return {
        "id": f"MU10_SAMPLE_{descriptor_index:04d}",
        "descriptor_index": descriptor_index,
        "source_model": "Yamaha MU10",
        "target_model": None,
        "evidence": "Hypothesis",
        "source_note": (
            "Derived from MU10 firmware descriptor and MAME SWP00 sample "
            "format/span semantics; not a verified CS1x bus mapping or ROM read."
        ),
        "candidate_status": status,
        "data_address": data_address,
        "encoded_byte_length": encoded_length,
        "loop_anchor_address": loop_anchor,
        "pre_loop_samples": pre_loop_samples,
        "loop_samples": loop_samples,
        "format_code": format_code,
        "format": SWP00_FORMAT_NAMES.get(format_code, "unknown"),
        "format_control": int(descriptor["sample_control_raw"]),
        "minimum_pre_loop_bytes": pre_loop_bytes,
        "minimum_post_anchor_bytes_including_interpolation": post_anchor_bytes,
    }



def build_swp00_drum_sample_candidate(
    drum_voice: dict[str, object],
) -> dict[str, object] | None:
    """Convert one MU10 embedded drum sample to a SWP00-only candidate.

    MU10 drum records store a 22-bit effective address. Keep this distinct
    from the 24-bit melodic sample-descriptor address.
    """
    sample = drum_voice.get("embedded_sample")
    if not isinstance(sample, dict):
        return None
    index = int(drum_voice["drum_voice_index"])
    descriptor = {
        "sample_format_code": sample["sample_format_code"],
        "loop_point_address_24bit": sample["loop_point_address_22bit"],
        "attack_length_samples": sample["attack_length_samples"],
        "loop_length_samples": sample["loop_length_samples"],
        "sample_control_raw": sample["sample_control_raw"],
    }
    candidate = build_swp00_sample_candidate(descriptor, index)
    candidate["id"] = f"MU10_DRUM_SAMPLE_{index:04d}"
    candidate["source_record_type"] = "embedded_drum_sample"
    candidate["drum_voice_index"] = index
    candidate["source_note"] = (
        "MU10 drum-voice record with SFX number 0xFFFF; effective sample "
        "address is the 22-bit field. Cross-model hypothesis only."
    )
    candidate["loop_anchor_address_width_bits"] = 22
    candidate["raw_loop_point_address_24bit"] = sample["loop_point_address_raw_24bit"]
    return candidate


def parse_sample_descriptor(record: bytes, index: int) -> dict[str, object]:
    if len(record) != SAMPLE_DESCRIPTOR_BYTES:
        raise ValueError(f"sample descriptor {index} must be 16 bytes")
    control = record[12]
    format_code = (control >> 6) & 0x03
    loop_point = u24be(record, 9)
    payload_window = describe_sample_payload_window(
        format_code, loop_point, u16be(record, 4), u16be(record, 7)
    )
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
        "swp00_device_format_interpretation": SWP00_FORMAT_NAMES[format_code],
        "format_fraction_or_dpcm_parameters": control & 0x3F,
        "loop_fraction_6bit": (control & 0x3F) if format_code in (0, 1, 2) else None,
        # MUTable's offline WAV exporter uses the low two bits as a
        # signed-sample offset table; MAME's SWP00 uses them as DPCM
        # delta-smoothing modes. Preserve both meanings explicitly.
        "dpcm_scale_code": ((control >> 2) & 0x07) if format_code == 3 else None,
        "mutable_dpcm_offset_code": (control & 0x03) if format_code == 3 else None,
        "dpcm_offset_code": (control & 0x03) if format_code == 3 else None,  # legacy MUTable alias
        "swp00_dpcm_smoothing_mode": (control & 0x03) if format_code == 3 else None,
        "swp00_dpcm_smoothing": (
            ("7/8", "3/4", "1/2", "0")[control & 0x03]
            if format_code == 3 else None
        ),
        "unknown_13": record[13],
        "note_limit_low": record[14],
        "note_limit_high_raw": record[15],
        "note_limit_high_is_all_notes_sentinel": record[15] == 0xFF,
        "loop_point_within_4mib_wave_region": loop_point < 0x400000,
        "wave_payload_window": payload_window,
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


def parse_drum_voice_record(record: bytes, index: int) -> dict[str, object]:
    if len(record) != DRUM_VOICE_BYTES:
        raise ValueError(f"MU10 drum voice {index} must be 30 bytes")
    sfx_number = u16be(record, 16)
    sample_control = record[27]
    format_code = (sample_control >> 6) & 0x03
    sample_address_raw = u24be(record, 24)
    attack_length = u16be(record, 19)
    loop_length = u16be(record, 22)
    loop_point_address = ((record[24] & 0x3F) << 16) | (record[25] << 8) | record[26]
    sample = {
        "attack_length_samples": attack_length,
        "reserved_21": record[21],
        "loop_length_samples": loop_length,
        "loop_point_address_raw_24bit": sample_address_raw,
        "loop_point_address_22bit": loop_point_address,
        "wave_payload_window": describe_sample_payload_window(
            format_code, loop_point_address, attack_length, loop_length
        ),
        "sample_control_raw": sample_control,
        "sample_format_code": format_code,
        "sample_format": FORMAT_NAMES[format_code],
        "swp00_device_format_interpretation": SWP00_FORMAT_NAMES[format_code],
        "loop_fraction_6bit": (sample_control & 0x3F) if format_code in (0, 1, 2) else None,
        "dpcm_scale_code": ((sample_control >> 2) & 0x07) if format_code == 3 else None,
        "mutable_dpcm_offset_code": (sample_control & 0x03) if format_code == 3 else None,
        "dpcm_offset_code": (sample_control & 0x03) if format_code == 3 else None,  # legacy MUTable alias
        "swp00_dpcm_smoothing_mode": (sample_control & 0x03) if format_code == 3 else None,
        "swp00_dpcm_smoothing": (
            ("7/8", "3/4", "1/2", "0")[sample_control & 0x03]
            if format_code == 3 else None
        ),
        "pitch_fine_signed": s8(record[28]),
        "pitch_coarse_signed": s8(record[29]),
    }
    return {
        "drum_voice_index": index,
        "firmware_offset": DRUM_VOICE_OFFSET + index * DRUM_VOICE_BYTES,
        "drum_voice_table_relative_offset": index * DRUM_VOICE_BYTES,
        "pitch_coarse_note": record[0],
        "pitch_fine_cents": record[1] - 64,
        "instrument_level": record[2],
        "alternate_group": record[3],
        "pan_raw": record[4],
        "reverb_send_raw": record[5],
        "chorus_send_raw": record[6],
        "variation_send_raw": record[7],
        "key_assign_raw": record[8],
        "receive_note_off_raw": record[9],
        "receive_note_on_raw": record[10],
        "filter_cutoff_raw": record[11],
        "filter_resonance_raw": record[12],
        "amp_attack_raw": record[13],
        "amp_decay1_raw": record[14],
        "amp_decay2_raw": record[15],
        "sfx_voice_number": sfx_number,
        "uses_embedded_drum_sample": sfx_number == 0xFFFF,
        "sfx_voice_reference_index": sfx_number if sfx_number < SFX_VOICE_REFERENCE_COUNT else None,
        "playback_rate_semitones": record[18] - 64,
        "embedded_sample": sample if sfx_number == 0xFFFF else None,
    }


def parse_drum_voice_records(data: bytes) -> list[dict[str, object]]:
    end = DRUM_VOICE_OFFSET + DRUM_VOICE_COUNT * DRUM_VOICE_BYTES
    if end > len(data):
        raise ValueError("MU10 drum-voice table range exceeds firmware image")
    return [
        parse_drum_voice_record(
            data[offset:offset + DRUM_VOICE_BYTES], index
        )
        for index, offset in enumerate(
            range(DRUM_VOICE_OFFSET, end, DRUM_VOICE_BYTES)
        )
    ]


def parse_drum_bank_selectors(data: bytes) -> list[dict[str, object]]:
    end = DRUM_BANK_OFFSET + DRUM_BANK_FAMILY_COUNT * DRUM_BANK_PROGRAM_COUNT
    if end > len(data):
        raise ValueError("MU10 drum-bank selector table range exceeds firmware image")
    families = []
    for family_index, family_name in enumerate(BANK_FAMILY_NAMES):
        base = DRUM_BANK_OFFSET + family_index * DRUM_BANK_PROGRAM_COUNT
        programs = []
        for program in range(DRUM_BANK_PROGRAM_COUNT):
            kit_index = data[base + program]
            programs.append({
                "program": program,
                "drum_kit_index": kit_index if kit_index < DRUM_KIT_COUNT else None,
                "drum_kit_name": DRUM_KIT_NAMES[kit_index] if kit_index < DRUM_KIT_COUNT else None,
                "raw_drum_kit_index": kit_index,
            })
        families.append({
            "family_index": family_index,
            "family": family_name,
            "programs": programs,
        })
    return families


def parse_drum_kit_records(data: bytes) -> list[dict[str, object]]:
    end = DRUM_KIT_OFFSET + DRUM_KIT_COUNT * DRUM_KIT_NOTE_COUNT * DRUM_KIT_ENTRY_BYTES
    if end > len(data):
        raise ValueError("MU10 drum-kit table range exceeds firmware image")
    kits = []
    for kit_index, kit_name in enumerate(DRUM_KIT_NAMES):
        notes = []
        base = DRUM_KIT_OFFSET + kit_index * DRUM_KIT_NOTE_COUNT * DRUM_KIT_ENTRY_BYTES
        for note in range(DRUM_KIT_NOTE_COUNT):
            raw_offset = u16be(data, base + note * DRUM_KIT_ENTRY_BYTES)
            voice_index = (
                raw_offset // DRUM_VOICE_BYTES
                if raw_offset < DRUM_VOICE_COUNT * DRUM_VOICE_BYTES
                and raw_offset % DRUM_VOICE_BYTES == 0
                else None
            )
            notes.append({
                "midi_note": note,
                "raw_drum_voice_offset": raw_offset,
                "drum_voice_index_candidate": voice_index,
            })
        kits.append({
            "drum_kit_index": kit_index,
            "name": kit_name,
            "notes": notes,
        })
    return kits


def parse_sfx_voice_references(
    data: bytes,
    voice_offset_to_index: dict[int, int],
    normal_voice_records: list[dict[str, object]] | None = None,
) -> list[dict[str, object]]:
    end = SFX_VOICE_REFERENCE_OFFSET + SFX_VOICE_REFERENCE_COUNT * SFX_VOICE_REFERENCE_BYTES
    if end > len(data):
        raise ValueError("MU10 SFX voice-reference table range exceeds firmware image")
    references = []
    for index, offset in enumerate(
        range(SFX_VOICE_REFERENCE_OFFSET, end, SFX_VOICE_REFERENCE_BYTES)
    ):
        raw_address = int.from_bytes(data[offset:offset + 4], "big")
        relative_offset = raw_address - NORMAL_VOICE_OFFSET
        voice_index = voice_offset_to_index.get(relative_offset)
        voice_name = (
            normal_voice_records[voice_index]["name"]
            if normal_voice_records is not None and voice_index is not None
            else None
        )
        references.append({
            "sfx_voice_index": index,
            "firmware_offset": offset,
            "raw_normal_voice_firmware_address": raw_address,
            "normal_voice_table_relative_offset": relative_offset,
            "normal_voice_record_index": voice_index,
            "normal_voice_name": voice_name,
        })
    return references


def parse_sample_set_reference(data: bytes, index: int) -> dict[str, object]:
    if len(data) != SAMPLE_SET_REFERENCE_BYTES:
        raise ValueError("sample-set reference must be 2 bytes")
    raw_word = u16be(data, 0)
    byte_offset_index = (
        raw_word // SAMPLE_DESCRIPTOR_BYTES
        if raw_word < SAMPLE_DESCRIPTOR_COUNT * SAMPLE_DESCRIPTOR_BYTES
        and raw_word % SAMPLE_DESCRIPTOR_BYTES == 0
        else None
    )
    return {
        "wave_id": index,
        "firmware_offset": SAMPLE_SET_REFERENCE_OFFSET + index * SAMPLE_SET_REFERENCE_BYTES,
        "raw_reference_word": raw_word,
        "raw_reference_word_hex": f"0x{raw_word:04X}",
        "descriptor_ordinal_candidate": (
            raw_word if raw_word < SAMPLE_DESCRIPTOR_COUNT else None
        ),
        "descriptor_index_from_16byte_offset_candidate": byte_offset_index,
        "is_descriptor_table_end_sentinel_candidate": (
            raw_word == SAMPLE_DESCRIPTOR_COUNT * SAMPLE_DESCRIPTOR_BYTES
        ),
    }



def analyze_sample_set_reference_words(
    sample_set_records: list[dict[str, object]],
    *,
    descriptor_count: int = SAMPLE_DESCRIPTOR_COUNT,
    descriptor_bytes: int = SAMPLE_DESCRIPTOR_BYTES,
) -> dict[str, object]:
    """Report competing Wave-ID reference interpretations without choosing one.

    The two tested candidates are a descriptor ordinal and a byte offset into
    the contiguous descriptor table. Neither interpretation is asserted.
    """
    words = [int(item["raw_reference_word"]) for item in sample_set_records]
    table_bytes = descriptor_count * descriptor_bytes
    ordinal_hits = [word for word in words if 0 <= word < descriptor_count]
    byte_offset_hits = [
        word for word in words
        if word < table_bytes and word % descriptor_bytes == 0
    ]
    unique_words = sorted(set(words))
    duplicate_count = len(words) - len(unique_words)
    frequencies: dict[int, int] = {}
    for word in words:
        frequencies[word] = frequencies.get(word, 0) + 1
    top_frequencies = sorted(
        frequencies.items(), key=lambda item: (-item[1], item[0])
    )[:16]
    return {
        "entry_count": len(words),
        "unique_raw_word_count": len(unique_words),
        "duplicate_entry_count": duplicate_count,
        "zero_value_count": sum(1 for word in words if word == 0),
        "raw_word_min": min(words) if words else None,
        "raw_word_max": max(words) if words else None,
        "top_16_raw_word_frequencies": [
            {"raw_reference_word": word, "count": count}
            for word, count in top_frequencies
        ],
        "descriptor_ordinal_candidate_count": len(ordinal_hits),
        "descriptor_ordinal_candidate_unique_count": len(set(ordinal_hits)),
        "descriptor_byte_offset_candidate_count": len(byte_offset_hits),
        "descriptor_byte_offset_candidate_unique_count": len(set(byte_offset_hits)),
        "descriptor_table_bytes": table_bytes,
        "descriptor_bytes": descriptor_bytes,
        "first_32_raw_words": words[:32],
        "first_32_descriptor_ordinal_candidates": [
            word if word < descriptor_count else None for word in words[:32]
        ],
        "first_32_descriptor_byte_offset_candidates": [
            word if word < table_bytes and word % descriptor_bytes == 0 else None
            for word in words[:32]
        ],
        "interpretation": "not_directly_verified_for_mu10",
        "most_supported_cross_model_hypothesis": (
            "relative_byte_offset_to_16_byte_sample_descriptor_table"
        ),
        "cross_model_evidence": (
            "Directly verified on three MU50 firmware images: all 246 live "
            "Wave IDs contain ascending 16-byte-aligned offsets, Wave ID 246 "
            "contains the descriptor-table end sentinel, and the 246 ranges "
            "partition all 1141 descriptors. This is not yet a direct MU10 "
            "firmware decode."
        ),
        "note": (
            "For MU10 these remain diagnostic candidates only. The matching "
            "MU50 structure strongly supports the 16-byte-relative-offset "
            "hypothesis, but the exact MU10 words must be inspected before "
            "assigning descriptor indices or group boundaries."
        ),
    }



def read_mu10_rom_input(
    path: pathlib.Path,
    *,
    member_name: str,
    expected_bytes: int,
    asset_label: str,
) -> bytes:
    """Read a raw ROM image or one named member from a local MAME ZIP."""
    if path.suffix.lower() != ".zip":
        data = path.read_bytes()
        if len(data) != expected_bytes:
            raise ValueError(
                f"raw {asset_label} must be exactly 0x{expected_bytes:X} bytes; "
                f"got {len(data)}"
            )
        return data

    try:
        with zipfile.ZipFile(path, "r") as archive:
            matches = [
                info for info in archive.infolist()
                if not info.is_dir()
                and pathlib.PurePosixPath(info.filename).name.lower()
                == member_name.lower()
            ]
            if len(matches) != 1:
                raise ValueError(
                    f"MAME ZIP must contain exactly one {member_name}; "
                    f"found {len(matches)}"
                )
            member = matches[0]
            if member.file_size != expected_bytes:
                raise ValueError(
                    f"{member_name} must be exactly 0x{expected_bytes:X} bytes; "
                    f"got {member.file_size}"
                )
            data = archive.read(member)
    except zipfile.BadZipFile as exc:
        raise ValueError(f"invalid MAME ZIP archive: {path}") from exc

    if len(data) != expected_bytes:
        raise ValueError(
            f"decompressed {member_name} size mismatch: "
            f"expected {expected_bytes}, got {len(data)}"
        )
    return data


def read_mu10_firmware_input(path: pathlib.Path) -> bytes:
    """Read raw 512-KiB firmware or xs289a0.ic07 from a local MAME ZIP."""
    return read_mu10_rom_input(
        path,
        member_name=MU10_SYSTEM_ROM_FILENAME,
        expected_bytes=MU10_FIRMWARE_BYTES,
        asset_label="MU10 firmware",
    )


def read_mu10_wave_rom1_input(path: pathlib.Path) -> bytes:
    """Read raw 4-MiB Wave ROM 1 or xr709a0.ic11 from a local MAME ZIP."""
    return read_mu10_rom_input(
        path,
        member_name=MU10_WAVE_ROM_FILENAME,
        expected_bytes=MU10_WAVE_ROM_BYTES,
        asset_label="MU10 Wave ROM 1",
    )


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

    sample_candidate_records = [
        build_swp00_sample_candidate(sample, index)
        for index, sample in enumerate(sample_records)
    ]

    sample_set_reference_analysis = analyze_sample_set_reference_words(sample_set_records)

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

    drum_voice_records = parse_drum_voice_records(normalized)
    drum_sample_candidate_records = [
        candidate
        for voice in drum_voice_records
        for candidate in (build_swp00_drum_sample_candidate(voice),)
        if candidate is not None
    ]
    drum_bank_records = parse_drum_bank_selectors(normalized)
    drum_kit_records = parse_drum_kit_records(normalized)
    sfx_voice_reference_records = parse_sfx_voice_references(normalized, voice_offset_to_index, normal_voice_records)
    for drum_voice in drum_voice_records:
        sfx_index = drum_voice["sfx_voice_reference_index"]
        drum_voice["resolved_sfx_normal_voice_record_index"] = (
            sfx_voice_reference_records[sfx_index]["normal_voice_record_index"]
            if sfx_index is not None else None
        )
        drum_voice["resolved_sfx_normal_voice_name"] = (
            sfx_voice_reference_records[sfx_index]["normal_voice_name"]
            if sfx_index is not None else None
        )

    normal_voice_program_links = [
        program
        for family in bank_list_records
        for program in family["programs"]
    ]
    sample_format_counts = {
        format_name: sum(1 for sample in sample_records if sample["sample_format"] == format_name)
        for format_name in FORMAT_NAMES.values()
    }
    swp00_format_counts = {
        format_name: sum(
            1 for sample in sample_records
            if sample["swp00_device_format_interpretation"] == format_name
        )
        for format_name in SWP00_FORMAT_NAMES.values()
    }
    statistics: dict[str, object] = {
        "normal_voice_records": len(normal_voice_records),
        "normal_voice_elements": sum(voice["element_count"] for voice in normal_voice_records),
        "normal_voice_program_links_total": len(normal_voice_program_links),
        "normal_voice_program_links_resolved": sum(
            1 for item in normal_voice_program_links if item["voice_record_index"] is not None
        ),
        "voice_element_wave_ids_outside_sample_set": sum(
            1 for voice in normal_voice_records for element in voice["elements"]
            if element["wave_id"] >= len(sample_set_records)
        ),
        "sample_descriptor_formats": sample_format_counts,
        "sample_descriptor_swp00_device_format_interpretations": swp00_format_counts,
        "sample_set_reference_unique_words": sample_set_reference_analysis["unique_raw_word_count"],
        "sample_set_reference_duplicate_entries": sample_set_reference_analysis["duplicate_entry_count"],
        "sample_set_reference_descriptor_ordinal_candidates": sample_set_reference_analysis["descriptor_ordinal_candidate_count"],
        "sample_set_reference_descriptor_byte_offset_candidates": sample_set_reference_analysis["descriptor_byte_offset_candidate_count"],
        "sample_loop_points_outside_4mib_wave_region": sum(
            1 for sample in sample_records
            if not sample["loop_point_within_4mib_wave_region"]
        ),
        "sample_payload_windows_in_range": sum(
            1 for sample in sample_records
            if sample["wave_payload_window"]["window_status"] == "in_range"
        ),
        "sample_payload_windows_underflow": sum(
            1 for sample in sample_records
            if sample["wave_payload_window"]["window_status"] == "underflow"
        ),
        "sample_payload_windows_overflow": sum(
            1 for sample in sample_records
            if sample["wave_payload_window"]["window_status"] == "overflow"
        ),
        "sample_payload_windows_unsupported_format": sum(
            1 for sample in sample_records
            if sample["wave_payload_window"]["window_status"] == "unsupported_format"
        ),
        "swp00_sample_candidates_ready": sum(
            1 for sample in sample_candidate_records
            if sample["candidate_status"] == "candidate_only"
        ),
        "swp00_sample_candidates_with_address_underflow": sum(
            1 for sample in sample_candidate_records
            if sample["candidate_status"] == "address_underflow"
        ),
        "swp00_sample_candidates_with_invalid_span": sum(
            1 for sample in sample_candidate_records
            if sample["candidate_status"] == "invalid_span"
        ),
        "swp00_sample_candidates_outside_mu10_wave_rom": sum(
            1 for sample in sample_candidate_records
            if sample["candidate_status"] == "outside_mu10_wave_rom"
        ),
        "swp00_sample_candidates_unsupported_format": sum(
            1 for sample in sample_candidate_records
            if sample["candidate_status"] == "unsupported_format"
        ),
        "swp00_embedded_drum_sample_candidates": len(drum_sample_candidate_records),
        "drum_voices": len(drum_voice_records),
        "drum_voices_with_embedded_sample": sum(
            1 for voice in drum_voice_records if voice["uses_embedded_drum_sample"]
        ),
        "drum_voices_referencing_sfx": sum(
            1 for voice in drum_voice_records if voice["sfx_voice_reference_index"] is not None
        ),
        "drum_kit_offsets_with_aligned_record_candidate": sum(
            1 for kit in drum_kit_records for note in kit["notes"]
            if note["drum_voice_index_candidate"] is not None
        ),
        "sfx_voice_references_resolved": sum(
            1 for ref in sfx_voice_reference_records
            if ref["normal_voice_record_index"] is not None
        ),
    }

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
        "statistics": statistics,
        "tables": {
            "normal_voices": {
                "offset": NORMAL_VOICE_OFFSET,
                "offset_hex": f"0x{NORMAL_VOICE_OFFSET:05X}",
                "count": NORMAL_VOICE_COUNT,
                "record_layout": "10-byte header + one or two 80-byte elements",
                "end_of_parsed_records_exclusive": normal_voice_records[-1]["firmware_offset"] + normal_voice_records[-1]["record_bytes"],
            },
            "drum_banks": {
                "offset": DRUM_BANK_OFFSET,
                "offset_hex": f"0x{DRUM_BANK_OFFSET:05X}",
                "families": list(BANK_FAMILY_NAMES),
                "programs_per_family": DRUM_BANK_PROGRAM_COUNT,
                "end_exclusive": DRUM_BANK_OFFSET + DRUM_BANK_FAMILY_COUNT * DRUM_BANK_PROGRAM_COUNT,
            },
            "drum_voices": {
                "offset": DRUM_VOICE_OFFSET,
                "offset_hex": f"0x{DRUM_VOICE_OFFSET:05X}",
                "count": DRUM_VOICE_COUNT,
                "record_bytes": DRUM_VOICE_BYTES,
                "end_exclusive": DRUM_VOICE_OFFSET + DRUM_VOICE_COUNT * DRUM_VOICE_BYTES,
            },
            "drum_kits": {
                "offset": DRUM_KIT_OFFSET,
                "offset_hex": f"0x{DRUM_KIT_OFFSET:05X}",
                "count": DRUM_KIT_COUNT,
                "notes_per_kit": DRUM_KIT_NOTE_COUNT,
                "record_bytes_per_note": DRUM_KIT_ENTRY_BYTES,
                "end_exclusive": DRUM_KIT_OFFSET + DRUM_KIT_COUNT * DRUM_KIT_NOTE_COUNT * DRUM_KIT_ENTRY_BYTES,
            },
            "sfx_voice_references": {
                "offset": SFX_VOICE_REFERENCE_OFFSET,
                "offset_hex": f"0x{SFX_VOICE_REFERENCE_OFFSET:05X}",
                "count": SFX_VOICE_REFERENCE_COUNT,
                "record_bytes": SFX_VOICE_REFERENCE_BYTES,
                "end_exclusive": SFX_VOICE_REFERENCE_OFFSET + SFX_VOICE_REFERENCE_COUNT * SFX_VOICE_REFERENCE_BYTES,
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
        "drum_voice_records": drum_voice_records if include_records else [],
        "drum_bank_records": drum_bank_records if include_records else [],
        "drum_kit_records": drum_kit_records if include_records else [],
        "sfx_voice_reference_records": sfx_voice_reference_records if include_records else [],
        "sample_descriptor_records": sample_records if include_records else [],
        "swp00_sample_candidate_records": sample_candidate_records if include_records else [],
        "swp00_embedded_drum_sample_candidate_records": (
            drum_sample_candidate_records if include_records else []
        ),
        "sample_set_reference_records": sample_set_records if include_records else [],
        "sample_set_reference_analysis": sample_set_reference_analysis,
    }
    return report



def annotate_sample_candidates_with_wave_rom(
    report: dict[str, object],
    wave_rom: bytes,
) -> dict[str, object]:
    """Hash candidate sample byte spans against the supplied MU10 Wave ROM 1."""
    if len(wave_rom) != MU10_WAVE_ROM_BYTES:
        raise ValueError(
            f"MU10 Wave ROM 1 must be exactly 0x{MU10_WAVE_ROM_BYTES:X} bytes; "
            f"got {len(wave_rom)}"
        )

    wave_digest = digest(wave_rom)
    image_reference = {
        "filename": MU10_WAVE_ROM_FILENAME,
        "size_bytes": MU10_WAVE_ROM_BYTES,
        "crc32": MU10_WAVE_ROM_REFERENCE_CRC32,
        "sha1": MU10_WAVE_ROM_REFERENCE_SHA1,
        "matches_crc32": wave_digest["crc32"] == MU10_WAVE_ROM_REFERENCE_CRC32,
        "matches_sha1": wave_digest["sha1"] == MU10_WAVE_ROM_REFERENCE_SHA1,
    }
    counts = {
        "melodic_slices_read": 0,
        "melodic_slices_all_zero": 0,
        "melodic_slices_all_ff": 0,
        "drum_slices_read": 0,
        "drum_slices_all_zero": 0,
        "drum_slices_all_ff": 0,
        "candidate_spans_not_ready": 0,
        "candidate_spans_outside_wave_rom": 0,
    }

    families = (
        ("swp00_sample_candidate_records", "melodic"),
        ("swp00_embedded_drum_sample_candidate_records", "drum"),
    )
    for record_key, family in families:
        candidates = report.get(record_key, [])
        if not isinstance(candidates, list):
            raise ValueError(f"{record_key} must be a list before Wave ROM annotation")
        for candidate in candidates:
            if not isinstance(candidate, dict):
                continue
            if candidate.get("candidate_status") != "candidate_only":
                candidate["wave_rom_slice"] = {
                    "status": "candidate_not_ready",
                    "candidate_status": candidate.get("candidate_status"),
                }
                counts["candidate_spans_not_ready"] += 1
                continue

            start = candidate.get("data_address")
            length = candidate.get("encoded_byte_length")
            if not isinstance(start, int) or not isinstance(length, int) or length <= 0:
                candidate["wave_rom_slice"] = {"status": "invalid_candidate_span"}
                counts["candidate_spans_not_ready"] += 1
                continue
            end = start + length
            if start < 0 or end > len(wave_rom):
                candidate["wave_rom_slice"] = {
                    "status": "outside_supplied_wave_rom",
                    "start_byte": start,
                    "end_byte_exclusive": end,
                }
                counts["candidate_spans_outside_wave_rom"] += 1
                continue

            sample_bytes = wave_rom[start:end]
            sample_digest = digest(sample_bytes)
            all_zero = not any(sample_bytes)
            all_ff = all(value == 0xFF for value in sample_bytes)
            candidate["wave_rom_slice"] = {
                "status": "read",
                "start_byte": start,
                "end_byte_exclusive": end,
                "distinct_byte_values": len(set(sample_bytes)),
                "all_zero": all_zero,
                "all_ff": all_ff,
                "digest": sample_digest,
            }
            counts[f"{family}_slices_read"] += 1
            if all_zero:
                counts[f"{family}_slices_all_zero"] += 1
            if all_ff:
                counts[f"{family}_slices_all_ff"] += 1

    report["wave_rom1_reference"] = {
        "image_digest": wave_digest,
        "mame_reference": image_reference,
        "distinct_byte_values_in_image": len(set(wave_rom)),
        "note": (
            "Sample-span hashes are MU10-only address checks. They do not prove "
            "CS1x chip-select mapping or Wave ROM 2 coverage."
        ),
    }
    statistics = report.setdefault("statistics", {})
    if isinstance(statistics, dict):
        statistics.update({
            f"wave_rom1_{key}": value for key, value in counts.items()
        })
    return report


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "firmware", type=pathlib.Path,
        help="local 512 KiB MU10 firmware dump or MAME mu10.zip",
    )
    parser.add_argument("--wave-rom1", type=pathlib.Path,
                        help="optional local 4 MiB MU10 Wave ROM 1 or mu10.zip")
    parser.add_argument("--json-report", type=pathlib.Path, help="write full JSON report")
    parser.add_argument("--summary-only", action="store_true", help="omit record arrays from JSON")
    args = parser.parse_args()

    if not args.firmware.is_file():
        parser.error(f"firmware file not found: {args.firmware}")
    try:
        raw = read_mu10_firmware_input(args.firmware)
        need_records_for_wave_check = args.wave_rom1 is not None
        report = parse_firmware(
            raw, include_records=(not args.summary_only or need_records_for_wave_check)
        )
        if args.wave_rom1 is not None:
            wave_rom1 = read_mu10_wave_rom1_input(args.wave_rom1)
            annotate_sample_candidates_with_wave_rom(report, wave_rom1)
            if args.summary_only:
                for key in (
                    "normal_voice_records", "program_bank_records", "bank_list_records",
                    "drum_voice_records", "drum_bank_records", "drum_kit_records",
                    "sfx_voice_reference_records", "sample_descriptor_records",
                    "swp00_sample_candidate_records",
                    "swp00_embedded_drum_sample_candidate_records",
                    "sample_set_reference_records",
                ):
                    report[key] = []
    except (OSError, ValueError) as exc:
        parser.error(str(exc))

    ref = report["mame_reference"]
    print("Source model: MU10 (cross-model reference only)")
    print(f"Firmware bytes: {report['raw_firmware']['size_bytes']}")
    print(f"CRC32: {report['raw_firmware']['crc32']}")
    print(f"SHA1: {report['raw_firmware']['sha1']}")
    print(f"SHA256: {report['raw_firmware']['sha256']}")
    print(f"MAME firmware hash match: {ref['matches_crc32'] and ref['matches_sha1']}")
    if args.wave_rom1 is not None:
        wave_ref = report["wave_rom1_reference"]
        wave_mame = wave_ref["mame_reference"]
        print(
            "MU10 Wave ROM 1 hash match: "
            f"{wave_mame['matches_crc32'] and wave_mame['matches_sha1']}"
        )
    print(
        f"Sample descriptors: {SAMPLE_DESCRIPTOR_COUNT} x {SAMPLE_DESCRIPTOR_BYTES} bytes "
        f"at 0x{SAMPLE_DESCRIPTOR_OFFSET:05X}"
    )
    print(
        f"Wave/sample reference words: {SAMPLE_SET_REFERENCE_COUNT} x "
        f"{SAMPLE_SET_REFERENCE_BYTES} bytes at 0x{SAMPLE_SET_REFERENCE_OFFSET:05X}"
    )

    stats = report["statistics"]
    print(f"Normal voices/elements: {stats['normal_voice_records']} / {stats['normal_voice_elements']}")
    print(f"Resolved bank/program voice links: {stats['normal_voice_program_links_resolved']} / {stats['normal_voice_program_links_total']}")
    print(f"Sample formats: {stats['sample_descriptor_formats']}")
    print(f"Drum voices with embedded samples: {stats['drum_voices_with_embedded_sample']}")
    print(f"Drum voices referencing SFX: {stats['drum_voices_referencing_sfx']}")
    print(f"Resolved SFX voice references: {stats['sfx_voice_references_resolved']} / {SFX_VOICE_REFERENCE_COUNT}")
    if args.wave_rom1 is not None:
        print(
            "Wave ROM slices read (melodic/drum): "
            f"{stats['wave_rom1_melodic_slices_read']} / "
            f"{stats['wave_rom1_drum_slices_read']}"
        )
        print(
            "All-0xFF sample spans (melodic/drum): "
            f"{stats['wave_rom1_melodic_slices_all_ff']} / "
            f"{stats['wave_rom1_drum_slices_all_ff']}"
        )
    print(
        "SWP00 sample candidates (MU10-only hypotheses): "
        f"{stats['swp00_sample_candidates_ready']} / {SAMPLE_DESCRIPTOR_COUNT}"
    )
    print(
        "Embedded drum sample candidates (separate 22-bit address field): "
        f"{stats['swp00_embedded_drum_sample_candidates']}"
    )
    refs = report["sample_set_reference_analysis"]
    print("Wave ID -> sample descriptor mapping: unresolved")
    print(
        "Sample Set words: "
        f"{refs['entry_count']} entries, {refs['unique_raw_word_count']} unique, "
        f"{refs['duplicate_entry_count']} duplicates"
    )
    print(
        "Raw-word candidates only: "
        f"descriptor ordinals={refs['descriptor_ordinal_candidate_count']}, "
        f"aligned 16-byte offsets={refs['descriptor_byte_offset_candidate_count']}"
    )
    top_words = refs["top_16_raw_word_frequencies"][:8]
    if top_words:
        print(
            "Most frequent Sample Set words: "
            + ", ".join(
                f"0x{item['raw_reference_word']:04X} x{item['count']}"
                for item in top_words
            )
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
