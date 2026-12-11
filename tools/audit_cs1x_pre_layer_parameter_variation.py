#!/usr/bin/env python3
"""Audit 41-byte layer parameter variation for the same factory PRE voice selector.

The report compares raw Performance-layer payloads from verified full banks and
Current Performance captures. It does not infer sample-map or SWP00 conversions.
"""
from __future__ import annotations

import argparse
import zipfile
import hashlib
import json
import pathlib
import sys
from collections import Counter, defaultdict
from typing import Any

try:
    from tools.audit_cs1x_pre_library_coverage import (
        AuditError,
        add_current_catalog,
        factory_layers,
        parse_library_banks,
    )
except ModuleNotFoundError:
    from audit_cs1x_pre_library_coverage import (
        AuditError,
        add_current_catalog,
        factory_layers,
        parse_library_banks,
    )

PARAMETER_NAMES = {
    0: "voiceBankMsb",
    1: "voiceBankLsb",
    2: "voiceNumberRaw",
    3: "playModeRaw",
    4: "noteShiftRaw",
    5: "detuneHighRaw",
    6: "detuneLowRaw",
    7: "volume",
    8: "velocitySensitivityDepth",
    9: "velocitySensitivityOffsetRaw",
    10: "panRaw",
    11: "noteLimitLow",
    12: "noteLimitHigh",
    13: "chorusSend",
    14: "reverbSend",
    15: "variationSend",
    16: "lfoKeySync",
    17: "filterCutoffRaw",
    18: "filterResonanceRaw",
    19: "ampEgAttackRaw",
    20: "ampEgDecayRaw",
    21: "ampEgReleaseRaw",
    22: "receiveNoteMuteRaw",
    23: "pitchEgInitialLevelRaw",
    24: "pitchEgAttackTimeRaw",
    25: "pitchEgReleaseTimeRaw",
    26: "pitchEgReleaseLevelRaw",
    27: "velocityLimitLow",
    28: "velocityLimitHigh",
    29: "ampEgSustainLevelRaw",
    30: "lfoSpeedRaw",
    31: "lfoWave",
    32: "lfoAmplitudeDepthRaw",
    33: "lfoPitchDepthRaw",
    34: "lfoFilterDepthRaw",
    35: "filterEgAttackRaw",
    36: "filterEgDecayRaw",
    37: "filterEgSustainRaw",
    38: "filterEgReleaseRaw",
    39: "pitchEgAttackLevelRaw",
    40: "pitchEgDecayTimeRaw",
}
SELECTOR_OFFSETS = {0, 1, 2}
NON_PARAMETER_OFFSETS = {0, 1, 2, 22}
LAYER_BYTES = 41


class VariationAuditError(ValueError):
    pass


