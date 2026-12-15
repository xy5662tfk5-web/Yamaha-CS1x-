#!/usr/bin/env python3
"""Compare a CS1x Wave ROM 1 dump with the known Yamaha MU10/MU50 reference.

The CS1x service manual assigns Wave ROM 1 Yamaha part XR709A00
(MX23C3210MC-12, 32 Mbit). MAME's MU10 driver contains a 4 MiB ROM image
named xr709a0.ic11 with matching Yamaha part identity and published hashes.

This tool never downloads or redistributes ROM data. Supply a lawfully obtained
local dump. A matching hash is strong identity evidence; a local reference file
can additionally be compared byte-for-byte. Wave ROM 2 is audited separately.
"""
from __future__ import annotations

import argparse
from collections import Counter
import math
import io
import hashlib
import json
import pathlib
import zlib
from typing import BinaryIO

WAVE1_SIZE = 0x400000
WAVE2_SIZE = 0x080000
CHUNK_SIZE = 1024 * 1024
MAX_REPORTED_RANGES = 32

MU10_REFERENCE = {
    "machine": "Yamaha MU10 (MAME ROM region swp00)",
    "filename": "xr709a0.ic11",
    "size_bytes": 0x400000,
    "crc32": "4261C0BC",
    "sha1": "5286B933976F9E3A9CA82523B8D591B616CF9479",
}


def digest_file(path: pathlib.Path) -> dict[str, str | int]:
    crc = 0
    sha1 = hashlib.sha1()
    sha256 = hashlib.sha256()
    size = 0
    with path.open("rb") as stream:
        while chunk := stream.read(CHUNK_SIZE):
            size += len(chunk)
            crc = zlib.crc32(chunk, crc)
            sha1.update(chunk)
            sha256.update(chunk)
    return {
        "size_bytes": size,
        "crc32": f"{crc & 0xFFFFFFFF:08X}",
        "sha1": sha1.hexdigest().upper(),
        "sha256": sha256.hexdigest().upper(),
    }


def compare_streams(
    left: BinaryIO,
    right: BinaryIO,
    *,
    chunk_size: int = 64 * 1024,
    max_ranges: int = MAX_REPORTED_RANGES,
) -> dict[str, object]:
    """Compare streams and summarize contiguous differing byte ranges.

    When one stream ends first, the remaining tail of the longer stream is
    counted and reported in full, even when it spans multiple read chunks.
    """
    if chunk_size <= 0:
        raise ValueError("chunk_size must be positive")
    if max_ranges < 0:
        raise ValueError("max_ranges cannot be negative")

    offset = 0
    difference_count = 0
    ranges: list[dict[str, int]] = []
    current_start: int | None = None
    current_end = 0
    ranges_truncated = False
    length_mismatch = False

    def close_range() -> None:
        nonlocal current_start, ranges_truncated
        if current_start is None:
            return
        if len(ranges) < max_ranges:
            ranges.append({"start": current_start, "end_exclusive": current_end})
        else:
            ranges_truncated = True
        current_start = None

    while True:
        a = left.read(chunk_size)
        b = right.read(chunk_size)
        if not a and not b:
            break

        common = min(len(a), len(b))
        for index in range(common):
            position = offset + index
            if a[index] != b[index]:
                difference_count += 1
                if current_start is None:
                    current_start = position
                current_end = position + 1
            else:
                close_range()

        offset += common
        if len(a) != len(b):
            length_mismatch = True
            longer = left if len(a) > len(b) else right
            longer_tail = a[common:] if len(a) > len(b) else b[common:]
            tail_offset = offset

            # The unmatched portion of the current chunk is one contiguous
            # difference region with any differing bytes ending at offset.
            if longer_tail:
                if current_start is None:
                    current_start = tail_offset
                current_end = tail_offset + len(longer_tail)
                difference_count += len(longer_tail)
                tail_offset = current_end

            # Drain the rest of the longer regular-file stream. This prevents
            # large length mismatches from being under-counted at the first
            # unequal read size.
            while True:
                extra = longer.read(chunk_size)
                if not extra:
                    break
                if current_start is None:
                    current_start = tail_offset
                current_end = tail_offset + len(extra)
                difference_count += len(extra)
                tail_offset = current_end
            break

    close_range()
    return {
        "byte_identical": difference_count == 0 and not length_mismatch,
        "difference_count": difference_count,
        "length_mismatch": length_mismatch,
        "reported_ranges": ranges,
        "ranges_truncated": ranges_truncated,
    }

