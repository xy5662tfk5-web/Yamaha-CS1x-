#!/usr/bin/env python3
"""Export checksum-verified CS1x Performance banks and individual SysEx records.

The exporter consumes the asset-review directory produced by
inspect_uploaded_assets.py. Source bytes are copied unchanged; the manifest
records their original path, digest and (for banks) all 128 slot names.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import zipfile
from pathlib import Path, PurePosixPath
from typing import Any


def _safe_source(root: Path, relative: str) -> Path:
    candidate = (root / relative).resolve()
    if not candidate.is_relative_to(root.resolve()):
        raise ValueError(f"Source path escapes asset-review directory: {relative}")
    if not candidate.is_file():
        raise FileNotFoundError(f"Missing source file: {relative}")
    return candidate


def _read_verified(root: Path, relative: str, expected_sha256: str) -> bytes:
    data = _safe_source(root, relative).read_bytes()
    actual = hashlib.sha256(data).hexdigest()
    if actual.lower() != expected_sha256.lower():
        raise ValueError(
            f"SHA-256 mismatch for {relative}: expected {expected_sha256}, got {actual}"
        )
    return data


def export_library(asset_review: Path, output_zip: Path) -> dict[str, Any]:
    asset_review = asset_review.resolve()
    report_path = asset_review / "asset_report.json"
    report = json.loads(report_path.read_text(encoding="utf-8"))

    bank_entries: list[tuple[str, bytes]] = []
    banks_manifest: list[dict[str, Any]] = []
    for index, bank in enumerate(report.get("performance_banks", []), start=1):
        if (
            not bank.get("complete_128_slot_bank")
            or bank.get("performance_record_count") != 128
            or bank.get("checksum_failures") != 0
        ):
            continue
        records = bank.get("records", [])
        if len(records) != 128 or [record.get("slot") for record in records] != list(range(128)):
            raise ValueError(f"Bank is not a contiguous 128-slot bank: {bank.get('source')}")
        if not all(record.get("valid") for record in records):
            raise ValueError(f"Bank contains an invalid slot: {bank.get('source')}")

        source = bank["source"]
        if bank.get("source_type") == "Performances.zip":
            source_path = f"performances_zip/{source}"
        elif bank.get("source_type") == "CS1xEdit12.lha":
            source_path = f"cs1x_editor_lha/{source}"
        else:
            raise ValueError(f"Unknown Performance bank source type: {bank.get('source_type')}")

        data = _read_verified(asset_review, source_path, bank["sha256"])
        filename = PurePosixPath(source).name
        # Keep all complete banks in one flat, globally numbered directory so
        # Runtime Bundle lexicographic ordering matches manifest bank IDs.
        target = f"banks/{index:02d}_{filename}"
        bank_entries.append((target, data))
        banks_manifest.append({
            "id": index,
            "source": source,
            "source_type": bank["source_type"],
            "file": target,
            "sha256": bank["sha256"],
            "size": len(data),
            "slot_count": 128,
            "records": [
                {
                    "slot": record["slot"],
                    "name": record["name"],
                    "sha256": record["sha256"],
                }
                for record in records
            ],
        })

    singles: dict[str, dict[str, Any]] = {}
    for item in report.get("performances_zip", {}).get("sysex_files", []):
        if (
            item.get("message_count") != 7
            or item.get("cs1x_checksum_checked") != 7
            or item.get("cs1x_checksum_passed") != 7
        ):
            continue
        source_path = f"performances_zip/{item['file']}"
        data = _read_verified(asset_review, source_path, item["sha256"])
        digest = hashlib.sha256(data).hexdigest()
        record = singles.setdefault(digest, {"data": data, "origins": []})
        record["origins"].append(item["file"])

    # The editor archive report records the count of individual .sx files
    # whose seven CS1x packet checksums all passed. Retain only the exact set
    # of those extracted files and independently verify each outer SHA-256.
    editor_report = report.get("cs1x_editor_lha", {})
    if editor_report.get("individual_performance_checksum_pass_count", 0):
        editor_names = [
            item for item in editor_report.get("extracted_files", [])
            if item.get("name", "").startswith("CS1xEditor/Performances/")
            and item.get("name", "").lower().endswith(".sx")
        ]
        if len(editor_names) != editor_report["individual_performance_checksum_pass_count"]:
            raise ValueError("Editor single-Performance inventory count does not match extracted files")
        for item in editor_names:
            source_path = f"cs1x_editor_lha/{item['name']}"
            data = _read_verified(asset_review, source_path, item["sha256"])
            digest = hashlib.sha256(data).hexdigest()
            record = singles.setdefault(digest, {"data": data, "origins": []})
            record["origins"].append(item["name"])

    single_entries: list[tuple[str, bytes]] = []
    singles_manifest: list[dict[str, Any]] = []
    for index, (digest, record) in enumerate(sorted(singles.items()), start=1):
        first_origin = record["origins"][0]
        stem = Path(first_origin).stem
        slug = re.sub(r"[^A-Za-z0-9._-]+", "_", stem).strip("_") or "Performance"
        target = f"single_performances/{index:04d}_{slug}_{digest[:10]}.syx"
        data = record["data"]
        single_entries.append((target, data))
        singles_manifest.append({
            "file": target,
            "name": stem,
            "sha256": digest,
            "size": len(data),
            "origins": sorted(set(record["origins"])),
        })

    manifest = {
        "title": "Yamaha CS1x Performance Library — verified source archive",
        "scope": (
            "Checksum-validated CS1x Performance SysEx records and complete "
            "128-slot bank dumps. These are Performance settings, not Wave ROM "
            "or AWM2 sample data."
        ),
        "metrics": {
            "complete_128_slot_banks": len(bank_entries),
            "bank_slot_occurrences": sum(len(bank["records"]) for bank in banks_manifest),
            "unique_bank_records": report.get("performance_catalog_unique_records"),
            "verified_performance_zip_singles": report.get("performances_zip", {}).get(
                "single_performance_checksum_pass_count", 0
            ),
            "editor_verified_singles": editor_report.get(
                "individual_performance_checksum_pass_count", 0
            ),
            "unique_single_performances": len(single_entries),
        },
        "banks": banks_manifest,
        "single_performances": singles_manifest,
    }

    output_zip.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(output_zip, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for target, data in bank_entries + single_entries:
            archive.writestr(target, data)
        archive.writestr("manifest.json", json.dumps(manifest, ensure_ascii=False, indent=2) + "\n")
        archive.writestr(
            "README.md",
            "# Yamaha CS1x Performance Library\n\n"
            "This archive preserves checksum-validated CS1x Performance SysEx data. "
            "It contains complete 128-slot bank dumps and deduplicated individual "
            "Performance dumps. Original source bytes are copied unchanged.\n\n"
            "The files encode Performance settings and voice selectors. They do not "
            "contain Yamaha IC20/IC21 Wave ROM images, the AWM2 sample directory, "
            "or verified SWP00 sample/control maps. A Performance can play its "
            "intended timbre only when the active runtime has matching voice/sample "
            "data. See manifest.json for source paths, SHA-256 hashes and slot names.\n"
        )
    return manifest


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--asset-review", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    manifest = export_library(args.asset_review, args.output)
    print(json.dumps(manifest["metrics"], ensure_ascii=False, sort_keys=True))
    print(f"exported={args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
