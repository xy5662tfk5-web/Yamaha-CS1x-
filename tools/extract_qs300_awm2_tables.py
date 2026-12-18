#!/usr/bin/env python3
"""Extract QS300 H8 SubCPU AWM2 Wave Number -> sample-descriptor directory.

Metadata-only: verifies xq056e0.ic09, applies MAME's word swap in memory,
and exports Wave Number group pointers plus 16-byte sample records.
An optional MU50 archive comparison checks byte identity of both directory
blocks. No ROM image is written to the repository.
"""
from __future__ import annotations
import argparse
import hashlib
import json
import math
import pathlib
import zipfile
import zlib

ROM_MEMBER = "xq056e0.ic09"
ROM_SIZE = 0x80000
ROM_CRC32 = 0xFF0ED0F9
ROM_SHA1 = "be80b5e7c701db708e435c2c825d562cf20a284e"
DESCRIPTOR_BASE = 0x3F748
WAVE_NUMBER_TABLE = 0x43E98
WAVE_GROUP_COUNT = 246
POINTER_COUNT = WAVE_GROUP_COUNT + 1
DESCRIPTOR_COUNT = 1141
DESCRIPTOR_BYTES = DESCRIPTOR_COUNT * 16
PITCH_CURVE_BASE = 0x2D99A
PITCH_CURVE_ENTRIES = 1201
PITCH_CURVE_BYTES = PITCH_CURVE_ENTRIES * 2
PITCH_CURVE_SHA256 = "827a7952c5ae7f22cdcd0c6e2c8ee6be13ad1ca68014796f257d8d1a4a60cac8"
MU50_MEMBER = "xr174c0.ic7"
MU50_ROM_SIZE = 0x80000
MU50_ROM_CRC32 = 0x902520A4
MU50_ROM_SHA1 = "9ca892920598f9fdf08544dac4c0e54e7d46ee3c"
MU50_DESCRIPTOR_BASE = 0x707E6
MU50_POINTER_TABLE = 0x74F36


class DirectoryError(ValueError):
    pass


def digest(data: bytes) -> dict:
    return {
        "size_bytes": len(data),
        "crc32": f"{zlib.crc32(data) & 0xFFFFFFFF:08X}",
        "sha1": hashlib.sha1(data).hexdigest(),
        "sha256": hashlib.sha256(data).hexdigest(),
    }


def word_swap_16(raw: bytes) -> bytes:
    if len(raw) % 2:
        raise DirectoryError("ROM size must be even for 16-bit word swap")
    out = bytearray(len(raw))
    out[0::2] = raw[1::2]
    out[1::2] = raw[0::2]
    return bytes(out)


def read_zip_member(path: pathlib.Path, member: str) -> bytes:
    with zipfile.ZipFile(path) as archive:
        matches = [
            name for name in archive.namelist()
            if name.rsplit("/", 1)[-1].lower() == member.lower()
        ]
        if len(matches) != 1:
            raise DirectoryError(
                f"ZIP must contain exactly one {member}; found {len(matches)}"
            )
        return archive.read(matches[0])


def load_rom(path: pathlib.Path, member: str, size: int,
             expected_crc: int, expected_sha1: str) -> tuple[bytes, dict]:
    raw = read_zip_member(path, member) if zipfile.is_zipfile(path) else path.read_bytes()
    actual = digest(raw)
    if (len(raw) != size or int(actual["crc32"], 16) != expected_crc
            or actual["sha1"].lower() != expected_sha1):
        raise DirectoryError(
            f"Input does not match {member} fingerprint "
            f"(size={size:#x}, CRC32={expected_crc:08X}, SHA-1={expected_sha1})"
        )
    normalized = word_swap_16(raw)
    return normalized, {
        "member": member,
        "raw": actual,
        "normalization": "16-bit word swap (MAME ROM_LOAD16_WORD_SWAP)",
        "normalized_sha256": hashlib.sha256(normalized).hexdigest(),
    }


def load_qs300_rom(path: pathlib.Path) -> tuple[bytes, dict]:
    return load_rom(path, ROM_MEMBER, ROM_SIZE, ROM_CRC32, ROM_SHA1)


def load_mu50_rom(path: pathlib.Path) -> tuple[bytes, dict]:
    return load_rom(path, MU50_MEMBER, MU50_ROM_SIZE, MU50_ROM_CRC32, MU50_ROM_SHA1)