def analyze_parameter_variation(
    factory: dict[tuple[int, int, int], dict[str, Any]],
    archive_rows: dict[tuple[int, int, int], list[dict[str, Any]]],
) -> dict[str, Any]:
    selector_results = []
    offset_variation = Counter()
    total_rows = unique_payloads_total = multi_variant_selectors = 0
    exact_rows = exact_selectors = 0
    by_bank: dict[int, dict[str, int]] = {}
    source_kind_totals = Counter()

    for key in sorted(factory):
        reference = factory[key]
        reference_payload = reference.get("payload")
        if not isinstance(reference_payload, bytes) or len(reference_payload) != LAYER_BYTES:
            raise VariationAuditError(f"factory selector {key}: invalid reference payload")

        rows = archive_rows.get(key, [])
        payloads: dict[bytes, list[dict[str, Any]]] = defaultdict(list)
        for row in rows:
            payload = row.get("payload")
            if not isinstance(payload, bytes) or len(payload) != LAYER_BYTES:
                raise VariationAuditError(f"selector {key}: archive row has invalid 41-byte payload")
            payload_key = (payload[0], payload[1], payload[2] + 1)
            if payload_key != key:
                raise VariationAuditError(
                    f"selector {key}: archive payload selector is {payload_key}"
                )
            if payload[22] == 0:
                raise VariationAuditError(f"selector {key}: inactive layer supplied to active-layer audit")
            payloads[payload].append(row)
            source_kind_totals[str(row.get("source_kind", "unknown"))] += 1

        total_rows += len(rows)
        unique_payloads_total += len(payloads)
        if len(payloads) > 1:
            multi_variant_selectors += 1

        matches = [row for row in rows if row["payload"] == reference_payload]
        exact_rows += len(matches)
        exact_selectors += int(bool(matches))

        bank = key[1]
        bank_stats = by_bank.setdefault(
            bank,
            {
                "factory_selectors": 0,
                "selectors_with_archive_examples": 0,
                "archive_layer_rows": 0,
                "selectors_with_multiple_payload_variants": 0,
                "exact_factory_payload_rows": 0,
            },
        )
        bank_stats["factory_selectors"] += 1
        bank_stats["selectors_with_archive_examples"] += int(bool(rows))
        bank_stats["archive_layer_rows"] += len(rows)
        bank_stats["selectors_with_multiple_payload_variants"] += int(len(payloads) > 1)
        bank_stats["exact_factory_payload_rows"] += len(matches)

        varying_fields = []
        for offset in range(LAYER_BYTES):
            if offset in NON_PARAMETER_OFFSETS or not rows:
                continue
            counts = Counter(row["payload"][offset] for row in rows)
            if len(counts) <= 1:
                continue
            offset_variation[offset] += 1
            factory_value = reference_payload[offset]
            varying_fields.append({
                "offset": f"0x{offset:02X}",
                "parameter": PARAMETER_NAMES[offset],
                "distinct_values": len(counts),
                "archive_rows_matching_factory_value": counts.get(factory_value, 0),
                "factory_value": f"0x{factory_value:02X}",
                "value_counts": {
                    f"0x{value:02X}": count
                    for value, count in sorted(counts.items())
                },
            })

        variants = []
        for payload, variant_rows in sorted(
            payloads.items(), key=lambda pair: hashlib.sha256(pair[0]).hexdigest()
        ):
            variants.append({
                "sha256": hashlib.sha256(payload).hexdigest(),
                "occurrences": len(variant_rows),
                "factory_payload_match": payload == reference_payload,
                "source_kinds": dict(Counter(str(row.get("source_kind", "unknown")) for row in variant_rows)),
                "source_files": sorted({
                    str(row.get("bank_file", row.get("source_file", "")))
                    for row in variant_rows
                }),
            })

        selector_results.append({
            "bank_msb": key[0],
            "bank_lsb": key[1],
            "program_number": key[2],
            "factory_reference": {
                "slot": reference.get("slot"),
                "performance_name": reference.get("performance_name"),
                "layer": reference.get("layer"),
                "payload_sha256": hashlib.sha256(reference_payload).hexdigest(),
            },
            "archive_layer_rows": len(rows),
            "unique_41_byte_payloads": len(payloads),
            "payload_varies": len(payloads) > 1,
            "exact_factory_payload_matches": len(matches),
            "varying_parameter_fields": varying_fields,
            "payload_variants": variants,
        })

    varying_summary = [
        {
            "offset": f"0x{offset:02X}",
            "parameter": PARAMETER_NAMES[offset],
            "factory_selector_groups_where_varied": count,
        }
        for offset, count in sorted(
            offset_variation.items(), key=lambda item: (-item[1], item[0])
        )
    ]

    return {
        "format": "CS1X_FACTORY_PRE_LAYER_PARAMETER_VARIATION_V1",
        "evidence_boundary": (
            "Observed byte variation across archived Performance uses of the same PRE selector. "
            "No AWM2 element map, Wave ID or SWP00 conversion curve is inferred."
        ),
        "summary": {
            "factory_pre_selectors": len(factory),
            "factory_selectors_with_archive_examples": sum(
                bool(archive_rows.get(key)) for key in factory
            ),
            "archive_active_layer_rows_for_factory_selectors": total_rows,
            "unique_41_byte_payloads_for_factory_selectors": unique_payloads_total,
            "selectors_with_multiple_payload_variants": multi_variant_selectors,
            "exact_factory_payload_match_rows": exact_rows,
            "selectors_with_exact_factory_payload_match": exact_selectors,
            "source_kind_rows": dict(source_kind_totals),
            "parameter_offsets_varying_within_same_selector": varying_summary,
            "coverage_by_pre_bank_lsb": {
                str(bank): stats for bank, stats in sorted(by_bank.items())
            },
        },
        "factory_selectors": selector_results,
        "interpretation_boundary": [
            "Payload offsets 0x00..0x02 are bank/program selectors and are excluded from parameter variation.",
            "Offset 0x16 (Receive Note/Mute) is excluded because this report includes active layers only.",
            "Variation within one PRE selector shows that Performance layer data can override parameters while retaining the same selected voice.",
            "Constant values are only constant in this supplied archive; they are not proven hardware defaults.",
            "The 41-byte layer block does not contain the PRE voice's hidden AWM2 element-to-Wave-ID directory.",
            "No raw parameter value is converted to SWP00 register units by this audit.",
        ],
    }