def swap_adjacent_bytes_in_16bit_words(data: bytes) -> bytes:
    """Return a diagnostic copy with byte order reversed inside each 16-bit word.

    This is a dump-layout hypothesis only. It does not change files on disk and
    must not be interpreted as evidence of the ROM BYTE strap or board wiring.
    """
    if len(data) % 2:
        raise ValueError("16-bit word-byte-swap requires an even-length image")
    swapped = bytearray(len(data))
    swapped[0::2] = data[1::2]
    swapped[1::2] = data[0::2]
    return bytes(swapped)


def digest_bytes(data: bytes) -> dict[str, str | int]:
    return {
        "size_bytes": len(data),
        "crc32": f"{zlib.crc32(data) & 0xFFFFFFFF:08X}",
        "sha1": hashlib.sha1(data).hexdigest().upper(),
        "sha256": hashlib.sha256(data).hexdigest().upper(),
    }


def audit_wave1(path: pathlib.Path, reference_path: pathlib.Path | None = None) -> dict[str, object]:
    if not path.is_file():
        raise FileNotFoundError(f"Wave ROM 1 dump not found: {path}")

    actual = digest_file(path)
    if actual["size_bytes"] != WAVE1_SIZE:
        raise ValueError(
            f"Wave ROM 1 must be exactly 0x{WAVE1_SIZE:X} bytes; "
            f"got {actual['size_bytes']} bytes"
        )

    known_hash_match = (
        actual["crc32"] == MU10_REFERENCE["crc32"]
        and actual["sha1"] == MU10_REFERENCE["sha1"]
    )
    # Diagnostic only: some dump paths expose a 16-bit ROM word as a byte
    # pair in the opposite order. Keep the untouched input as the authority;
    # this candidate transform never modifies the source file.
    raw_image = path.read_bytes()
    swapped_digest = digest_bytes(swap_adjacent_bytes_in_16bit_words(raw_image))
    swapped_known_hash_match = (
        swapped_digest["crc32"] == MU10_REFERENCE["crc32"]
        and swapped_digest["sha1"] == MU10_REFERENCE["sha1"]
    )
    result: dict[str, object] = {
        "file": str(path),
        "chip": {
            "yamaha_part_number": "XR709A00",
            "marking": "MX23C3210MC-12",
            "capacity_bytes": WAVE1_SIZE,
        },
        "actual": actual,
        "known_reference": MU10_REFERENCE,
        "matches_known_mu10_reference_hashes": known_hash_match,
        "diagnostic_16bit_word_byte_swap": {
            "digest": swapped_digest,
            "matches_known_mu10_reference_hashes": swapped_known_hash_match,
            "transform": "swap adjacent bytes inside every 16-bit word",
            "interpretation": (
                "candidate-matches-after-16-bit-word-byte-swap"
                if swapped_known_hash_match and not known_hash_match
                else "no-diagnostic-word-byte-swap-match"
            ),
            "provided_reference_byte_identical": None,
            "caution": (
                "A transformed hash match only identifies a possible dump byte-order "
                "difference. It does not prove the CS1x IC20 BYTE strap, D15/A-1 "
                "connection, CE/OE wiring or SWP00 address map."
            ),
        },
        "identity_status": (
            "exact-known-reference-hash-match"
            if known_hash_match
            else (
                "known-reference-match-after-diagnostic-16bit-word-byte-swap"
                if swapped_known_hash_match
                else "not-an-exact-known-reference-hash-match"
            )
        ),
    }

    if reference_path is not None:
        if not reference_path.is_file():
            raise FileNotFoundError(f"Reference image not found: {reference_path}")
        reference_digest = digest_file(reference_path)
        if reference_digest["size_bytes"] != WAVE1_SIZE:
            raise ValueError(
                f"MU10 reference must be exactly 0x{WAVE1_SIZE:X} bytes; "
                f"got {reference_digest['size_bytes']} bytes"
            )
        reference_image = reference_path.read_bytes()
        comparison = compare_streams(
            io.BytesIO(raw_image),
            io.BytesIO(reference_image),
        )
        swapped_comparison = compare_streams(
            io.BytesIO(swap_adjacent_bytes_in_16bit_words(raw_image)),
            io.BytesIO(reference_image),
        )
        result["provided_reference"] = {
            "file": str(reference_path),
            "digest": reference_digest,
            "matches_known_mu10_reference_hashes": (
                reference_digest["crc32"] == MU10_REFERENCE["crc32"]
                and reference_digest["sha1"] == MU10_REFERENCE["sha1"]
            ),
        }
        result["byte_comparison"] = comparison
        result["diagnostic_16bit_word_byte_swap_comparison"] = swapped_comparison
        result["diagnostic_16bit_word_byte_swap"]["provided_reference_byte_identical"] = (
            swapped_comparison["byte_identical"]
        )
    return result


