#!/usr/bin/env python3
"""Cross-check factory PRE layer payloads against strict Current Performance captures.

Compares raw 41-byte layer records only. Does not infer AWM2 elements or Wave IDs.
"""
from __future__ import annotations
import argparse
import hashlib
import json
import pathlib
import sys
from collections import Counter, defaultdict
from typing import Any

try:
    from tools.verify_cs1x_factory_preset_bank import BankError, parse_bank, split_record
except ModuleNotFoundError:
    from verify_cs1x_factory_preset_bank import BankError, parse_bank, split_record

BANK_MSB = 0x3F
LAYER_BYTES = 41
CATALOG_FORMAT = "CS1X_CURRENT_PERFORMANCE_COLLECTION_V1"


class AuditError(ValueError):
    pass


def selector(payload: bytes) -> tuple[int, int, int]:
    if len(payload) != LAYER_BYTES:
        raise AuditError(f"layer payload must contain exactly {LAYER_BYTES} bytes")
    return payload[0], payload[1], payload[2] + 1


def extract_factory_layers(bank: bytes) -> dict[tuple[int, int, int], dict[str, Any]]:
    try:
        entries = parse_bank(bank)
    except BankError as exc:
        raise AuditError(f"factory Preset bank validation failed: {exc}") from exc
    result: dict[tuple[int, int, int], dict[str, Any]] = {}
    for slot in range(128):
        packets = split_record(bank[slot * 317:(slot + 1) * 317], slot)
        for layer_index, packet in enumerate(packets[3:]):
            payload = packet[9:-2]
            if len(payload) != LAYER_BYTES:
                raise AuditError(f"factory slot {slot+1}, layer {layer_index+1}: bad payload size")
            if payload[22] == 0:
                continue
            key = selector(payload)
            if key in result:
                raise AuditError(f"duplicate active factory selector {key}")
            result[key] = {
                "slot": slot + 1,
                "name": entries[slot]["performance_name"],
                "layer": layer_index + 1,
                "payload": payload,
                "sha256": hashlib.sha256(payload).hexdigest(),
            }
    return result


