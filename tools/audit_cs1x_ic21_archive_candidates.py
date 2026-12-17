#!/usr/bin/env python3
"""Find and classify 512-KiB candidates for Yamaha CS1x IC21 (Wave ROM 2).

This is an inventory tool, not a ROM authenticator. A filename or exact size
never proves that a file came from a physical CS1x IC21. The tool deliberately
keeps explicit placeholders, known cross-model firmware, and unclassified
512-KiB members separate from files named as IC21/WAVE2 candidates.
"""
from __future__ import annotations

import argparse
import collections
import hashlib
import io
import json
import pathlib
import re
import zipfile
import zlib
from dataclasses import dataclass
from typing import Iterable

EXPECTED_BYTES = 512 * 1024
MAX_DEPTH = 3
MAX_MEMBER_BYTES = 16 * 1024 * 1024
MAX_TOTAL_BYTES = 256 * 1024 * 1024

IC21_TOKENS = ("ic21", "wave2", "wave_rom_2", "wave-rom-2",
               "msm534021", "xs291a00")
PLACEHOLDER_TOKENS = ("placeholder", "not-dumped", "not_dumped",
                      "no_dump", "nodump", "legacy-loader-padding",
                      "legacy_loader_padding")
MU50_BIOS_NAMES = {
    "xq332e0.bin",
    "xr174c0.ic7",
    "yamaha_mu50.bin",
}


class ArchiveScanError(ValueError):
    """Raised when an archive cannot be safely inspected."""


@dataclass
class ScanState:
    total_uncompressed: int = 0
    members_seen: int = 0
    results: list[dict] | None = None

    def __post_init__(self) -> None:
        if self.results is None:
            self.results = []


def _fingerprint(data: bytes) -> dict:
    counts = collections.Counter(data)
    total = len(data)
    entropy = 0.0
    if total:
        import math
        entropy = -sum((count / total) * math.log2(count / total)
                       for count in counts.values())
    return {
        "size_bytes": total,
        "crc32": f"{zlib.crc32(data) & 0xFFFFFFFF:08X}",
        "sha1": hashlib.sha1(data).hexdigest(),
        "sha256": hashlib.sha256(data).hexdigest(),
        "unique_byte_values": len(counts),
        "zero_bytes": counts.get(0x00, 0),
        "ff_bytes": counts.get(0xFF, 0),
        "entropy_bits_per_byte": round(entropy, 6),
        "uniform_fill": (f"0x{data[0]:02X}"
                         if data and len(counts) == 1 else None),
    }


def _classify(name: str, archive_chain: tuple[str, ...],
              data: bytes) -> tuple[str, list[str]]:
    normalized = name.lower()
    chain_text = " ".join(archive_chain).lower()
    fingerprint = _fingerprint(data)
    exact_name = any(token in normalized for token in IC21_TOKENS)
    placeholder_name = any(token in normalized for token in PLACEHOLDER_TOKENS)

    if len(data) != EXPECTED_BYTES:
        if exact_name:
            return "named_ic21_size_mismatch", [
                f"Expected {EXPECTED_BYTES} bytes; found {len(data)}."
            ]
        return "not_a_512k_candidate", []

    if placeholder_name:
        return "explicit_placeholder_or_padding", [
            "Filename explicitly marks this member as placeholder, NO_DUMP, or padding."
        ]

    if fingerprint["uniform_fill"] in ("0x00", "0xFF"):
        return "uniform_fill_placeholder", [
            f"Entire member is uniform {fingerprint['uniform_fill']} data."
        ]

    basename = pathlib.PurePosixPath(normalized).name
    if basename in MU50_BIOS_NAMES and "mu50" in chain_text:
        return "known_mu50_cpu_firmware", [
            "This is a documented MU50 CPU/firmware alternative, not SWP00 Wave ROM 2."
        ]

    if "xq056e0.ic09" == basename and "qs300" in chain_text:
        return "known_qs300_subcpu_firmware", [
            "This is the QS300 SubCPU ROM used as firmware/table research data, not CS1x IC21."
        ]

    if exact_name:
        return "named_ic21_candidate_unverified", [
            "Name matches IC21/WAVE2/target part; physical provenance is still unverified.",
            "Repeat a physical read twice and compare SHA-256 before promotion."
        ]

    if any(token in normalized for token in ("firmware", "bios", "subcpu", "main-rom")):
        return "firmware_or_cpu_rom_named", [
            "Member name indicates firmware/CPU ROM rather than waveform data."
        ]

    return "unclassified_512k_member", [
        "512-KiB size alone is not evidence that this is CS1x IC21."
    ]