def find_exact_subimage_offsets(needle: bytes, haystack: bytes) -> list[int]:
    """Return every byte offset where needle occurs exactly inside haystack."""
    if not needle:
        raise ValueError("Subimage search needle must not be empty")
    offsets: list[int] = []
    cursor = 0
    while True:
        offset = haystack.find(needle, cursor)
        if offset < 0:
            break
        offsets.append(offset)
        cursor = offset + 1
    return offsets


def audit_reference_file(path: pathlib.Path) -> dict[str, object]:
    if not path.is_file():
        raise FileNotFoundError(f"MAME MU10 reference image not found: {path}")
    digest = digest_file(path)
    if digest["size_bytes"] != WAVE1_SIZE:
        raise ValueError(
            f"MAME MU10 reference must be exactly 0x{WAVE1_SIZE:X} bytes; "
            f"got {digest['size_bytes']} bytes"
        )
    matches = (
        digest["crc32"] == MU10_REFERENCE["crc32"]
        and digest["sha1"] == MU10_REFERENCE["sha1"]
    )
    return {
        "file": str(path),
        "digest": digest,
        "matches_known_mu10_reference_hashes": matches,
    }


def byte_distribution_profile(data: bytes) -> dict[str, object]:
    """Return a compact byte histogram summary without modifying the image."""
    if not data:
        raise ValueError("Wave ROM image must not be empty")
    counts = Counter(data)
    total = len(data)
    entropy = -sum(
        (count / total) * math.log2(count / total)
        for count in counts.values()
    )
    most_common = [
        {"byte": f"0x{value:02X}", "count": count, "fraction": count / total}
        for value, count in counts.most_common(8)
    ]
    uniform_value = next(iter(counts)) if len(counts) == 1 else None
    return {
        "distinct_byte_values": len(counts),
        "shannon_entropy_bits_per_byte": round(entropy, 6),
        "zero_byte_count": counts.get(0x00, 0),
        "ff_byte_count": counts.get(0xFF, 0),
        "most_common_values": most_common,
        "uniform_fill_byte": None if uniform_value is None else f"0x{uniform_value:02X}",
        "uniform_fill_placeholder_suspected": len(counts) == 1,
        "caution": (
            "A uniform fill pattern is a strong placeholder/corrupt-dump warning, "
            "not a proof of origin. Preserve the raw image and inspect the chip/read method."
            if len(counts) == 1
            else "Distribution statistics are diagnostic only; a non-uniform image is not thereby verified as an authentic ROM dump."
        ),
    }


