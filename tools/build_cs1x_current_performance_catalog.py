#!/usr/bin/env python3
"""Build a provenance-aware catalogue from CS1x Current Performance .syx files.

This scans page-0x60 seven-packet edit-buffer snapshots. It deliberately
keeps user/editor Performance captures separate from factory ROM/sample data.
The catalogue extracts layer selectors and splits, never AWM2 Wave IDs.
"""
from __future__ import annotations

import argparse
import csv
import hashlib
import json
import pathlib
from collections import Counter, defaultdict
from typing import Any

try:
    from tools.export_cs1x_current_performance import (
        CurrentPerformanceError,
        parse_current_performance,
        split_sysex_stream,
    )
except ModuleNotFoundError:
    # Also support direct execution as: python3 tools/build_cs1x_current_performance_catalog.py
    from export_cs1x_current_performance import (
        CurrentPerformanceError,
        parse_current_performance,
        split_sysex_stream,
    )


def _is_current_page_candidate(path: pathlib.Path) -> tuple[bool, str | None]:
    """Identify the first CS1x packet without requiring the whole stream intact."""
    try:
        raw = path.read_bytes()
    except OSError as exc:
        return False, str(exc)
    start = raw.find(b"\xF0")
    if start < 0:
        return False, None
    end = raw.find(b"\xF7", start + 1)
    if end < 0:
        return False, "unterminated first SysEx packet"
    packet = raw[start:end + 1]
    if len(packet) < 9 or packet[1] != 0x43 or packet[3] != 0x4B:
        return False, None
    return packet[6] == 0x60, None


def _summary_for_snapshots(snapshots: list[dict[str, Any]]) -> dict[str, Any]:
    selectors: dict[tuple[int, int, int], dict[str, int]] = {}
    payloads: set[str] = set()
    enabled_layer_count = 0
    layer_rows = 0
    for report in snapshots:
        for layer in report["layers"]:
            layer_rows += 1
            payloads.add(layer["raw_payload_hex"])
            if layer["enabled"]:
                enabled_layer_count += 1
            key = (
                layer["voice_bank_msb"],
                layer["voice_bank_lsb"],
                layer["program_number_data_list_1_based"],
            )
            counts = selectors.setdefault(
                key, {"appearances": 0, "enabled_appearances": 0}
            )
            counts["appearances"] += 1
            counts["enabled_appearances"] += int(layer["enabled"])

    return {
        "performance_count": len(snapshots),
        "layer_rows": layer_rows,
        "enabled_layer_rows": enabled_layer_count,
        "unique_layer_payloads_41_bytes": len(payloads),
        "unique_bank_program_selectors": len(selectors),
        "selectors": [
            {
                "bank_msb": key[0],
                "bank_lsb": key[1],
                "program_number_data_list_1_based": key[2],
                **counts,
            }
            for key, counts in sorted(selectors.items())
        ],
    }


def build_catalog(
    input_dir: pathlib.Path,
    *,
    include_invalid_checksums: bool = False,
) -> dict[str, Any]:
    if not input_dir.is_dir():
        raise ValueError(f"input directory does not exist: {input_dir}")

    candidates = 0
    strict_snapshots: list[dict[str, Any]] = []
    unverified_snapshots: list[dict[str, Any]] = []
    rejected: list[dict[str, str]] = []
    outside_stream: list[dict[str, Any]] = []

    files = sorted(
        p for p in input_dir.rglob("*")
        if p.is_file() and p.suffix.lower() in {".syx", ".sx"}
    )
    for path in files:
        is_candidate, detection_error = _is_current_page_candidate(path)
        if detection_error:
            rejected.append({
                "file": path.relative_to(input_dir).as_posix(),
                "classification": "stream_error",
                "reason": detection_error,
            })
            continue
        if not is_candidate:
            continue
        candidates += 1
        relative = path.relative_to(input_dir).as_posix()
        try:
            raw = path.read_bytes()
            report = parse_current_performance(
                raw,
                source_file=relative,
                label=path.stem,
                require_valid_checksums=True,
            )
            strict_snapshots.append(report)
            if report["source"]["outside_sysex_bytes_ignored"]:
                outside_stream.append({
                    "file": relative,
                    "outside_sysex_bytes": report["source"]["outside_sysex_bytes_ignored"],
                })
        except CurrentPerformanceError as exc:
            classification = (
                "checksum_invalid"
                if "invalid CS1x checksum" in str(exc)
                else "structure_invalid"
            )
            if classification == "checksum_invalid" and include_invalid_checksums:
                try:
                    unverified = parse_current_performance(
                        raw,
                        source_file=relative,
                        label=path.stem,
                        require_valid_checksums=False,
                    )
                    unverified_snapshots.append(unverified)
                    continue
                except CurrentPerformanceError as second_exc:
                    exc = second_exc
                    classification = "structure_invalid"
            rejected.append({
                "file": relative,
                "classification": classification,
                "reason": str(exc),
            })

    digest_sources: dict[str, list[str]] = defaultdict(list)
    for report in strict_snapshots:
        digest_sources[report["source"]["sha256"]].append(report["source"]["file"])
    duplicate_groups = [
        {"sha256": digest, "files": sorted(names), "count": len(names)}
        for digest, names in sorted(digest_sources.items())
        if len(names) > 1
    ]

    strict_summary = _summary_for_snapshots(strict_snapshots)
    unverified_summary = _summary_for_snapshots(unverified_snapshots)
    reasons = Counter(item["classification"] for item in rejected)

    return {
        "format": "CS1X_CURRENT_PERFORMANCE_COLLECTION_V1",
        "collection_scope": (
            "Current Performance page-0x60 edit-buffer snapshots from the supplied "
            "CS1x Editor/Performance collections. These are Performance/layer "
            "configuration captures; they are not automatically factory presets, "
            "firmware tables, AWM2 descriptors or physical Wave ROM data."
        ),
        "source": {
            "input_directory": str(input_dir),
            "files_scanned": len(files),
            "current_page_candidates": candidates,
            "strict_valid_performances": len(strict_snapshots),
            "included_checksum_unverified_performances": len(unverified_snapshots),
            "rejected_candidates": len(rejected),
            "rejection_counts": dict(sorted(reasons.items())),
            "duplicate_strict_dump_groups": len(duplicate_groups),
            "strict_unique_source_hashes": len(digest_sources),
        },
        "strict_valid_summary": strict_summary,
        "unverified_summary": unverified_summary if include_invalid_checksums else None,
        "duplicate_sources": duplicate_groups,
        "strict_valid_performances": strict_snapshots,
        "unverified_performances": unverified_snapshots,
        "rejected": rejected,
        "streams_with_non_sysex_bytes": outside_stream,
        "evidence_boundary": {
            "strict_snapshots_require_all_seven_checksums": True,
            "invalid_checksum_records_are_separate": True,
            "original_input_files_modified": False,
            "raw_packet_bytes_and_41_byte_layer_payloads_embedded": True,
            "does_not_claim_factory_preset_provenance": True,
            "does_not_extract_wave_ids_or_sample_offsets": True,
            "does_not_infer_awm2_element_count_from_performance_layer_count": True,
        },
    }


