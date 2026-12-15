#!/usr/bin/env python3
"""Audit a lawfully obtained Yamaha CS1x IC15 Main ROM dump.

The tool verifies the 1 MiB capacity listed in the CS1x service manual,
records untouched-image hashes and reports a non-destructive 16-bit
word-byte-swap diagnostic. It does not emulate or disassemble H8 firmware.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import pathlib
import zlib

MAIN_ROM_SIZE = 0x100000
def digest_bytes(data: bytes) -> dict[str, str | int]:
    return {
        "size_bytes": len(data),
        "crc32": f"{zlib.crc32(data) & 0xFFFFFFFF:08X}",
        "sha1": hashlib.sha1(data).hexdigest().upper(),
        "sha256": hashlib.sha256(data).hexdigest().upper(),
    }


def swap_adjacent_bytes_in_16bit_words(data: bytes) -> bytes:
    """Return a diagnostic copy; never write the transformed bytes to disk."""
    if len(data) % 2:
        raise ValueError("16-bit word-byte-swap requires an even-length image")
    result = bytearray(len(data))
    result[0::2] = data[1::2]
    result[1::2] = data[0::2]
    return bytes(result)


def decode_reset_vector(data: bytes) -> dict[str, object]:
    """Report both H8/3002 reset-vector bus-fetch patterns.

    The H8/3002 fetches the four-byte reset vector at addresses 0x0000..0x0003.
    Modes 1/3 fetch four byte-wide values on D15-D8 at addresses 0,1,2,3.
    Modes 2/4 fetch two 16-bit words on D15-D0 at addresses 0 and 2.
    The same four logical bytes are shown in both patterns, but the actual
    CS1x mode straps and ROM-to-data-lane wiring have not yet been verified.
    """
    if len(data) < 4:
        raise ValueError("image is too short to contain the H8 reset vector")
    raw = data[:4]
    value = int.from_bytes(raw, byteorder="big", signed=False)
    low_20 = value & 0xFFFFF
    low_24 = value & 0xFFFFFF
    word0 = int.from_bytes(raw[0:2], byteorder="big", signed=False)
    word1 = int.from_bytes(raw[2:4], byteorder="big", signed=False)
    return {
        "raw_bytes_hex": raw.hex().upper(),
        "big_endian_u32_candidate": f"0x{value:08X}",
        "low_20_bit_candidate": f"0x{low_20:05X}",
        "low_24_bit_candidate": f"0x{low_24:06X}",
        "low_24_bit_value_falls_inside_1mib_range": low_24 < MAIN_ROM_SIZE,
        "h8_reset_fetch_patterns": {
            "modes_1_and_3": {
                "md2_md1_md0": ["001", "011"],
                "address_space": "1 MiB or 16 MiB",
                "initial_bus_width_bits": 8,
                "initial_abwcr": "0xFF",
                "fetch_addresses": ["0x00000", "0x00001", "0x00002", "0x00003"],
                "active_data_lanes": "D15-D8",
                "logical_vector_bytes_if_dump_is_linear": [
                    f"0x{byte:02X}" for byte in raw
                ],
                "candidate_pc_if_dump_is_linear_big_endian": f"0x{value:08X}",
            },
            "modes_2_and_4": {
                "md2_md1_md0": ["010", "100"],
                "address_space": "1 MiB or 16 MiB",
                "initial_bus_width_bits": 16,
                "initial_abwcr": "0x00",
                "fetch_addresses": ["0x00000", "0x00002"],
                "active_data_lanes": "D15-D0",
                "word_fetches_if_dump_is_linear_big_endian": [
                    f"0x{word0:04X}", f"0x{word1:04X}"
                ],
                "candidate_pc_if_dump_is_linear_big_endian": f"0x{value:08X}",
            },
            "cs1x_mode_strap": "unknown; must determine MD2-MD0 on the actual board",
        },
        "caution": (
            "The byte sequence and big-endian value are diagnostic candidates. "
            "The H8/3002 has different reset bus cycles in modes 1/3 and 2/4; "
            "this report does not establish the CS1x MD2-MD0 strap, EPROM byte "
            "lane wiring, chip-select window or physical ROM offset."
        ),
    }


def audit_main_rom(
    path: pathlib.Path,
    reference_path: pathlib.Path | None = None,
) -> dict[str, object]:
    if not path.is_file():
        raise FileNotFoundError(f"CS1x IC15 dump not found: {path}")

    image = path.read_bytes()
    actual = digest_bytes(image)
    if len(image) != MAIN_ROM_SIZE:
        raise ValueError(
            f"CS1x IC15 Main ROM must be exactly 0x{MAIN_ROM_SIZE:X} bytes "
            f"(1 MiB); got {len(image)} bytes"
        )

    swapped = swap_adjacent_bytes_in_16bit_words(image)
    zero_count = image.count(0x00)
    ff_count = image.count(0xFF)
    report: dict[str, object] = {
        "file": str(path),
        "chip": {
            "reference": "IC15",
            "yamaha_part_number": "XR725C00",
            "service_manual_marking": "272AV***",
            "capacity_bits": 8 * 1024 * 1024,
            "capacity_bytes": MAIN_ROM_SIZE,
            "role": "H8/3002 Main OS ROM; not SWP00 waveform ROM",
        },
        "actual_untouched_image": actual,
        "byte_distribution": {
            "zero_bytes": zero_count,
            "zero_fraction": zero_count / len(image),
            "ff_bytes": ff_count,
            "ff_fraction": ff_count / len(image),
            "distinct_byte_values": len(set(image)),
        },
        "h8_reset_vector": decode_reset_vector(image),
        "diagnostic_16bit_word_byte_swap": {
            "digest": digest_bytes(swapped),
            "reset_vector": decode_reset_vector(swapped),
            "transform": "swap each adjacent byte pair in memory only",
            "caution": (
                "Diagnostic layout hypothesis only. It does not establish "
                "the EPROM BYTE mode, CPU bus wiring or correct byte order."
            ),
        },
        "reference_comparison": None,
        "identity_status": "size-valid-content-not-yet-catalogued",
    }

    if reference_path is not None:
        if not reference_path.is_file():
            raise FileNotFoundError(f"Reference image not found: {reference_path}")
        reference = reference_path.read_bytes()
        if len(reference) != MAIN_ROM_SIZE:
            raise ValueError(
                f"Reference Main ROM must be exactly 0x{MAIN_ROM_SIZE:X} bytes; "
                f"got {len(reference)} bytes"
            )
        raw_match = image == reference
        swapped_match = swapped == reference
        report["reference_comparison"] = {
            "file": str(reference_path),
            "digest": digest_bytes(reference),
            "raw_byte_identical": raw_match,
            "diagnostic_word_byte_swap_identical": swapped_match,
        }
        report["identity_status"] = (
            "exact-local-reference-byte-match"
            if raw_match
            else (
                "matches-local-reference-after-diagnostic-word-byte-swap"
                if swapped_match
                else "differs-from-local-reference"
            )
        )
    return report


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rom", required=True, type=pathlib.Path,
                        help="local 1 MiB CS1x IC15 Main ROM dump")
    parser.add_argument("--reference", type=pathlib.Path,
                        help="optional local 1 MiB reference image")
    parser.add_argument("--json", type=pathlib.Path,
                        help="optional path to write the JSON report")
    args = parser.parse_args()

    try:
        report = audit_main_rom(args.rom, args.reference)
    except (OSError, ValueError) as exc:
        parser.error(str(exc))

    rendered = json.dumps(report, indent=2)
    print(rendered)
    if args.json is not None:
        args.json.write_text(rendered + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
