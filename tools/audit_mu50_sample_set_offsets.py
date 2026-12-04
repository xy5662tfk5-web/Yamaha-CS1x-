#!/usr/bin/env python3
"""Audit Yamaha MU50 Wave ID to sample-descriptor references.

The input is a locally supplied MU50 MAME ZIP or raw MU50 firmware image.
This tool reads ROM bytes in memory, never extracts them, and never writes
ROM contents to its JSON report. Results describe MU50 only.
"""
from __future__ import annotations

import argparse
import collections
import hashlib
import json
import pathlib
import zipfile
import zlib

FIRMWARE_BYTES = 0x80000
NORMAL_VOICE_OFFSET = 323584
NORMAL_VOICE_COUNT = 743
SAMPLE_DESCRIPTOR_OFFSET = 460774
SAMPLE_DESCRIPTOR_COUNT = 1141
SAMPLE_DESCRIPTOR_BYTES = 16
SAMPLE_SET_OFFSET = 479030
SAMPLE_SET_COUNT = 247
SAMPLE_SET_ENTRY_BYTES = 2
MU50_WAVE_ROM1_FILENAME = "xq057c0.ic18"
MU50_WAVE_ROM2_FILENAME = "xq058c0.ic19"
MU50_WAVE_ROM_MEMBER_BYTES = 0x200000
MU50_WAVE_ROM_BYTES = 0x400000
MU50_WAVE_ROM_CRC32 = "4261C0BC"
MU50_WAVE_ROM_SHA1 = "5286B933976F9E3A9CA82523B8D591B616CF9479"
MAME_SWP00_SOURCE = "https://github.com/mamedev/mame/blob/a66f101c924ed315f0c3dfe12aa2d5a3b7ede99a/src/devices/sound/swp00.cpp"
MAME_MU50_DRIVER_SOURCE = "https://github.com/mamedev/mame/blob/a66f101c924ed315f0c3dfe12aa2d5a3b7ede99a/src/mame/yamaha/ymmu50.cpp"

PROFILES = {
    "xq332e0.bin": {
        "label": "MAME MU50 alternate firmware image",
        "crc32": "6FE5BDF5",
        "sha1": "74BB630F8CC575E059CC52CD43B3310E09F26A49",
    },
    "yamaha_mu50.bin": {
        "label": "MU50 firmware v1.04",
        "crc32": "507168AD",
        "sha1": "58C41F10D292CAC35EF0E8F93029FBC4685DF586",
    },
    "xr174c0.ic7": {
        "label": "MU50 firmware v1.05",
        "crc32": "902520A4",
        "sha1": "9CA892920598F9FDF08544DAC4C0E54E7D46EE3C",
    },
}


def digest(data: bytes) -> dict[str, object]:
    return {
        "size_bytes": len(data),
        "crc32": f"{zlib.crc32(data) & 0xFFFFFFFF:08X}",
        "sha1": hashlib.sha1(data).hexdigest().upper(),
        "sha256": hashlib.sha256(data).hexdigest().upper(),
    }


def word_swap_16(data: bytes) -> bytes:
    if len(data) % 2:
        raise ValueError("firmware image size must be even")
    swapped = bytearray(data)
    for offset in range(0, len(data), 2):
        swapped[offset] = data[offset + 1]
        swapped[offset + 1] = data[offset]
    return bytes(swapped)


