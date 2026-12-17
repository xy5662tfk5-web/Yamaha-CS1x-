#!/usr/bin/env python3
"""Build a PRE12 → QS300/MU50 Wave1 name-candidate matrix.

This is a conservative research tool. PRE12 assignments are transcribed from
the Yamaha CS1x Data List. QS300 waveform_labels come from a community voice
workbook, joined to the verified QS300/MU50 AWM2 descriptor directory. A
normalized text match is only a Wave1 listening/search candidate; it is not
proof that the PCM bytes are the same. A non-match is NOT evidence of IC21.
"""
from __future__ import annotations
import argparse
import json
import pathlib
import re
from collections import defaultdict


class MatrixError(ValueError):
    pass


def normalize_label(value: str) -> str:
    return re.sub(r"[^a-z0-9]+", "", value.casefold())


def _index_catalog(catalog: dict) -> dict:
    if catalog.get("schema") != "qs300_voice_catalog_v1":
        raise MatrixError("QS300 voice catalogue has an unexpected schema")
    index = defaultdict(lambda: {"wave_numbers": set(), "voices": set()})
    for voice in catalog.get("voices", []):
        labels = voice.get("waveform_labels", [])
        for element in voice.get("elements", []):
            slot = int(element["element"]) - 1
            label = labels[slot] if 0 <= slot < len(labels) else None
            if not label:
                continue
            key = normalize_label(str(label))
            if not key:
                continue
            entry = index[key]
            entry["wave_numbers"].add(int(element["wave_number"]))
            entry["voices"].add(str(voice.get("name", "")))
    return index


def _index_descriptors(crosswalk: dict) -> dict:
    if crosswalk.get("schema") != "qs300_voice_wave_crosswalk_v1":
        raise MatrixError("QS300 Wave crosswalk has an unexpected schema")
    result = defaultdict(dict)
    for element in crosswalk.get("elements", []):
        wave = int(element["wave_number"])
        for overlap in element.get("descriptor_overlaps", []):
            descriptor = int(overlap["descriptor_index"])
            value = {
                "descriptor_index": descriptor,
                "key_low": int(overlap["key_low"]),
                "key_high": int(overlap["key_high"]),
                "sample_control_byte": int(overlap["sample_control_byte"]),
                "terminal_range_flag": bool(overlap["terminal_range_flag"]),
            }
            result[wave][descriptor] = value
    return result


def _wave1_candidates(label: str, catalog_index: dict, descriptor_index: dict) -> dict:
    key = normalize_label(label)
    entry = catalog_index.get(key)
    if not entry:
        return {
            "status": "no_exact_wave1_label_match",
            "match_kind": None,
            "wave_numbers": [],
            "voices": [],
            "descriptor_zones": [],
        }
    waves = sorted(entry["wave_numbers"])
    zones = []
    for wave in waves:
        for descriptor in sorted(descriptor_index.get(wave, {}).values(),
                                 key=lambda x: x["descriptor_index"]):
            zones.append({"wave_number": wave, **descriptor})
    return {
        "status": "wave1_name_candidate",
        "match_kind": "normalized_exact_label_only",
        "wave_numbers": waves,
        "voices": sorted(x for x in entry["voices"] if x),
        "descriptor_zones": zones,
    }


