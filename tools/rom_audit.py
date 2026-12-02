#!/usr/bin/env python3
"""Audit user-supplied ROM dumps without claiming that a file is authentic.

The CS1x physical Wave ROM profiles validate documented chip capacities and
print Yamaha identifiers/markings. They do not infer the SWP00 chip-select
map, sample directory, byte wiring, or authenticity from filename/size alone.
"""
from __future__ import annotations

import argparse
import hashlib
import pathlib
import zlib

CS1X_WAVE_ROM_PROFILES = {
    "wave1": {
        "logical_name": "Wave ROM 1",
        "yamaha_part_number": "XR709A00",
        "physical_marking": "MX23C3210MC-12",
        "capacity_bits": 32 * 1024 * 1024,
        "capacity_bytes": 0x400000,
    },
    "wave2": {
        "logical_name": "Wave ROM 2",
        "yamaha_part_number": "XS291A00",
        "physical_marking": "MSM534021B",
        "capacity_bits": 4 * 1024 * 1024,
        "capacity_bytes": 0x080000,
    },
}

# MAME MU10 image xr709a0.ic11, used only as a cross-model reference
# candidate for the same Yamaha XR709A00 / MX23C3210MC-12 physical part.
# A match is not proof that the file is an original CS1x board dump.
MU10_XR709A00_REFERENCE_CRC32 = "4261C0BC"
MU10_XR709A00_REFERENCE_SHA1 = "5286B933976F9E3A9CA82523B8D591B616CF9479"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=pathlib.Path, help="path to a user-supplied ROM dump")
    parser.add_argument(
        "--expect-size",
        type=lambda value: int(value, 0),
        help="optional expected size in bytes (decimal or 0x-prefixed hex)",
    )
    parser.add_argument("--expect-crc32", help="optional expected CRC32 hex value")
    parser.add_argument(
        "--cs1x-chip",
        choices=tuple(CS1X_WAVE_ROM_PROFILES),
        help="apply a documented CS1x physical Wave ROM size/part profile",
    )
    parser.add_argument(
        "--compare-mu10-wave1-candidate",
        action="store_true",
        help="compare CRC32 and SHA-1 with the MU10 XR709A00 Wave ROM 1 candidate (not an authenticity test)",
    )
    args = parser.parse_args()

    if args.compare_mu10_wave1_candidate and args.cs1x_chip != "wave1":
        parser.error("--compare-mu10-wave1-candidate requires --cs1x-chip wave1")

    if not args.image.is_file():
        parser.error(f"not a readable file: {args.image}")

    try:
        data = args.image.read_bytes()
    except OSError as exc:
        parser.error(f"unable to read {args.image}: {exc}")
    if not data:
        parser.error("image is empty")

    crc = f"{zlib.crc32(data) & 0xFFFFFFFF:08X}"
    sha1 = hashlib.sha1(data).hexdigest().upper()
    sha256 = hashlib.sha256(data).hexdigest().upper()
    print(f"File:   {args.image}")
    print(f"Size:   {len(data)} bytes (0x{len(data):X})")
    print(f"CRC32:  {crc}")
    print(f"SHA1:   {sha1}")
    print(f"SHA256: {sha256}")

    ok = True
    expected_size = args.expect_size
    if args.cs1x_chip is not None:
        profile = CS1X_WAVE_ROM_PROFILES[args.cs1x_chip]
        profile_size = profile["capacity_bytes"]
        if expected_size is not None and expected_size != profile_size:
            parser.error(
                f"--expect-size conflicts with CS1x {profile['logical_name']} "
                f"profile ({profile_size} bytes)"
            )
        expected_size = profile_size
        print(f"CS1x slot: {profile['logical_name']}")
        print(f"Yamaha part number: {profile['yamaha_part_number']}")
        print(f"Physical marking: {profile['physical_marking']}")
        print(f"Documented capacity: {profile['capacity_bits']} bits")

    if expected_size is not None:
        size_ok = len(data) == expected_size
        label = "CS1x physical ROM size check" if args.cs1x_chip else "Size check"
        print(f"{label}: {'PASS' if size_ok else 'FAIL'} (expected {expected_size} bytes)")
        ok &= size_ok

    if args.expect_crc32:
        expected = args.expect_crc32.upper().removeprefix("0X")
        crc_ok = crc == expected
        print(f"CRC32 check: {'PASS' if crc_ok else 'FAIL'} (expected {expected})")
        ok &= crc_ok

    if args.compare_mu10_wave1_candidate:
        crc_match = crc == MU10_XR709A00_REFERENCE_CRC32
        sha1_match = sha1 == MU10_XR709A00_REFERENCE_SHA1
        print(
            "MAME MU10 XR709A00 candidate CRC32: "
            f"{'MATCH' if crc_match else 'DIFFERENT'} "
            f"(reference {MU10_XR709A00_REFERENCE_CRC32})"
        )
        print(
            "MAME MU10 XR709A00 candidate SHA1: "
            f"{'MATCH' if sha1_match else 'DIFFERENT'} "
            f"(reference {MU10_XR709A00_REFERENCE_SHA1})"
        )
        print(
            "Matching both fingerprints links this file to the MU10 XR709A00 "
            "reference candidate; it does not prove provenance from a physical CS1x."
        )

    if args.cs1x_chip is not None:
        print(
            "Chip profile validates physical size/identifier only. It does not "
            "establish chip-select wiring, SWP00 address mapping, sample content, "
            "or ROM authenticity."
        )
    else:
        print("Identity is not established by a filename or size alone.")
    return 0 if ok else 2


if __name__ == "__main__":
    raise SystemExit(main())