def read_firmware_inputs(path: pathlib.Path, profile: str | None = None) -> list[tuple[str, bytes]]:
    """Read known MU50 firmware members from a ZIP, or a single raw image."""
    if path.suffix.lower() != ".zip":
        if not path.is_file():
            raise ValueError(f"firmware file not found: {path}")
        if profile is None:
            profile = path.name.lower()
        if profile not in PROFILES:
            raise ValueError(
                "raw firmware filename/profile must identify xq332e0.bin, "
                "yamaha_mu50.bin or xr174c0.ic7; use --profile"
            )
        data = path.read_bytes()
        if len(data) != FIRMWARE_BYTES:
            raise ValueError(f"{path.name} must be exactly {FIRMWARE_BYTES} bytes")
        return [(profile, data)]

    try:
        with zipfile.ZipFile(path, "r") as archive:
            found: list[tuple[str, bytes]] = []
            for name in PROFILES:
                matches = [
                    item for item in archive.infolist()
                    if not item.is_dir()
                    and pathlib.PurePosixPath(item.filename).name.lower() == name
                ]
                if len(matches) > 1:
                    raise ValueError(f"ZIP contains duplicate {name} members")
                if not matches:
                    continue
                if matches[0].file_size != FIRMWARE_BYTES:
                    raise ValueError(f"{name} must be exactly {FIRMWARE_BYTES} bytes")
                data = archive.read(matches[0])
                if len(data) != FIRMWARE_BYTES:
                    raise ValueError(f"decompressed {name} size mismatch")
                found.append((name, data))
    except zipfile.BadZipFile as exc:
        raise ValueError(f"invalid MU50 ZIP archive: {path}") from exc

    if not found:
        raise ValueError("ZIP contains none of the recognized MU50 firmware members")
    return found


def parse_normal_voice_wave_ids(data: bytes) -> tuple[list[int], int]:
    """Walk the 743 variable-length normal-voice records and return Wave IDs."""
    position = NORMAL_VOICE_OFFSET
    wave_ids: list[int] = []
    for voice_index in range(NORMAL_VOICE_COUNT):
        if position + 10 > len(data):
            raise ValueError(f"normal voice {voice_index} header exceeds firmware")
        element_flags = data[position + 1]
        element_count = max(1, element_flags.bit_length())
        if element_count not in (1, 2):
            raise ValueError(
                f"normal voice {voice_index} has unsupported element flags "
                f"0x{element_flags:02X}"
            )
        record_end = position + 10 + element_count * 80
        if record_end > len(data):
            raise ValueError(f"normal voice {voice_index} record exceeds firmware")
        for element_index in range(element_count):
            element = position + 10 + element_index * 80
            wave_ids.append((data[element] << 7) | data[element + 1])
        position = record_end
    return wave_ids, position


def _note_range_check(records: list[bytes]) -> dict[str, object]:
    ranges: list[tuple[int, int]] = []
    for record in records:
        low = record[14]
        high = 127 if record[15] == 0xFF else record[15]
        if low > high or high > 127:
            return {"valid": False, "reason": "invalid_note_limit"}
        ranges.append((low, high))
    ranges.sort()
    cursor = 0
    for low, high in ranges:
        if low != cursor:
            return {
                "valid": False,
                "reason": "note_range_gap_or_overlap",
                "cursor": cursor,
                "next_low": low,
                "next_high": high,
            }
        cursor = high + 1
    return {"valid": cursor == 128, "reason": None if cursor == 128 else "note_range_tail"}



def read_wave_rom_pair(path: pathlib.Path) -> bytes:
    """Read the two 2-MiB MAME MU50 Wave ROM members in mapped address order."""
    if path.suffix.lower() != ".zip":
        data = path.read_bytes()
        if len(data) != MU50_WAVE_ROM_BYTES:
            raise ValueError(
                f"combined MU50 Wave ROM image must be exactly "
                f"{MU50_WAVE_ROM_BYTES} bytes; got {len(data)}"
            )
        return data

    try:
        with zipfile.ZipFile(path, "r") as archive:
            members: list[bytes] = []
            for name in (MU50_WAVE_ROM1_FILENAME, MU50_WAVE_ROM2_FILENAME):
                matches = [
                    item for item in archive.infolist()
                    if not item.is_dir()
                    and pathlib.PurePosixPath(item.filename).name.lower() == name
                ]
                if len(matches) != 1:
                    raise ValueError(
                        f"MAME ZIP must contain exactly one {name}; found {len(matches)}"
                    )
                if matches[0].file_size != MU50_WAVE_ROM_MEMBER_BYTES:
                    raise ValueError(
                        f"{name} must be exactly {MU50_WAVE_ROM_MEMBER_BYTES} bytes"
                    )
                member = archive.read(matches[0])
                if len(member) != MU50_WAVE_ROM_MEMBER_BYTES:
                    raise ValueError(f"decompressed {name} size mismatch")
                members.append(member)
    except zipfile.BadZipFile as exc:
        raise ValueError(f"invalid MU50 Wave ROM ZIP archive: {path}") from exc

    return members[0] + members[1]


