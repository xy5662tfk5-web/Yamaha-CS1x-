#!/usr/bin/env python3
"""Audit selected lookup tables in the verified MU50 v1.05 H8 program ROM.

The script validates the exact input fingerprint, applies the adjacent-byte
swap used for H8 address reads, and reports only table metadata by default.
Optional CSV files are local analysis outputs; do not commit/redistribute them
with the firmware image.
"""
from __future__ import annotations

import argparse
import csv
import hashlib
import json
import pathlib
import struct
import zlib
from dataclasses import asdict, dataclass
from typing import Sequence

ROM_SIZE = 512 * 1024
ROM_CRC32 = 0x902520A4
ROM_SHA1 = "9ca892920598f9fdf08544dac4c0e54e7d46ee3c"


@dataclass(frozen=True)
class TableSpec:
    name: str
    offset: int
    count: int
    width: int
    encoding: str
    use: str
    boundary_basis: str


TABLES = (
    TableSpec(
        "pitch_q11", 0x00100, 1201, 2, "u16be",
        "0x04CE1C indexed word lookup: 0x00100 + 2 * remainder-index",
        "The 0x04B0 divisor yields a remainder/index from 0 through 1200."
    ),
    TableSpec(
        "global_level_curve_0c67", 0x00C67, 129, 1, "u8",
        "0x04B264 global-level path: R0 is bounded to 0..0x80; index zero bypasses the table",
        "Exact 129-entry extent follows from the final clamp to 0x80 and the direct byte lookup."
    ),
    TableSpec(
        "control_curve_0ce8", 0x00CE8, 128, 1, "u8",
        "0x04C896 and part/control setup helpers use parameter bytes as table indexes",
        "128-byte interval to the next fixed lookup base 0x0D68; some caller-domain maxima are not independently proven."
    ),
    TableSpec(
        "effect_curve_0d68", 0x00D68, 256, 1, "u8",
        "0x04C896 looks up multiple per-voice effect parameters using byte indexes",
        "256-byte interval to the next fixed lookup base 0x0E68; the direct indexes are 8-bit."
    ),
    TableSpec(
        "effect_curve_active_0e68", 0x00E68, 32, 1, "u8",
        "0x04C896 coarse effect path: (voice byte +19) >> 3, and a thresholded (voice byte +18) value",
        "Exact active range 0..31: the first index is an unsigned byte shifted right three, the second path only reaches 0 or 8."
    ),
    TableSpec(
        "lfo_curve_22674", 0x22674, 128, 1, "u8",
        "0x04C3D2 byte lookup selected in one LFO-control branch",
        "128-byte interval to next fixed lookup base 0x226F4; full caller index range not independently proven."
    ),
    TableSpec(
        "lfo_curve_226f4", 0x226F4, 128, 1, "u8",
        "0x04C3D2 byte lookup selected in an alternate LFO-control branch",
        "128-byte interval to next fixed lookup base 0x22774; full caller index range not independently proven."
    ),
    TableSpec(
        "lfo_curve_22774", 0x22774, 128, 1, "u8",
        "0x04C3D2 byte lookup indexed by a voice/part control byte at offset +82",
        "128-byte interval to next fixed lookup base 0x227F4; full caller index range not independently proven."
    ),
    TableSpec(
        "lfo_curve_227f4_to_2289a", 0x227F4, 0xA6, 1, "u8",
        "0x04C3D2 byte lookup indexed by a combined part parameter and voice byte +109",
        "Extracted region ends at next fixed lookup base 0x2289A; exact maximum dynamic index remains open."
    ),
    TableSpec(
        "lfo_curve_2289a", 0x2289A, 0x40, 1, "u8",
        "0x04C3D2 byte lookup after explicit index mask 0x3F",
        "Exact 64-entry extent follows from the host-side 0x3F index mask."
    ),
)


class AuditError(ValueError):
    pass


def crc32(data: bytes) -> int:
    return zlib.crc32(data) & 0xFFFFFFFF


def swap_words(raw: bytes) -> bytes:
    if len(raw) % 2:
        raise AuditError("firmware must contain complete 16-bit words")
    out = bytearray(raw)
    for i in range(0, len(out), 2):
        out[i], out[i + 1] = out[i + 1], out[i]
    return bytes(out)


def validate_firmware(raw: bytes) -> None:
    if len(raw) != ROM_SIZE:
        raise AuditError(f"expected {ROM_SIZE} bytes, got {len(raw)}")
    actual_crc = crc32(raw)
    if actual_crc != ROM_CRC32:
        raise AuditError(
            f"CRC32 mismatch: expected {ROM_CRC32:08X}, got {actual_crc:08X}"
        )
    actual_sha1 = hashlib.sha1(raw).hexdigest()
    if actual_sha1 != ROM_SHA1:
        raise AuditError(
            f"SHA-1 mismatch: expected {ROM_SHA1}, got {actual_sha1}"
        )


def decode_values(image: bytes, spec: TableSpec) -> list[int]:
    byte_count = spec.count * spec.width
    end = spec.offset + byte_count
    if spec.offset < 0 or end > len(image):
        raise AuditError(
            f"{spec.name} range 0x{spec.offset:X}..0x{end:X} exceeds ROM"
        )
    chunk = image[spec.offset:end]
    if spec.encoding == "u8":
        return list(chunk)
    if spec.encoding == "u16be":
        return list(struct.unpack(f">{spec.count}H", chunk))
    raise AuditError(f"unsupported table encoding {spec.encoding!r}")