def analyze(catalog: dict[str, Any],
            factory: dict[tuple[int, int, int], dict[str, Any]],
            catalog_sha256: str | None = None,
            bank_sha256: str | None = None) -> dict[str, Any]:
    if catalog.get("format") != CATALOG_FORMAT:
        raise AuditError(f"expected catalog format {CATALOG_FORMAT}")
    raw_snapshots = catalog.get("strict_valid_performances")
    if not isinstance(raw_snapshots, list):
        raise AuditError("catalog is missing strict_valid_performances")

    snapshots = []
    seen: set[str] = set()
    for index, item in enumerate(raw_snapshots):
        source = item.get("source") or {}
        digest = source.get("sha256")
        if not isinstance(digest, str) or len(digest) != 64:
            raise AuditError(f"snapshot {index}: missing/invalid source SHA-256")
        try:
            int(digest, 16)
        except ValueError as exc:
            raise AuditError(f"snapshot {index}: source SHA-256 is not hexadecimal") from exc
        digest = digest.lower()
        if digest not in seen:
            seen.add(digest)
            snapshots.append(item)

    archive: dict[tuple[int, int, int], list[dict[str, Any]]] = defaultdict(list)
    layer_rows = enabled_rows = pre_rows = enabled_pre_rows = 0
    for index, item in enumerate(snapshots):
        source = item.get("source") or {}
        digest = source["sha256"].lower()
        filename = str(source.get("file", f"snapshot-{index}"))
        performance = str((item.get("capture") or {}).get("decoded_name", ""))
        layers = item.get("layers")
        if not isinstance(layers, list) or len(layers) != 4:
            raise AuditError(f"{filename}: expected four layer payloads")
        for layer in layers:
            layer_rows += 1
            try:
                payload = bytes.fromhex(layer["raw_payload_hex"])
            except (KeyError, ValueError, TypeError) as exc:
                raise AuditError(f"{filename}: invalid/missing raw layer payload") from exc
            key = selector(payload)
            declared = (
                int(layer.get("voice_bank_msb", -1)),
                int(layer.get("voice_bank_lsb", -1)),
                int(layer.get("program_number_data_list_1_based", -1)),
            )
            if key != declared:
                raise AuditError(f"{filename}: raw selector {key} disagrees with parsed selector {declared}")
            enabled = bool(layer.get("enabled", False))
            if enabled != (payload[22] != 0):
                raise AuditError(f"{filename}: enabled flag disagrees with raw layer byte 0x16")
            enabled_rows += int(enabled)
            if not enabled:
                continue
            if key[0] != BANK_MSB:
                continue
            pre_rows += 1
            enabled_pre_rows += 1
            archive[key].append({
                "source_sha256": digest,
                "source_file": filename,
                "performance_name": performance,
                "layer": int(layer.get("layer", 0)),
                "enabled": enabled,
                "payload": payload,
            })

    overlap = set(factory) & set(archive)
    selectors = []
    exact_rows = exact_enabled_rows = 0
    bank_summary: dict[int, dict[str, int]] = {}
    for key in sorted(factory):
        ref = factory[key]
        rows = archive.get(key, [])
        variants: dict[bytes, list[dict[str, Any]]] = defaultdict(list)
        for row in rows:
            variants[row["payload"]].append(row)
        exact = [row for row in rows if row["payload"] == ref["payload"]]
        exact_enabled = [row for row in exact if row["enabled"]]
        exact_rows += len(exact)
        exact_enabled_rows += len(exact_enabled)

        bank = key[1]
        summary = bank_summary.setdefault(bank, {"factory_selectors": 0, "archive_examples": 0, "exact_matches": 0})
        summary["factory_selectors"] += 1
        summary["archive_examples"] += int(bool(rows))
        summary["exact_matches"] += len(exact)

        offsets = []
        for offset, factory_value in enumerate(ref["payload"]):
            counts = Counter(row["payload"][offset] for row in rows)
            if rows:
                offsets.append({
                    "offset": f"0x{offset:02X}",
                    "factory_value": f"0x{factory_value:02X}",
                    "matching_rows": sum(row["payload"][offset] == factory_value for row in rows),
                    "unique_values": len(counts),
                    "mode_value": f"0x{counts.most_common(1)[0][0]:02X}",
                })
        payload_variants = []
        for payload, variant_rows in sorted(
            variants.items(), key=lambda pair: hashlib.sha256(pair[0]).hexdigest()
        ):
            payload_variants.append({
                "sha256": hashlib.sha256(payload).hexdigest(),
                "occurrences": len(variant_rows),
                "enabled_occurrences": sum(row["enabled"] for row in variant_rows),
                "matches_factory": payload == ref["payload"],
                "source_sha256": sorted({row["source_sha256"] for row in variant_rows}),
                "source_files": sorted({row["source_file"] for row in variant_rows}),
                "performance_names": sorted({row["performance_name"] for row in variant_rows}),
            })
        selectors.append({
            "bank_msb": key[0], "bank_lsb": key[1], "program_number": key[2],
            "factory": {"slot": ref["slot"], "performance_name": ref["name"],
                        "layer": ref["layer"], "payload_sha256": ref["sha256"]},
            "observed": bool(rows),
            "archive_rows": len(rows),
            "enabled_archive_rows": sum(row["enabled"] for row in rows),
            "unique_payloads": len(variants),
            "exact_factory_matches": len(exact),
            "exact_factory_matches_enabled": len(exact_enabled),
            "payload_variants": payload_variants,
            "byte_offset_evidence": offsets,
        })

    archive_lsb = Counter(str(key[1]) for key in archive)
    return {
        "format": "CS1X_PRE_LAYER_PAYLOAD_CROSSCHECK_V1",
        "inputs": {"catalog_sha256": catalog_sha256, "factory_bank_sha256": bank_sha256},
        "archive_summary": {
            "strict_snapshots": len(raw_snapshots),
            "unique_source_hashes": len(snapshots),
            "duplicate_snapshot_occurrences_removed": len(raw_snapshots) - len(snapshots),
            "unique_snapshot_layer_rows": layer_rows,
            "unique_snapshot_enabled_layer_rows": enabled_rows,
            "msb_0x3f_layer_rows": pre_rows,
            "msb_0x3f_enabled_layer_rows": enabled_pre_rows,
            "msb_0x3f_unique_selectors": len(archive),
            "msb_0x3f_selectors_by_lsb": dict(sorted(archive_lsb.items(), key=lambda x: int(x[0]))),
        },
        "factory_summary": {
            "active_layer_references": len(factory),
            "selectors_by_pre_bank_lsb": {
                str(bank): value["factory_selectors"]
                for bank, value in sorted(bank_summary.items())
            },
        },
        "comparison_summary": {
            "selectors_in_archive": len(archive),
            "factory_selectors_with_archive_examples": len(overlap),
            "factory_selectors_without_archive_examples": len(set(factory) - set(archive)),
            "factory_selector_coverage_percent": round(100 * len(overlap) / len(factory), 2) if factory else 0,
            "archive_rows_for_overlapping_factory_selectors": sum(len(archive[key]) for key in overlap),
            "exact_factory_payload_match_rows": exact_rows,
            "exact_factory_payload_match_enabled_rows": exact_enabled_rows,
            "selectors_with_exact_factory_payload_match": sum(
                any(row["payload"] == factory[key]["payload"] for row in archive[key])
                for key in overlap
            ),
            "selectors_by_bank": {str(bank): value for bank, value in sorted(bank_summary.items())},
        },
        "selectors": selectors,
        "interpretation_boundary": [
            "Current Performance snapshots are editable Performance-layer captures, not direct factory voice ROM records.",
            "A 41-byte exact match proves the layer payload is identical; it does not reveal AWM2 element count, Wave IDs, sample addresses, root-key maps or loop points.",
            "Differences for the same selector may be Performance-layer overrides, not a different underlying PRE voice sample map.",
            "Missing archive examples are collection coverage gaps, not proof of missing factory voices.",
            "Two current MSB 0x3F selectors use LSB 0x0C; they are retained as raw values and not labelled PRE12 because the known catalogue stops at PRE11.",
            "Duplicate source SHA-256 files are counted once.",
        ],
    }