def _record(name: str, archive_chain: tuple[str, ...],
            data: bytes, state: ScanState) -> None:
    classification, notes = _classify(name, archive_chain, data)
    assert state.results is not None
    state.results.append({
        "archive_chain": list(archive_chain),
        "member": name,
        "classification": classification,
        "fingerprint": _fingerprint(data),
        "notes": notes,
    })


def _scan_zip_bytes(data: bytes, label: str, state: ScanState,
                    chain: tuple[str, ...], depth: int) -> None:
    if depth > MAX_DEPTH:
        raise ArchiveScanError(
            f"Nested archive depth exceeds {MAX_DEPTH}: {'!/'.join(chain)}"
        )
    try:
        with zipfile.ZipFile(io.BytesIO(data)) as archive:
            for info in archive.infolist():
                if info.is_dir():
                    continue
                state.members_seen += 1
                state.total_uncompressed += info.file_size
                if state.total_uncompressed > MAX_TOTAL_BYTES:
                    raise ArchiveScanError(
                        f"Uncompressed archive scan exceeds {MAX_TOTAL_BYTES} bytes"
                    )

                member_label = f"{label}!/{info.filename}"
                if info.file_size > MAX_MEMBER_BYTES:
                    continue
                if info.file_size == EXPECTED_BYTES:
                    payload = archive.read(info)
                    _record(info.filename, chain + (label,), payload, state)
                elif (info.filename.lower().endswith(".zip")
                      and info.file_size <= MAX_MEMBER_BYTES):
                    nested = archive.read(info)
                    if nested[:4] == b"PK\x03\x04":
                        _scan_zip_bytes(nested, member_label, state,
                                        chain + (label,), depth + 1)
                elif any(token in info.filename.lower()
                         for token in IC21_TOKENS):
                    payload = archive.read(info)
                    classification, notes = _classify(
                        info.filename, chain + (label,), payload
                    )
                    assert state.results is not None
                    state.results.append({
                        "archive_chain": list(chain + (label,)),
                        "member": info.filename,
                        "classification": classification,
                        "fingerprint": _fingerprint(payload),
                        "notes": notes,
                    })
    except (zipfile.BadZipFile, OSError, RuntimeError) as exc:
        raise ArchiveScanError(f"Cannot inspect ZIP {label}: {exc}") from exc


def scan_inputs(paths: Iterable[pathlib.Path]) -> dict:
    state = ScanState()
    input_reports = []
    for path in paths:
        try:
            payload = path.read_bytes()
        except OSError as exc:
            raise ArchiveScanError(f"Cannot read {path}: {exc}") from exc

        if payload[:4] == b"PK\x03\x04" or zipfile.is_zipfile(path):
            _scan_zip_bytes(payload, path.name, state, (), 0)
            input_reports.append({"path": str(path), "type": "zip"})
        else:
            _record(path.name, (), payload, state)
            input_reports.append({"path": str(path), "type": "raw_file"})

    results = state.results or []
    counts = collections.Counter(item["classification"] for item in results)
    return {
        "schema": "CS1X_IC21_ARCHIVE_CANDIDATE_SCAN_V1",
        "target": {
            "reference_designator": "IC21",
            "yamaha_part_number": "XS291A00",
            "device_marking": "MSM534021B",
            "expected_bytes": EXPECTED_BYTES,
            "expected_organization": "512K x 8",
        },
        "inputs": input_reports,
        "summary": {
            "archive_members_seen": state.members_seen,
            "512k_or_named_members": len(results),
            "classification_counts": dict(sorted(counts.items())),
            "verified_physical_ic21_dumps": 0,
        },
        "candidates": results,
        "evidence_policy": [
            "A 512-KiB file is not automatically a Wave ROM.",
            "A named IC21 candidate remains unverified until provenance and repeated read hashes are established.",
            "Explicit placeholder/padding files and known CPU firmware are never promoted as waveform data.",
            "The report does not infer an SWP00 bus base or chip-select equation.",
        ],
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("inputs", nargs="+", type=pathlib.Path,
                        help="ZIP archives and/or raw files to inspect")
    parser.add_argument("--json-out", type=pathlib.Path,
                        help="optional path for a machine-readable JSON report")
    args = parser.parse_args()

    try:
        report = scan_inputs(args.inputs)
    except ArchiveScanError as exc:
        parser.error(str(exc))

    rendered = json.dumps(report, indent=2) + "\n"
    if args.json_out:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(rendered, encoding="utf-8")
    print(rendered, end="")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
