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
        "attack_preloop_samples": u16be(record, 4),
        "reserved_06": record[6],
        "loop_length_samples": u16be(record, 7),
        "loop_point_address_24bit": loop_point,
        "sample_control_raw": control,
        "sample_format_code": format_code,
        "sample_format": FORMAT_NAMES[format_code],
        "format_fraction_or_dpcm_parameters": control & 0x3F,
        "unknown_13": record[13],
        "note_limit_low": record[14],
        "note_limit_high_raw": record[15],
        "note_limit_high_is_all_notes_sentinel": record[15] == 0xFF,
        "loop_point_within_4mib_wave_region": loop_point < 0x400000,
    }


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
