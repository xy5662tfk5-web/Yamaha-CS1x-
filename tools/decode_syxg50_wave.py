#!/usr/bin/env python3
"""Decode the S-YXG50 SXGWAVE4.TBL byte transform described by the TAT RE notes.

This is a comparative research utility. It does not decode CS1x IC20/IC21 ROMs.
The input is preserved; decoded bytes are written to a separate output file.
"""
from __future__ import annotations

import argparse
import hashlib
import pathlib
import zlib


def decode_sxgwave4(data: bytes) -> bytes:
    """Apply the published per-byte transform using explicit unsigned arithmetic."""
    out = bytearray(len(data))
    key = 0x5D
    for i, value in enumerate(data):
        middle = i & 0xFFFF
        decoded16 = ((middle ^ key ^ value) << 4) & 0xFFFF
        out[i] = ((decoded16 | (decoded16 >> 8)) ^ 0x5C) & 0xFF
        key ^= 0xFF  # 0x5D <-> 0xA2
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
    args = parser.parse_args()
    if not args.input.is_file():
        parser.error(f"input file does not exist: {args.input}")
    if args.input.resolve() == args.output.resolve():
        parser.error("refusing to overwrite the source table")
    raw = args.input.read_bytes()
    decoded = decode_sxgwave4(raw)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(decoded)
    print({
        "input": str(args.input),
        "input_fingerprint": fingerprint(raw),
        "output": str(args.output),
        "output_fingerprint": fingerprint(decoded),
        "transform": "TAT S-YXG50 per-byte XOR/index/key transform",
        "independently_verified_against_original_DLL": False,
    })
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