def swp00_sample_window_relative_bytes(
    attack_samples: int,
    loop_samples: int,
    format_control: int,
) -> tuple[int, int]:
    """Return exact [start,end) byte footprint relative to the loop anchor.

    These bounds model the MAME SWP00 streaming block:
    - PCM16/PCM8 read the current sample and its interpolation neighbour.
    - PCM12 reproduces the four read_12() branches and aligned 16-bit reads;
      simple group rounding can overstate some edge cases.
    - DPCM reads an encoded delta at m_pos+1, beginning at 1-attack and
      resetting its encoded cursor to 1 at a loop boundary.
    """
    format_code = (format_control >> 6) & 0x03
    loop_fraction = (format_control & 0x3F) if format_code != 3 else 0
    if attack_samples < 0 or loop_samples < 0:
        raise ValueError("invalid SWP00 sample counts")

    if loop_samples > 0:
        first_position = -attack_samples if attack_samples else 0
        last_position = loop_samples - 1
        # On a PCM loop wrap SWP00 adds the low-six-bit fraction to the
        # residual phase. If that addition overflows, m_pos advances once
        # more after subtracting the loop length. Include that skipped-to
        # position and its interpolation neighbour. DPCM uses these bits as
        # predictor smoothing, so it does not receive this extra loop guard.
        if loop_fraction:
            last_position += 1
    elif attack_samples > 0:
        first_position = -attack_samples
        last_position = -1
    else:
        first_position = 0
        last_position = 0

    if format_code == 0:  # read_16(): read_word(2*p), read_word(2*p+2)
        return first_position * 2, (last_position + 2) * 2

    if format_code == 2:  # read_8(): read_byte(p), read_byte(p+1)
        return first_position, last_position + 2

    if format_code == 3:  # read_8c(): deltas at encoded cursor p+1
        first_byte = 1 - attack_samples if attack_samples else 1
        last_byte_exclusive = last_position + 2
        return first_byte, last_byte_exclusive

    # read_12(): byte offsets within one four-sample/six-byte group.
    # For p mod 4, MAME reads these 16-bit words:
    #   0 -> [base, base+4)
    #   1 -> [base, base+6)
    #   2 -> [base+2, base+6)
    #   3 -> [base+4, base+8)
    def branch_bounds(position: int) -> tuple[int, int]:
        base = (position // 4) * 6
        residue = position & 3
        if residue == 0:
            return base, base + 4
        if residue == 1:
            return base, base + 6
        if residue == 2:
            return base + 2, base + 6
        return base + 4, base + 8

    bounds: list[tuple[int, int]] = []
    # Read footprints repeat every four sample positions. Inspect the first
    # and last occurrence of each residue instead of iterating up to 65,535.
    for residue in range(4):
        first = first_position + ((residue - (first_position & 3)) & 3)
        last = last_position - ((last_position - residue) & 3)
        if first <= last:
            bounds.append(branch_bounds(first))
            if last != first:
                bounds.append(branch_bounds(last))
    if not bounds:
        bounds.append(branch_bounds(first_position))
    return min(item[0] for item in bounds), max(item[1] for item in bounds)


def audit_wave_rom_sample_spans(
    descriptors: list[bytes],
    wave_rom: bytes,
) -> dict[str, object]:
    """Check every descriptor-derived sample window against a real MU50 Wave ROM."""
    if len(wave_rom) != MU50_WAVE_ROM_BYTES:
        raise ValueError(
            f"MU50 Wave ROM pair must be exactly {MU50_WAVE_ROM_BYTES} bytes"
        )
    image_digest = digest(wave_rom)
    status_counts: collections.Counter[str] = collections.Counter()
    format_counts: collections.Counter[str] = collections.Counter()
    distinct_byte_counts: collections.Counter[int] = collections.Counter()
    all_zero_count = 0
    all_ff_count = 0
    sample_records: list[dict[str, object]] = []

    format_names = ("pcm16", "pcm12", "pcm8", "dpcm")
    for index, record in enumerate(descriptors):
        format_code = (record[12] >> 6) & 0x03
        format_name = format_names[format_code]
        attack_samples = int.from_bytes(record[4:6], "big")
        loop_samples = int.from_bytes(record[7:9], "big")
        loop_anchor = int.from_bytes(record[9:12], "big")
        relative_start, relative_end = swp00_sample_window_relative_bytes(
            attack_samples, loop_samples, record[12]
        )
        start = loop_anchor + relative_start
        end = loop_anchor + relative_end

        if end <= start:
            status = "unsupported_format_or_span"
        elif start < 0:
            status = "underflow"
        elif end > len(wave_rom):
            status = "overflow"
        else:
            status = "in_range"

        sample_record: dict[str, object] = {
            "descriptor_index": index,
            "format": format_name,
            "format_control": record[12],
            "loop_fraction_6bit": (
                record[12] & 0x3F if format_code != 3 else None
            ),
            "extra_loop_wrap_guard_samples": (
                1 if format_code != 3 and loop_samples > 0
                and (record[12] & 0x3F) else 0
            ),
            "attack_length_samples": attack_samples,
            "loop_length_samples": loop_samples,
            "loop_anchor_address": loop_anchor,
            "relative_data_start_byte": relative_start,
            "relative_data_end_byte_exclusive": relative_end,
            "data_start_byte": start,
            "data_end_byte_exclusive": end,
            "encoded_byte_count": max(0, end - start),
            "span_method": (
                "mame_swp00_read_footprint_nominal_position_sweep_with_"
                "interpolation_and_pcm_loop_fraction_guard"
            ),
            "pitch_scope": (
                "Nominal source-position sweep only; dynamic MIDI pitch ratios "
                "and external pitch modulation are not bounded by this span."
            ),
            "status": status,
        }
        status_counts[status] += 1
        format_counts[format_name] += 1

        if status == "in_range":
            sample_bytes = wave_rom[start:end]
            all_zero = not any(sample_bytes)
            all_ff = all(value == 0xFF for value in sample_bytes)
            distinct = len(set(sample_bytes))
            if all_zero:
                all_zero_count += 1
            if all_ff:
                all_ff_count += 1
            distinct_byte_counts[distinct] += 1
            sample_record.update({
                "all_zero": all_zero,
                "all_ff": all_ff,
                "distinct_byte_values": distinct,
                "slice_sha256": hashlib.sha256(sample_bytes).hexdigest().upper(),
            })
        sample_records.append(sample_record)

    mame_match = (
        image_digest["crc32"] == MU50_WAVE_ROM_CRC32
        and image_digest["sha1"] == MU50_WAVE_ROM_SHA1
    )
    return {
        "wave_rom_pair": [MU50_WAVE_ROM1_FILENAME, MU50_WAVE_ROM2_FILENAME],
        "address_order": (
            f"{MU50_WAVE_ROM1_FILENAME} at 0x000000, then "
            f"{MU50_WAVE_ROM2_FILENAME} at 0x200000"
        ),
        "mame_driver_source": MAME_MU50_DRIVER_SOURCE,
        "mame_swp00_read_footprint_source": MAME_SWP00_SOURCE,
        "image_digest": image_digest,
        "mame_reference": {
            "size_bytes": MU50_WAVE_ROM_BYTES,
            "crc32": MU50_WAVE_ROM_CRC32,
            "sha1": MU50_WAVE_ROM_SHA1,
            "matches_crc32": image_digest["crc32"] == MU50_WAVE_ROM_CRC32,
            "matches_sha1": image_digest["sha1"] == MU50_WAVE_ROM_SHA1,
            "matches_both": mame_match,
        },
        "descriptor_span_validation": {
            "descriptor_count": len(descriptors),
            "sample_windows_in_range": status_counts["in_range"],
            "sample_windows_underflow": status_counts["underflow"],
            "sample_windows_overflow": status_counts["overflow"],
            "sample_windows_unsupported": status_counts["unsupported_format_or_span"],
            "all_windows_in_range": (
                status_counts["in_range"] == len(descriptors)
            ),
            "all_zero_sample_windows": all_zero_count,
            "all_ff_sample_windows": all_ff_count,
            "sample_format_counts": dict(sorted(format_counts.items())),
            "distinct_byte_value_count_histogram": dict(
                sorted(distinct_byte_counts.items())
            ),
        },
        "sample_window_records": sample_records,
        "pitch_scope_note": (
            "The calculated byte windows cover the nominal descriptor source-"
            "position sweep, MAME PCM/DPCM read footprints, interpolation "
            "neighbours and the possible extra PCM position after fractional "
            "loop wrap. They are not a worst-case bound for every MIDI pitch "
            "ratio or external pitch modulation."
        ),
        "interpretation": (
            "MU50 firmware descriptor byte windows for nominal sample-position "
            "progression checked against the MU50 physical Wave ROM pair in "
            "MAME address order. This validates MU50 only and does not establish "
            "the CS1x IC20/IC21 bus mapping."
        ),
    }


def audit_firmware(
    raw: bytes,
    filename: str,
    wave_rom: bytes | None = None,
) -> dict[str, object]:
    if len(raw) != FIRMWARE_BYTES:
        raise ValueError(
            f"{filename} must be exactly 0x{FIRMWARE_BYTES:X} bytes; got {len(raw)}"
        )
    profile = PROFILES.get(filename.lower())
    if profile is None:
        raise ValueError(f"unsupported MU50 firmware member: {filename}")
    raw_hash = digest(raw)
    data = word_swap_16(raw)

    descriptors_end = (
        SAMPLE_DESCRIPTOR_OFFSET
        + SAMPLE_DESCRIPTOR_COUNT * SAMPLE_DESCRIPTOR_BYTES
    )
    sets_end = SAMPLE_SET_OFFSET + SAMPLE_SET_COUNT * SAMPLE_SET_ENTRY_BYTES
    if descriptors_end != SAMPLE_SET_OFFSET:
        raise ValueError("sample descriptor table is not immediately followed by Sample Sets")
    if sets_end > len(data):
        raise ValueError("Sample Sets table exceeds firmware")

    descriptors = [
        data[offset:offset + SAMPLE_DESCRIPTOR_BYTES]
        for offset in range(
            SAMPLE_DESCRIPTOR_OFFSET, descriptors_end, SAMPLE_DESCRIPTOR_BYTES
        )
    ]
    raw_references = [
        int.from_bytes(data[offset:offset + 2], "big")
        for offset in range(SAMPLE_SET_OFFSET, sets_end, SAMPLE_SET_ENTRY_BYTES)
    ]

    descriptor_table_bytes = SAMPLE_DESCRIPTOR_COUNT * SAMPLE_DESCRIPTOR_BYTES
    live_references = raw_references[:-1]
    end_sentinel = raw_references[-1]
    aligned = [value % SAMPLE_DESCRIPTOR_BYTES == 0 for value in raw_references]
    in_range = [0 <= value < descriptor_table_bytes for value in live_references]
    strictly_increasing = all(
        left < right for left, right in zip(raw_references, raw_references[1:])
    )
    sentinel_valid = end_sentinel == descriptor_table_bytes
    live_offsets_valid = all(aligned[:-1]) and all(in_range)

    groups: list[dict[str, object]] = []
    size_histogram: collections.Counter[int] = collections.Counter()
    note_range_valid_count = 0
    note_range_invalid: list[dict[str, object]] = []

    if live_offsets_valid and sentinel_valid and strictly_increasing:
        starts = [value // SAMPLE_DESCRIPTOR_BYTES for value in live_references]
        ends = starts[1:] + [SAMPLE_DESCRIPTOR_COUNT]
        for wave_id, (start, end) in enumerate(zip(starts, ends)):
            size = end - start
            size_histogram[size] += 1
            range_check = _note_range_check(descriptors[start:end])
            if range_check["valid"]:
                note_range_valid_count += 1
            else:
                note_range_invalid.append({
                    "wave_id": wave_id,
                    "descriptor_start": start,
                    "descriptor_end_exclusive": end,
                    **range_check,
                })
            groups.append({
                "wave_id": wave_id,
                "raw_reference_word": raw_references[wave_id],
                "descriptor_start_index": start,
                "descriptor_end_index_exclusive": end,
                "descriptor_count": size,
                "note_ranges_cover_0_127_without_gap_or_overlap": range_check["valid"],
            })

    wave_ids, normal_voice_end = parse_normal_voice_wave_ids(data)
    invalid_voice_ids = sorted(set(wave_id for wave_id in wave_ids if wave_id >= len(live_references)))
    referenced_wave_ids = sorted(set(wave_ids))
    descriptor_payload = data[SAMPLE_DESCRIPTOR_OFFSET:descriptors_end]
    sample_set_payload = data[SAMPLE_SET_OFFSET:sets_end]

    return {
        "source_model": "Yamaha MU50",
        "target_model": None,
        "firmware_filename": filename,
        "firmware_label": profile["label"],
        "firmware_digest": raw_hash,
        "mame_reference": {
            "crc32": profile["crc32"],
            "sha1": profile["sha1"],
            "matches_crc32": raw_hash["crc32"] == profile["crc32"],
            "matches_sha1": raw_hash["sha1"] == profile["sha1"],
        },
        "normalization": "byte-swap each 16-bit word before table parsing",
        "tables": {
            "normal_voices": {
                "offset": NORMAL_VOICE_OFFSET,
                "count": NORMAL_VOICE_COUNT,
                "parsed_end_exclusive": normal_voice_end,
                "wave_element_count": len(wave_ids),
            },
            "sample_descriptors": {
                "offset": SAMPLE_DESCRIPTOR_OFFSET,
                "count": SAMPLE_DESCRIPTOR_COUNT,
                "record_bytes": SAMPLE_DESCRIPTOR_BYTES,
                "end_exclusive": descriptors_end,
                "sha256": hashlib.sha256(descriptor_payload).hexdigest().upper(),
            },
            "sample_set_references": {
                "offset": SAMPLE_SET_OFFSET,
                "count": SAMPLE_SET_COUNT,
                "record_bytes": SAMPLE_SET_ENTRY_BYTES,
                "end_exclusive": sets_end,
                "sha256": hashlib.sha256(sample_set_payload).hexdigest().upper(),
            },
        },
        "sample_set_reference_interpretation": (
            "relative_byte_offset_to_16_byte_sample_descriptor_table"
            if live_offsets_valid and sentinel_valid and strictly_increasing
            else "not_verified"
        ),
        "sample_set_reference_validation": {
            "table_is_adjacent_to_sample_descriptors": descriptors_end == SAMPLE_SET_OFFSET,
            "all_live_offsets_16_byte_aligned": all(aligned[:-1]),
            "all_live_offsets_within_descriptor_table": all(in_range),
            "live_offsets_strictly_increasing": strictly_increasing,
            "live_reference_count": len(live_references),
            "end_sentinel_wave_id": SAMPLE_SET_COUNT - 1,
            "end_sentinel_value": end_sentinel,
            "end_sentinel_equals_descriptor_table_size": sentinel_valid,
            "descriptor_groups_partition_all_records": (
                sum(int(group["descriptor_count"]) for group in groups)
                == SAMPLE_DESCRIPTOR_COUNT
            ),
            "group_count": len(groups),
            "descriptor_group_sizes": dict(sorted(size_histogram.items())),
            "groups_with_complete_nonoverlapping_note_ranges": note_range_valid_count,
            "groups_with_note_range_anomalies": note_range_invalid,
        },
        "voice_wave_id_validation": {
            "element_count": len(wave_ids),
            "unique_wave_id_count": len(referenced_wave_ids),
            "referenced_wave_ids": referenced_wave_ids,
            "wave_id_246_sentinel_used_by_voice": 246 in wave_ids,
            "invalid_wave_ids": invalid_voice_ids,
            "all_voice_wave_ids_resolve_to_live_sample_sets": not invalid_voice_ids,
        },
        "wave_id_groups": groups,
        "wave_rom_sample_span_validation": (
            audit_wave_rom_sample_spans(descriptors, wave_rom)
            if wave_rom is not None else None
        ),
    }


def compare_firmware_reports(reports: list[dict[str, object]]) -> dict[str, object]:
    if len(reports) < 2:
        return {
            "firmware_count": len(reports),
            "descriptor_tables_byte_identical": None,
            "sample_set_tables_byte_identical": None,
        }
    descriptor_hashes = {
        item["tables"]["sample_descriptors"]["sha256"] for item in reports
    }
    sample_set_hashes = {
        item["tables"]["sample_set_references"]["sha256"] for item in reports
    }
    return {
        "firmware_count": len(reports),
        "descriptor_tables_byte_identical": len(descriptor_hashes) == 1,
        "sample_set_tables_byte_identical": len(sample_set_hashes) == 1,
        "descriptor_table_sha256_values": sorted(descriptor_hashes),
        "sample_set_table_sha256_values": sorted(sample_set_hashes),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("firmware", type=pathlib.Path, help="local MU50 firmware dump or mu50.zip")
    parser.add_argument("--profile", choices=sorted(PROFILES), help="profile name for a raw firmware file")
    parser.add_argument(
        "--wave-rom-pair", type=pathlib.Path,
        help="optional combined 4 MiB Wave ROM image or MAME mu50.zip; ZIP firmware input uses the same ZIP by default",
    )
    parser.add_argument("--json-report", type=pathlib.Path, help="write audit JSON")
    args = parser.parse_args()

    try:
        inputs = read_firmware_inputs(args.firmware, args.profile)
        wave_source = args.wave_rom_pair
        if wave_source is None and args.firmware.suffix.lower() == ".zip":
            wave_source = args.firmware
        wave_rom = read_wave_rom_pair(wave_source) if wave_source is not None else None
        reports = [
            audit_firmware(data, name, wave_rom)
            for name, data in inputs
        ]
    except (OSError, ValueError) as exc:
        parser.error(str(exc))

    report = {
        "format": "MU50_SAMPLE_SET_OFFSET_AUDIT_V1",
        "source_model": "Yamaha MU50",
        "target_model": None,
        "conclusion_scope": (
            "Directly verified against the MU50 firmware images listed below; "
            "not asserted to be a CS1x firmware table."
        ),
        "firmware_reports": reports,
        "cross_firmware_comparison": compare_firmware_reports(reports),
    }
    for item in reports:
        validation = item["sample_set_reference_validation"]
        voice = item["voice_wave_id_validation"]
        print(
            f"{item['firmware_filename']}: "
            f"{validation['live_reference_count']} live byte-offset references, "
            f"sentinel=0x{validation['end_sentinel_value']:04X}, "
            f"{validation['groups_with_complete_nonoverlapping_note_ranges']}/"
            f"{validation['group_count']} note groups valid, "
            f"{voice['unique_wave_id_count']} Wave IDs used by normal voices"
        )
        print(
            "  byte offsets strictly increasing/aligned: "
            f"{validation['live_offsets_strictly_increasing']}/"
            f"{validation['all_live_offsets_16_byte_aligned']}"
        )
        wave_check = item["wave_rom_sample_span_validation"]
        if wave_check is not None:
            span = wave_check["descriptor_span_validation"]
            print(
                "  Wave ROM sample windows in range: "
                f"{span['sample_windows_in_range']}/{span['descriptor_count']}; "
                f"underflow={span['sample_windows_underflow']}, "
                f"overflow={span['sample_windows_overflow']}"
            )
            print(
                "  Wave ROM MAME hash match: "
                f"{wave_check['mame_reference']['matches_both']}"
            )
    print("Cross-firmware tables identical: "
          f"{report['cross_firmware_comparison']['descriptor_tables_byte_identical']} descriptors, "
          f"{report['cross_firmware_comparison']['sample_set_tables_byte_identical']} Sample Sets")

    if args.json_report is not None:
        if args.json_report.resolve() == args.firmware.resolve():
            parser.error("--json-report must not overwrite the source firmware/archive")
        if wave_source is not None and args.json_report.resolve() == wave_source.resolve():
            parser.error("--json-report must not overwrite the source Wave ROM image/archive")
        if not args.json_report.parent.exists():
            parser.error(f"JSON report directory does not exist: {args.json_report.parent}")
        args.json_report.write_text(
            json.dumps(report, indent=2, sort_keys=True) + "\n",
            encoding="utf-8",
        )
        print(f"JSON report: {args.json_report}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
