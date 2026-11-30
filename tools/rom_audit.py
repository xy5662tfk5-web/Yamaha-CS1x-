#!/usr/bin/env python3
"""Report size and cryptographic digests for a user-supplied ROM dump.

This utility does not download ROMs, bypass protections, or claim authenticity.
Compare its output only with hashes from a trusted, independently verified source.
"""

from __future__ import annotations

import argparse
import hashlib
import pathlib
import zlib


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=pathlib.Path, help="path to a ROM dump")
    parser.add_argument(
        "--expect-size",
        type=lambda value: int(value, 0),
        help="optional expected size in bytes (decimal or 0x-prefixed hex)",
    )
    parser.add_argument("--expect-crc32", help="optional expected CRC32 hex value")
    args = parser.parse_args()

    if not args.image.is_file():
        parser.error(f"not a readable file: {args.image}")

    data = args.image.read_bytes()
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
    if args.expect_size is not None:
        size_ok = len(data) == args.expect_size
        print(f"Size check: {'PASS' if size_ok else 'FAIL'}")
        ok &= size_ok
    if args.expect_crc32:
        expected = args.expect_crc32.upper().removeprefix("0X")
        crc_ok = crc == expected
        print(f"CRC32 check: {'PASS' if crc_ok else 'FAIL'} (expected {expected})")
        ok &= crc_ok

    print("Identity is not established by a filename or size alone.")
    return 0 if ok else 2


if __name__ == "__main__":
    raise SystemExit(main())
