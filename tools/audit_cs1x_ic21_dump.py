#!/usr/bin/env python3
"""Audit a candidate raw Yamaha CS1x IC21 (Wave ROM2) readback.

The tool validates the physical 512-KiB size, fingerprints the bytes, reports
basic content statistics, and optionally checks whether the image is an exact
512-KiB substring of the known MU50/QS300 Wave ROM1 reference. It cannot prove
that a file is a genuine CS1x IC21 dump or establish its SWP00 bus window.
"""
from __future__ import annotations

import argparse
import collections
import hashlib
import json
import math
import pathlib
import zlib

IC21_BYTES = 0x080000
WAVE1_BYTES = 0x400000
PAGE_BYTES = 0x1000


class DumpAuditError(ValueError):
    pass


def _entropy(data: bytes) -> float:
    counts = collections.Counter(data)
    total = len(data)
    return -sum((n / total) * math.log2(n / total) for n in counts.values())


def audit_ic21(data: bytes, *, source_name: str = "unspecified",
               wave1: bytes | None = None) -> dict:
    if len(data) != IC21_BYTES:
        raise DumpAuditError(
            f"IC21 candidate must be exactly 0x{IC21_BYTES:X} (524288) bytes; "
            f"got 0x{len(data):X} ({len(data)})"
        )
    if data.count(data[0]) == len(data) and data[0] in (0x00, 0xFF):
        raise DumpAuditError(
            f"IC21 candidate is uniform fill 0x{data[0]:02X}; this is a placeholder, not a usable ROM dump"
        )

    duplicate_offset = None
    wave1_fingerprint = None
    if wave1 is not None:
        if len(wave1) != WAVE1_BYTES:
            raise DumpAuditError(
                f"Wave ROM1 comparison image must be exactly {WAVE1_BYTES} bytes"
            )
        duplicate_offset = wave1.find(data)
        wave1_fingerprint = {
            "size_bytes": len(wave1),
            "crc32": f"{zlib.crc32(wave1) & 0xFFFFFFFF:08X}",
            "sha1": hashlib.sha1(wave1).hexdigest(),
        }

    page_crc = []
    for offset in range(0, len(data), PAGE_BYTES):
        page = data[offset:offset + PAGE_BYTES]
        page_crc.append({
            "offset": f"0x{offset:05X}",
            "crc32": f"{zlib.crc32(page) & 0xFFFFFFFF:08X}",
        })

    counts = collections.Counter(data)
    return {
        "schema": "cs1x_ic21_dump_audit_v1",
        "status": "candidate_readback_unverified",
        "chip": {
            "reference_designator": "IC21",
            "yamaha_part_number": "XS291A00",
            "device_marking": "MSM534021B",
            "capacity_bits": 4 * 1024 * 1024,
            "expected_bytes": IC21_BYTES,
            "organization_assumption": "512K x 8; verify against exact package datasheet/pinout",
        },
        "source": {
            "filename": source_name,
            "provenance_is_self_asserted": True,
            "genuine_cs1x_ic21_dump_proven": False,
        },
        "fingerprint": {
            "size_bytes": len(data),
            "crc32": f"{zlib.crc32(data) & 0xFFFFFFFF:08X}",
            "sha1": hashlib.sha1(data).hexdigest(),
            "sha256": hashlib.sha256(data).hexdigest(),
        },
        "content_statistics": {
            "unique_byte_values": len(counts),
            "zero_bytes": counts.get(0x00, 0),
            "ff_bytes": counts.get(0xFF, 0),
            "entropy_bits_per_byte": round(_entropy(data), 6),
            "page_bytes": PAGE_BYTES,
            "page_count": len(page_crc),
        },
        "wave1_comparison": {
            "performed": wave1 is not None,
            "wave1_fingerprint": wave1_fingerprint,
            "exact_duplicate_of_wave1_subrange": duplicate_offset is not None,
            "duplicate_offset": (f"0x{duplicate_offset:06X}"
                                 if duplicate_offset is not None else None),
        },
        "candidate_bus_mapping": {
            "wave1_candidate": {"base": "0x000000", "length": "0x400000"},
            "wave2_contiguous_candidate": {"base": "0x400000", "length": "0x080000"},
            "evidence": "hypothesis_only_until IC21 CE/OE/address decode is traced",
        },
        "page_crc32": page_crc,
        "limitations": [
            "A valid-size file is not proof of a genuine IC21 readback.",
            "An exact Wave1 substring match is flagged, not silently accepted as the IC21 image.",
            "No physical chip-select, address mirroring, or SWP00 bus base is established by this report.",
            "Repeat the hardware read twice and compare full SHA-256 before promoting provenance.",
        ],
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ic21_image", type=pathlib.Path)
    parser.add_argument("--wave1", type=pathlib.Path,
                        help="optional 4-MiB Wave ROM1 comparison image")
    parser.add_argument("--json-out", type=pathlib.Path)
    args = parser.parse_args()
    try:
        data = args.ic21_image.read_bytes()
        wave1 = args.wave1.read_bytes() if args.wave1 else None
        report = audit_ic21(data, source_name=args.ic21_image.name, wave1=wave1)
    except (OSError, DumpAuditError) as exc:
        parser.error(str(exc))
    rendered = json.dumps(report, indent=2) + "\n"
    if args.json_out:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(rendered, encoding="utf-8")
    print(rendered, end="")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