def audit_wave2(path: pathlib.Path, reference_path: pathlib.Path | None = None) -> dict[str, object]:
    if not path.is_file():
        raise FileNotFoundError(f"Wave ROM 2 dump not found: {path}")
    actual = digest_file(path)
    if actual["size_bytes"] != WAVE2_SIZE:
        raise ValueError(
            f"Wave ROM 2 must be exactly 0x{WAVE2_SIZE:X} bytes; "
            f"got {actual['size_bytes']} bytes"
        )
    image = path.read_bytes()
    profile = byte_distribution_profile(image)
    uniform_fill = profile["uniform_fill_placeholder_suspected"]
    result: dict[str, object] = {
        "file": str(path),
        "chip": {
            "yamaha_part_number": "XS291A00",
            "marking": "MSM534021B",
            "capacity_bytes": WAVE2_SIZE,
            "organization_words": 524288,
            "organization_data_bits": 8,
            "nominal_data_bus_width_bits": 8,
            "nominal_address_inputs": 19,
            "read_supply_volts": 5.0,
            "ttl_compatible": True,
            "source_note": "OKI MSM534021B datasheet search record; package pinout not inferred here",
        },
        "actual": actual,
        "content_profile": profile,
        "known_content_hash": None,
        "identity_status": (
            "uniform-fill-pattern-placeholder-suspected"
            if uniform_fill
            else "size-valid-content-not-yet-catalogued"
        ),
    }
    if reference_path is not None:
        reference_info = audit_reference_file(reference_path)
        # Wave ROM 2 is small enough that a bounded in-memory subimage search
        # is cheap (512 KiB needle in a 4 MiB reference image).
        needle = path.read_bytes()
        haystack = reference_path.read_bytes()
        offsets = find_exact_subimage_offsets(needle, haystack)
        result["mu10_reference_search"] = {
            "reference": reference_info,
            "exact_subimage_found": bool(offsets),
            "matching_offsets": [f"0x{offset:06X}" for offset in offsets],
            "interpretation": (
                "exact-wave2-image-found-inside-provided-reference"
                if offsets else
                "no-exact-wave2-subimage-found-inside-provided-reference"
            ),
            "caution": (
                "No exact byte match does not rule out byte-order transforms, "
                "partial reuse, mask revisions or a different reference image."
            ),
        }
    return result


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--wave1", type=pathlib.Path,
                        help="local 4 MiB CS1x Wave ROM 1 dump (XR709A00)")
    parser.add_argument("--reference", type=pathlib.Path,
                        help="optional local 4 MiB MAME MU10 reference (Wave ROM 1 compare / Wave ROM 2 subimage scan)")
    parser.add_argument("--wave2", type=pathlib.Path,
                        help="optional local 512 KiB CS1x Wave ROM 2 dump (XS291A00)")
    parser.add_argument("--json", type=pathlib.Path,
                        help="optional path to write the JSON report")
    args = parser.parse_args()

    if args.wave1 is None and args.wave2 is None:
        parser.error("At least one of --wave1 or --wave2 is required")

    try:
        report: dict[str, object] = {}
        if args.wave1 is not None:
            report["wave_rom_1"] = audit_wave1(args.wave1, args.reference)
        elif args.reference is not None:
            # Validate an explicitly supplied reference even when only Wave 2
            # is being audited.
            report["mu10_reference"] = audit_reference_file(args.reference)
        if args.wave2 is not None:
            report["wave_rom_2"] = audit_wave2(args.wave2, args.reference)
    except (OSError, ValueError) as exc:
        parser.error(str(exc))

    rendered = json.dumps(report, indent=2)
    print(rendered)
    if args.json is not None:
        args.json.write_text(rendered + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