def u16be(data: bytes, offset: int) -> int:
    return (data[offset] << 8) | data[offset + 1]


def extract_pitch_curve(image: bytes) -> dict:
    """Verify the QS300 SubCPU's cents-to-mantissa lookup against its exact formula."""
    end = PITCH_CURVE_BASE + PITCH_CURVE_BYTES
    if len(image) != ROM_SIZE or end > len(image):
        raise DirectoryError("QS300 pitch curve table exceeds the normalized SubCPU ROM")

    raw = image[PITCH_CURVE_BASE:end]
    actual_sha256 = hashlib.sha256(raw).hexdigest()
    if actual_sha256 != PITCH_CURVE_SHA256:
        raise DirectoryError(
            "QS300 pitch curve table SHA-256 mismatch: "
            f"expected {PITCH_CURVE_SHA256}, got {actual_sha256}"
        )

    values = [
        u16be(raw, index * 2)
        for index in range(PITCH_CURVE_ENTRIES)
    ]
    mismatches = []
    for index, value in enumerate(values):
        expected = int(round(2048.0 * math.pow(2.0, -index / 1200.0)))
        if value != expected:
            mismatches.append({
                "index_cents": index,
                "rom_word": f"0x{value:04X}",
                "formula_word": f"0x{expected:04X}",
            })
            if len(mismatches) >= 8:
                break
    if mismatches:
        raise DirectoryError(
            "QS300 pitch curve table does not match the decoded 1200-cent formula: "
            + json.dumps(mismatches)
        )

    return {
        "status": "verified QS300 cents-to-mantissa pitch curve",
        "source": "QS300 SubCPU xq056e0.ic09 normalized ROM",
        "normalized_rom_address": f"0x{PITCH_CURVE_BASE:05X}",
        "entry_count": PITCH_CURVE_ENTRIES,
        "entry_width_bytes": 2,
        "byte_length": PITCH_CURVE_BYTES,
        "byte_order": "big-endian 16-bit words",
        "first_word": f"0x{values[0]:04X}",
        "last_word": f"0x{values[-1]:04X}",
        "unique_word_count": len(set(values)),
        "minimum_word": f"0x{min(values):04X}",
        "maximum_word": f"0x{max(values):04X}",
        "sha256": actual_sha256,
        "formula": "round(2048 * 2 ** (-cents / 1200))",
        "verified_all_entries": True,
        "scope": (
            "The fractional-octave mantissa LUT is verified. Model-specific "
            "voice/part tuning accumulation, exponent normalization branches "
            "and positive-octave bounds in H8 routine 0x009B14 remain separate."
        ),
    }