def write_layers_csv(path: pathlib.Path, snapshots: list[dict[str, Any]]) -> int:
    columns = [
        "source_file", "source_sha256", "performance_name", "layer", "enabled",
        "voice_bank_msb", "voice_bank_lsb", "program_change_zero_based",
        "program_number_data_list_1_based", "key_low", "key_high",
        "velocity_low", "velocity_high", "note_shift_semitones",
        "volume_raw", "pan_raw", "chorus_send_raw", "reverb_send_raw",
        "variation_send_raw", "raw_payload_hex",
    ]
    row_count = 0
    with path.open("w", newline="", encoding="utf-8") as output:
        writer = csv.DictWriter(output, fieldnames=columns, extrasaction="ignore")
        writer.writeheader()
        for report in snapshots:
            source = report["source"]
            name = report["capture"]["decoded_name"]
            for layer in report["layers"]:
                writer.writerow({
                    **layer,
                    "source_file": source["file"],
                    "source_sha256": source["sha256"],
                    "performance_name": name,
                })
                row_count += 1
    return row_count


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input-dir", required=True, type=pathlib.Path)
    parser.add_argument("--json-report", required=True, type=pathlib.Path)
    parser.add_argument("--layers-csv", required=True, type=pathlib.Path)
    parser.add_argument(
        "--include-invalid-checksums", action="store_true",
        help="include checksum-invalid snapshots in a separate unverified section",
    )
    args = parser.parse_args()

    input_dir = args.input_dir.resolve()
    outputs = (args.json_report.resolve(), args.layers_csv.resolve())
    if outputs[0] == outputs[1]:
        parser.error("JSON and CSV outputs must use different paths")
    if any(path == input_dir or input_dir in path.parents for path in outputs):
        parser.error("outputs must be outside the scanned input directory")
    for path in outputs:
        if not path.parent.is_dir():
            parser.error(f"output directory does not exist: {path.parent}")

    try:
        report = build_catalog(
            input_dir,
            include_invalid_checksums=args.include_invalid_checksums,
        )
        csv_rows = write_layers_csv(args.layers_csv, report["strict_valid_performances"])
        if args.include_invalid_checksums:
            report["source"]["strict_layer_csv_rows"] = csv_rows
        else:
            report["source"]["layer_csv_rows"] = csv_rows
        args.json_report.write_text(
            json.dumps(report, indent=2, sort_keys=True) + "\n",
            encoding="utf-8",
        )
    except (OSError, ValueError) as exc:
        parser.error(str(exc))

    print(json.dumps({
        "source": report["source"],
        "strict_valid_summary": {
            key: value for key, value in report["strict_valid_summary"].items()
            if key != "selectors"
        },
        "unverified_summary": (
            {
                key: value for key, value in report["unverified_summary"].items()
                if key != "selectors"
            }
            if report["unverified_summary"] else None
        ),
        "json_report": str(args.json_report),
        "layers_csv": str(args.layers_csv),
        "csv_rows": csv_rows,
    }, indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