def table_summary(image: bytes, spec: TableSpec) -> dict:
    values = decode_values(image, spec)
    byte_count = spec.count * spec.width
    chunk = image[spec.offset:spec.offset + byte_count]
    if all(x == values[0] for x in values):
        monotonic = "constant"
    elif all(a <= b for a, b in zip(values, values[1:])):
        monotonic = "ascending"
    elif all(a >= b for a, b in zip(values, values[1:])):
        monotonic = "descending"
    else:
        monotonic = "none"
    return {
        **asdict(spec),
        "end_exclusive": spec.offset + byte_count,
        "byte_length": byte_count,
        "sha256": hashlib.sha256(chunk).hexdigest(),
        "minimum": min(values),
        "maximum": max(values),
        "unique_values": len(set(values)),
        "monotonic": monotonic,
        "first_16": values[:16],
        "last_16": values[-16:],
    }



def swp00_pitch_step(value: int) -> int:
    """Mirror MAME SWP00 streaming_block::step pitch increment arithmetic."""
    if not 0 <= value <= 0xFFFF:
        raise AuditError("pitch word must fit uint16")
    exponent = (value >> 12) & 0x0F
    if exponent & 0x08:
        exponent -= 0x10
    return ((value & 0x0FFF) << (8 + exponent)) >> 4


def filter_key_scale_correction(field79: int, field73: int) -> int:
    """Mirror the non-negative correction returned by MU50 helper 0x04B898."""
    if not 0 <= field79 <= 0xFF or not 0 <= field73 <= 0xFF:
        raise AuditError("voice filter fields must be bytes")
    signed79 = field79 - 256 if field79 & 0x80 else field79
    delta = signed79 - 0x40
    scale = (0x80 - field73) if delta >= 0 else field73
    return (abs(delta) * 0x24 * scale) // 0x200


def pitch_word(input_units: int, type_flags: int,
               pitch_table: Sequence[int]) -> dict:
    """Mirror the integer normalization in MU50 H8 helper 0x04CE1C.

    Input is the helper's signed 16-bit pitch-domain value. The firmware uses
    0x04B0 (1200) units per octave. The caller's R1L type byte restricts the
    positive exponent to +3 when its top bits equal 0xC0; otherwise the cap is
    +7. The semantic unit of the source structures is not assumed to be MIDI
    cents until those source fields are fully traced.
    """
    if not -32768 <= input_units <= 32767:
        raise AuditError("pitch input must fit signed 16-bit range")
    if len(pitch_table) != 1201:
        raise AuditError("pitch table must contain exactly 1201 words")
    if not 0 <= type_flags <= 0xFF:
        raise AuditError("type_flags must be one byte")

    quotient, remainder = divmod(abs(input_units), 1200)
    if input_units >= 0:
        exponent = quotient + 1
        table_index = 1200 - remainder
    else:
        exponent = -quotient
        table_index = remainder

    mantissa = int(pitch_table[table_index])
    if not 0 <= mantissa <= 0x0FFF:
        raise AuditError(
            f"pitch table value {mantissa} does not fit the 12-bit mantissa field"
        )

    while exponent < -8:
        mantissa >>= 1
        exponent += 1

    exponent_limit = 3 if (type_flags & 0xC0) == 0xC0 else 7
    if exponent > exponent_limit:
        exponent = exponent_limit

    value = ((exponent & 0x0F) << 12) | (mantissa & 0x0FFF)
    return {
        "input_units": input_units,
        "units_per_octave": 1200,
        "type_flags": type_flags,
        "table_index": table_index,
        "octave_exponent": exponent,
        "mantissa_q11": mantissa,
        "pitch_word": f"0x{value:04X}",
        "swp00_pitch_increment": swp00_pitch_step(value),
    }


def audit(raw: bytes) -> dict:
    validate_firmware(raw)
    image = swap_words(raw)
    tables = [table_summary(image, spec) for spec in TABLES]
    pitch = decode_values(image, TABLES[0])
    examples = [
        pitch_word(value, flags, pitch)
        for value, flags in (
            (0, 0x00), (1200, 0x00), (-1200, 0x00),
            (100, 0x00), (-100, 0x00),
            (4800, 0xC0), (9600, 0x00), (-10800, 0x00),
        )
    ]
    return {
        "firmware": {
            "size_bytes": len(raw),
            "crc32": f"0x{crc32(raw):08X}",
            "sha1": hashlib.sha1(raw).hexdigest(),
            "normalized_sha256": hashlib.sha256(image).hexdigest(),
            "word_swap": "swap each adjacent byte pair before H8 address-based reads",
        },
        "tables": tables,
        "pitch_examples": examples,
        "scope": "MU50 v1.05 host firmware only; table audit, not a CS1x voice map",
    }


def write_csvs(image: bytes, directory: pathlib.Path) -> None:
    directory.mkdir(parents=True, exist_ok=True)
    for spec in TABLES:
        values = decode_values(image, spec)
        with (directory / f"{spec.name}.csv").open(
            "w", newline="", encoding="utf-8"
        ) as stream:
            writer = csv.writer(stream)
            writer.writerow(["index", "value"])
            writer.writerows(enumerate(values))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--firmware", type=pathlib.Path, required=True)
    parser.add_argument("--json-out", type=pathlib.Path)
    parser.add_argument(
        "--csv-dir", type=pathlib.Path,
        help="write local table CSVs; do not commit them with firmware-derived contents"
    )
    args = parser.parse_args()
    try:
        raw = args.firmware.read_bytes()
        report = audit(raw)
        if args.json_out:
            args.json_out.parent.mkdir(parents=True, exist_ok=True)
            args.json_out.write_text(
                json.dumps(report, indent=2) + "\n", encoding="utf-8"
            )
        if args.csv_dir:
            write_csvs(swap_words(raw), args.csv_dir)
        print(json.dumps(report, indent=2))
        return 0
    except (OSError, AuditError) as exc:
        parser.error(str(exc))
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