def render_markdown(report: dict[str, Any]) -> str:
    archive = report["archive_summary"]
    factory = report["factory_summary"]
    comparison = report["comparison_summary"]
    labels = {0:"PRE00", 1:"PRE01", 2:"PRE02", 3:"PRE03"}
    lines = [
        "# CS1x PRE factory layer payload cross-check", "",
        "## Coverage summary", "",
        f"- Strict Current Performance snapshots: **{archive['strict_snapshots']}**",
        f"- Unique source SHA-256 snapshots: **{archive['unique_source_hashes']}**",
        f"- Duplicate occurrences removed: **{archive['duplicate_snapshot_occurrences_removed']}**",
        f"- Layer rows after deduplication: **{archive['unique_snapshot_layer_rows']}**",
        f"- MSB 0x3F layer rows: **{archive['msb_0x3f_layer_rows']}** ({archive['msb_0x3f_enabled_layer_rows']} enabled)",
        f"- Factory active layer references: **{factory['active_layer_references']}**",
        f"- Factory selectors represented in the archive: **{comparison['factory_selectors_with_archive_examples']} / {factory['active_layer_references']}** ({comparison['factory_selector_coverage_percent']}%)",
        f"- Selectors without archive examples: **{comparison['factory_selectors_without_archive_examples']}**",
        f"- Byte-identical factory payload matches: **{comparison['exact_factory_payload_match_rows']}** across **{comparison['selectors_with_exact_factory_payload_match']}** selectors",
        "", "## Coverage by factory PRE bank", "",
        "| Bank | Factory selectors | Archive examples | Exact matches |",
        "|---|---:|---:|---:|",
    ]
    for bank, stats in sorted(comparison["selectors_by_bank"].items(), key=lambda item: int(item[0])):
        lines.append(
            f"| {labels.get(int(bank), f'LSB 0x{int(bank):02X}')} | "
            f"{stats['factory_selectors']} | {stats['archive_examples']} | {stats['exact_matches']} |"
        )
    lines.extend(["", "## Shared selectors", "",
                  "| Bank | Program | Factory slot | Archive rows | Unique payloads | Exact matches |",
                  "|---|---:|---:|---:|---:|---:|"])
    for row in report["selectors"]:
        if row["observed"]:
            bank = labels.get(row["bank_lsb"], f"LSB 0x{row['bank_lsb']:02X}")
            lines.append(
                f"| {bank} | {row['program_number']} | {row['factory']['slot']} | "
                f"{row['archive_rows']} | {row['unique_payloads']} | {row['exact_factory_matches']} |"
            )
    lines.extend([
        "", "## Interpretation boundary", "",
        "The comparison uses exact 41-byte layer payloads only. An exact match confirms the "
        "Current Performance layer record equals the factory-bank layer record; it does not "
        "reveal AWM2 elements, Wave IDs, sample addresses, root-key maps, loop points or SWP00 registers.",
        "Differences for one selector may be editable Performance overrides. Missing examples are "
        "archive coverage gaps, not missing voices. LSB 0x0C is left unresolved rather than assumed to be PRE12.", "",
    ])
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--catalog", required=True, type=pathlib.Path)
    parser.add_argument("--factory-bank", required=True, type=pathlib.Path)
    parser.add_argument("--json-report", required=True, type=pathlib.Path)
    parser.add_argument("--markdown", type=pathlib.Path)
    args = parser.parse_args()
    try:
        catalog_bytes = args.catalog.read_bytes()
        bank_bytes = args.factory_bank.read_bytes()
        catalog = json.loads(catalog_bytes)
        factory = extract_factory_layers(bank_bytes)
        report = analyze(
            catalog, factory,
            hashlib.sha256(catalog_bytes).hexdigest(),
            hashlib.sha256(bank_bytes).hexdigest(),
        )
        args.json_report.parent.mkdir(parents=True, exist_ok=True)
        args.json_report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        if args.markdown:
            args.markdown.parent.mkdir(parents=True, exist_ok=True)
            args.markdown.write_text(render_markdown(report), encoding="utf-8")
        print(json.dumps(report["comparison_summary"], indent=2))
        return 0
    except (OSError, json.JSONDecodeError, AuditError) as exc:
        print(f"CS1x PRE layer payload audit failed: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