def build_matrix(pre12: dict, catalog: dict, crosswalk: dict) -> dict:
    if pre12.get("schema") != "yamaha_cs1x_pre12_drum_assignments_v1":
        raise MatrixError("PRE12 assignment table has an unexpected schema")
    source_rows = pre12.get("rows", [])
    if len(source_rows) != 84:
        raise MatrixError(f"PRE12 table must contain 84 note rows; found {len(source_rows)}")
    notes = [int(row["midi_note"]) for row in source_rows]
    if notes != list(range(13, 97)):
        raise MatrixError("PRE12 note rows must be complete, ordered notes 13..96")

    kits = [str(x["name"]) for x in pre12.get("source", {}).get("programs", [])]
    if len(kits) != 6 or len(set(kits)) != 6:
        raise MatrixError("PRE12 source must define six unique kit programs")
    catalog_index = _index_catalog(catalog)
    descriptor_index = _index_descriptors(crosswalk)

    exact_candidates = {}
    def candidate(label: str) -> dict:
        if label not in exact_candidates:
            exact_candidates[label] = _wave1_candidates(label, catalog_index, descriptor_index)
        return exact_candidates[label]

    output_rows = []
    counts = {"same_as_capital_cells": 0, "no_assignment_cells": 0,
              "named_cells": 0, "wave1_name_candidate_cells": 0,
              "no_exact_wave1_label_match_cells": 0}
    unique_named = set()
    for row in source_rows:
        capital = str(row["capital"])
        assignments = {}
        for kit in kits:
            cell = row["assignments"][kit]
            kind = cell.get("kind")
            if kind == "same_as_capital":
                counts["same_as_capital_cells"] += 1
                inherited = candidate(capital)
                assignments[kit] = {
                    "kind": "same_as_capital",
                    "resolves_to_capital_name": capital,
                    "wave1_search": inherited,
                }
            elif kind == "no_assignment":
                counts["no_assignment_cells"] += 1
                assignments[kit] = {"kind": "no_assignment"}
            elif kind == "named":
                name = str(cell.get("name", "")).strip()
                if not name:
                    raise MatrixError(f"Empty named PRE12 cell at MIDI note {row['midi_note']} / {kit}")
                counts["named_cells"] += 1
                unique_named.add(name)
                search = candidate(name)
                if search["status"] == "wave1_name_candidate":
                    counts["wave1_name_candidate_cells"] += 1
                else:
                    counts["no_exact_wave1_label_match_cells"] += 1
                assignments[kit] = {"kind": "named", "name": name, "wave1_search": search}
            else:
                raise MatrixError(f"Unknown PRE12 cell kind {kind!r} at note {row['midi_note']} / {kit}")
        output_rows.append({
            "midi_note": int(row["midi_note"]),
            "note_name": row["note_name"],
            "octave": int(row["octave"]),
            "capital": capital,
            "assignments": assignments,
        })

    # Deduplicate name-level results so the report can be inspected without
    # having to scan all repeated note/kit cells.
    label_candidates = []
    for label in sorted(unique_named, key=lambda x: (normalize_label(x), x.casefold())):
        label_candidates.append({"pre12_label": label, **candidate(label)})

    return {
        "schema": "cs1x_pre12_wave1_candidate_matrix_v1",
        "status": "PRE12 assignment matrix joined to QS300/MU50 Wave1 label candidates",
        "provenance": {
            "pre12_assignments": pre12["source"],
            "qs300_voice_catalog": catalog.get("source", {}),
            "qs300_voice_catalog_status": catalog.get("status"),
            "qs300_wave_crosswalk_status": crosswalk.get("status"),
        },
        "evidence_policy": [
            "PRE12 note/kit assignments are transcribed from the official Yamaha CS1x Data List.",
            "QS300 waveform labels are community-workbook labels, not Yamaha factory Wave IDs.",
            "A normalized exact label match is a Wave1 search/listening candidate only; it is not PCM identity proof.",
            "No exact label match does not imply that the sample resides in IC21.",
            "No IC21 Wave Number, sample address, descriptor or PCM byte is inferred by this report.",
            "The QS300 descriptor directory is a common Wave1 reference; it does not prove physical CS1x IC20 readback.",
        ],
        "summary": {
            "midi_note_count": len(output_rows),
            "kit_program_count": len(kits),
            "unique_pre12_named_labels": len(unique_named),
            **counts,
            "unique_labels_with_wave1_name_candidate": sum(
                1 for label in unique_named
                if candidate(label)["status"] == "wave1_name_candidate"
            ),
            "unique_labels_without_exact_wave1_name_match": sum(
                1 for label in unique_named
                if candidate(label)["status"] != "wave1_name_candidate"
            ),
        },
        "kits": pre12["source"]["programs"],
        "label_candidates": label_candidates,
        "notes": output_rows,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pre12_assignments", type=pathlib.Path)
    parser.add_argument("qs300_voice_catalog", type=pathlib.Path)
    parser.add_argument("qs300_voice_crosswalk", type=pathlib.Path)
    parser.add_argument("--json-out", type=pathlib.Path, required=True)
    args = parser.parse_args()
    try:
        pre12 = json.loads(args.pre12_assignments.read_text(encoding="utf-8"))
        catalog = json.loads(args.qs300_voice_catalog.read_text(encoding="utf-8"))
        crosswalk = json.loads(args.qs300_voice_crosswalk.read_text(encoding="utf-8"))
        report = build_matrix(pre12, catalog, crosswalk)
    except (OSError, json.JSONDecodeError, MatrixError, KeyError, TypeError, ValueError) as exc:
        parser.error(str(exc))
    args.json_out.parent.mkdir(parents=True, exist_ok=True)
    args.json_out.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report["summary"], indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
