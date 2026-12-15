#!/usr/bin/env python3
"""Decode the S-YXG50 SXGWAVE4.TBL transform using an explicit index-width variant.

Two public RE snippets disagree on whether the rolling byte index wraps at 8 or
16 bits. The caller must select the variant; this tool never guesses.
This comparative utility does not decode CS1x IC20/IC21 ROMs.
"""
from __future__ import annotations

import argparse
import hashlib
import pathlib
import zlib


def decode_sxgwave4(data: bytes, index_bits: int) -> bytes:
    """Apply the transform with an explicitly selected 8- or 16-bit index."""
    if index_bits not in (8, 16):
        raise ValueError("index_bits must be 8 or 16")
    index_mask = (1 << index_bits) - 1
    out = bytearray(len(data))
    key = 0x5D
    for i, value in enumerate(data):
        middle = i & index_mask
        decoded16 = ((middle ^ key ^ value) << 4) & 0xFFFF
        out[i] = ((decoded16 | (decoded16 >> 8)) ^ 0x5C) & 0xFF
        key ^= 0xFF  # 0x5D <-> 0xA2; key phase continues across index wrap
    return bytes(out)


def fingerprint(data: bytes) -> dict[str, str | int]:
    return {
        "size_bytes": len(data),
        "crc32": f"{zlib.crc32(data) & 0xFFFFFFFF:08X}",
        "sha1": hashlib.sha1(data).hexdigest(),
        "sha256": hashlib.sha256(data).hexdigest(),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=pathlib.Path, help="original SXGWAVE4.TBL")
    parser.add_argument("output", type=pathlib.Path, help="separate decoded output path")
    parser.add_argument("--index-bits", type=int, choices=(8, 16), required=True,
                        help="select the published 8-bit Gist or 16-bit TAT index variant")
    args = parser.parse_args()
    if not args.input.is_file():
        parser.error(f"input file does not exist: {args.input}")
    if args.input.resolve() == args.output.resolve():
        parser.error("refusing to overwrite the source table")
    raw = args.input.read_bytes()
    decoded = decode_sxgwave4(raw, args.index_bits)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(decoded)
    print({
        "input": str(args.input),
        "input_fingerprint": fingerprint(raw),
        "output": str(args.output),
        "output_fingerprint": fingerprint(decoded),
        "transform": "TAT/Gist S-YXG50 per-byte XOR/key transform",
        "index_bits": args.index_bits,
        "independently_verified_against_original_DLL": False,
    })
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