def render_markdown(report: dict[str, Any]) -> str:
    s = report["summary"]
    lines = [
        "# CS1x factory PRE layer parameter variation",
        "",
        f"- Factory PRE selectors: **{s['factory_pre_selectors']}**",
        f"- Selectors represented in archive/current snapshots: **{s['factory_selectors_with_archive_examples']}**",
        f"- Active archived layer rows for these selectors: **{s['archive_active_layer_rows_for_factory_selectors']}**",
        f"- Unique 41-byte payloads: **{s['unique_41_byte_payloads_for_factory_selectors']}**",
        f"- Selectors with multiple layer-payload variants: **{s['selectors_with_multiple_payload_variants']}**",
        f"- Byte-identical factory payload rows: **{s['exact_factory_payload_match_rows']} across {s['selectors_with_exact_factory_payload_match']} selectors**",
        "",
        "## Most frequently varying parameters within the same PRE selector",
        "",
        "| Layer offset | Data List parameter | Selectors where it varied |",
        "|---:|---|---:|",
    ]
    for row in s["parameter_offsets_varying_within_same_selector"]:
        lines.append(
            f"| {row['offset']} | {row['parameter']} | {row['factory_selector_groups_where_varied']} |"
        )
    lines.extend([
        "",
        "## Coverage by PRE bank",
        "",
        "| Bank | Factory selectors | With archive examples | Payload variants across groups |",
        "|---|---:|---:|---:|",
    ])
    labels = {0:"PRE00", 1:"PRE01", 2:"PRE02", 3:"PRE03"}
    for bank, stats in sorted(s["coverage_by_pre_bank_lsb"].items(), key=lambda item: int(item[0])):
        lines.append(
            f"| {labels.get(int(bank), f'PRE{int(bank):02d}')} | "
            f"{stats['factory_selectors']} | {stats['selectors_with_archive_examples']} | "
            f"{stats['selectors_with_multiple_payload_variants']} |"
        )
    lines.extend([
        "",
        "## Interpretation boundary",
        "",
        "A field varying within the same PRE bank/program selector is direct evidence that the "
        "Performance layer can override that parameter without selecting a different voice. "
        "The most common changes in this collection are reverb send, chorus send, volume, filter "
        "cutoff and resonance. This does **not** reveal the conversion curve from those values to "
        "SWP00 registers, nor does it expose the underlying AWM2 element/sample map. The original "
        "IC15 host ROM and verified Wave ROM reads are still required for that work.",
        "",
    ])
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--library-zip", required=True, type=pathlib.Path)
    parser.add_argument("--factory-bank", required=True, type=pathlib.Path)
    parser.add_argument("--current-catalog", type=pathlib.Path)
    parser.add_argument("--json-report", required=True, type=pathlib.Path)
    parser.add_argument("--markdown", type=pathlib.Path)
    args = parser.parse_args()
    try:
        factory_bank = args.factory_bank.read_bytes()
        factory = factory_layers(factory_bank)
        archive_rows, _library_summary, _bank_summaries = parse_library_banks(
            args.library_zip, hashlib.sha256(factory_bank).hexdigest()
        )
        current_summary = add_current_catalog(archive_rows, args.current_catalog)
        report = analyze_parameter_variation(factory, archive_rows)
        report["inputs"] = {
            "library_zip_sha256": hashlib.sha256(args.library_zip.read_bytes()).hexdigest(),
            "factory_bank_sha256": hashlib.sha256(factory_bank).hexdigest(),
            "current_catalog_sha256": current_summary.get("catalog_sha256"),
        }
        report["source_summary"] = {
            "library_archive": _library_summary,
            "current_catalog": current_summary,
        }
        args.json_report.parent.mkdir(parents=True, exist_ok=True)
        args.json_report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        if args.markdown:
            args.markdown.parent.mkdir(parents=True, exist_ok=True)
            args.markdown.write_text(render_markdown(report), encoding="utf-8")
        print(json.dumps(report["summary"], indent=2))
        return 0
    except (OSError, zipfile.BadZipFile, json.JSONDecodeError, KeyError, ValueError, AuditError, VariationAuditError) as exc:
        print(f"CS1x PRE layer parameter variation audit failed: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