def extract_directory(image: bytes) -> dict:
    if len(image) != ROM_SIZE:
        raise DirectoryError("Normalized QS300 SubCPU image has the wrong size")
    descriptor_end = DESCRIPTOR_BASE + DESCRIPTOR_BYTES
    pointer_end = WAVE_NUMBER_TABLE + POINTER_COUNT * 2
    if descriptor_end > len(image) or pointer_end > len(image):
        raise DirectoryError("AWM2 directory addresses exceed the ROM image")

    descriptor_table = image[DESCRIPTOR_BASE:descriptor_end]
    pointer_table = image[WAVE_NUMBER_TABLE:pointer_end]
    pointers = [
        u16be(image, WAVE_NUMBER_TABLE + index * 2)
        for index in range(POINTER_COUNT)
    ]
    if pointers[0] != 0:
        raise DirectoryError("Wave Number 0 pointer must start at descriptor offset 0")
    if pointers[-1] != DESCRIPTOR_BYTES:
        raise DirectoryError(
            f"Wave directory terminal pointer is {pointers[-1]:#x}, "
            f"expected {DESCRIPTOR_BYTES:#x}"
        )
    if any(value % 16 for value in pointers):
        raise DirectoryError("Wave Number pointers must be aligned to 16-byte records")
    if any(pointers[i] > pointers[i + 1] for i in range(len(pointers) - 1)):
        raise DirectoryError("Wave Number pointers are not monotonic")

    groups = []
    record_total = 0
    for wave_number in range(WAVE_GROUP_COUNT):
        start = pointers[wave_number] // 16
        end = pointers[wave_number + 1] // 16
        records = []
        for record_index in range(start, end):
            row = descriptor_table[record_index * 16:(record_index + 1) * 16]
            records.append({
                "descriptor_index": record_index,
                "raw_hex": row.hex(),
                "key_low": row[14],
                "key_high": row[15] & 0x7F,
                "terminal_range_flag": bool(row[15] & 0x80),
                "sample_control_byte": row[12],
            })
        record_total += len(records)
        groups.append({
            "wave_number": wave_number,
            "first_descriptor": start,
            "descriptor_count": end - start,
            "descriptors": records,
        })
    if record_total != DESCRIPTOR_COUNT:
        raise DirectoryError(
            f"Wave groups account for {record_total} descriptors, "
            f"expected {DESCRIPTOR_COUNT}"
        )

    return {
        "status": "QS300 SubCPU AWM2 directory extracted",
        "model": "Yamaha QS300",
        "evidence": "QS300 SubCPU Wave Number lookup routine and exact ROM table ranges",
        "rom_addresses": {
            "descriptor_base": f"0x{DESCRIPTOR_BASE:05X}",
            "wave_number_pointer_table": f"0x{WAVE_NUMBER_TABLE:05X}",
            "descriptor_count": DESCRIPTOR_COUNT,
            "descriptor_size_bytes": 16,
            "wave_group_count": WAVE_GROUP_COUNT,
            "pointer_count_including_terminal": POINTER_COUNT,
        },
        "table_fingerprints": {
            "descriptor_table": digest(descriptor_table),
            "wave_number_pointer_table": digest(pointer_table),
        },
        "pitch_curve": extract_pitch_curve(image),
        "wave_groups": groups,
    }


def compare_mu50(qs_image: bytes, mu_image: bytes) -> dict:
    qs_desc = qs_image[DESCRIPTOR_BASE:DESCRIPTOR_BASE + DESCRIPTOR_BYTES]
    qs_ptr = qs_image[WAVE_NUMBER_TABLE:WAVE_NUMBER_TABLE + POINTER_COUNT * 2]
    mu_desc = mu_image[MU50_DESCRIPTOR_BASE:MU50_DESCRIPTOR_BASE + DESCRIPTOR_BYTES]
    mu_ptr = mu_image[MU50_POINTER_TABLE:MU50_POINTER_TABLE + POINTER_COUNT * 2]
    return {
        "mu50_firmware_addresses": {
            "descriptor_base": f"0x{MU50_DESCRIPTOR_BASE:05X}",
            "wave_id_pointer_table": f"0x{MU50_POINTER_TABLE:05X}",
        },
        "descriptor_table_byte_identical": qs_desc == mu_desc,
        "wave_number_pointer_table_byte_identical": qs_ptr == mu_ptr,
        "both_tables_byte_identical": qs_desc == mu_desc and qs_ptr == mu_ptr,
        "qs300_descriptor_table_sha256": hashlib.sha256(qs_desc).hexdigest(),
        "mu50_descriptor_table_sha256": hashlib.sha256(mu_desc).hexdigest(),
        "qs300_pointer_table_sha256": hashlib.sha256(qs_ptr).hexdigest(),
        "mu50_pointer_table_sha256": hashlib.sha256(mu_ptr).hexdigest(),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("qs300_rom", type=pathlib.Path, help="qs300.zip or raw xq056e0.ic09")
    parser.add_argument("--mu50-rom", type=pathlib.Path,
                        help="optional mu50.zip or raw xr174c0.ic7 for byte comparison")
    parser.add_argument("--json-out", type=pathlib.Path)
    args = parser.parse_args()
    try:
        qs_image, qs_source = load_qs300_rom(args.qs300_rom)
        result = extract_directory(qs_image)
        result["source_rom"] = qs_source
        if args.mu50_rom:
            mu_image, mu_source = load_mu50_rom(args.mu50_rom)
            result["mu50_comparison"] = compare_mu50(qs_image, mu_image)
            result["mu50_source_rom"] = mu_source
    except (OSError, zipfile.BadZipFile, DirectoryError) as exc:
        parser.error(str(exc))
    rendered = json.dumps(result, indent=2) + "\n"
    if args.json_out:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(rendered, encoding="utf-8")
    print(rendered, end="")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
