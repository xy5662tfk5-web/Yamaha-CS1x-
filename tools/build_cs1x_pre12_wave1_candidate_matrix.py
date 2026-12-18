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


# Curated *family* associations. These deliberately map broad PRE12 terms to
# a short list of QS300 community labels for audition/search only. They never
# imply byte identity, a Yamaha Wave ID, or IC21 residency.
FAMILY_RULES = (
    {
        "family": "kick",
        "pattern": r"^(?:bassdrum|bdana|bdhiphop[0-9]*|bdjungle[0-9]*|t[89]kik[0-9]*n?)$",
        "candidate_labels": ["Kick 1", "Kick 3", "Kick 4", "GranCassa", "Thump"],
    },
    {
        "family": "snare",
        "pattern": r"^(?:snare[a-z0-9]*|sd(?:jungle|hiphop|elect)[0-9]*|t[89]sn[0-9]*|78sn)$",
        "candidate_labels": ["Snare 1", "Snare 5", "SideStick"],
    },
    {
        "family": "hi_hat",
        "pattern": r"^(?:hh[0-9a-z]*|t[89]hh[0-9a-z]*|78hh[a-z]*)$",
        "candidate_labels": ["Cymbal 1", "Cymbal 3", "Cymbal 4", "LoopCymbal", "WindChime"],
    },
    {
        "family": "cymbal",
        "pattern": r"^(?:crash[a-z0-9]*|ride[a-z0-9]*|cymbal[a-z0-9]*|t[89](?:crash|ride|cymbal)[a-z0-9]*)$",
        "candidate_labels": ["Cymbal 1", "Cymbal 3", "Cymbal 4", "LoopCymbal", "WindChime"],
    },
    {
        "family": "auxiliary_percussion",
        "pattern": r"^(?:agogo[a-z0-9]*|pc[a-z0-9]*|tamb[a-z0-9]*|marracas[a-z0-9]*|cowbell[a-z0-9]*|guiro[a-z0-9]*|clap[a-z0-9]*|clave[a-z0-9]*|conga[a-z0-9]*|woodblock[a-z0-9]*|castanet[a-z0-9]*|shaker[a-z0-9]*|triangle[a-z0-9]*|timbale[a-z0-9]*|sambawhistle[a-z0-9]*|cuica[a-z0-9]*|jinglebell[a-z0-9]*|belltree[a-z0-9]*|vibraslap[a-z0-9]*|surdo[a-z0-9]*|metronome[a-z0-9]*|seqclick[a-z0-9]*|brush[a-z0-9]*|78(?:tamb|marracas|cowbell|guiro|metal))$",
        "candidate_labels": ["Agogo", "Castanet", "WoodBlock", "Triangle", "TinkleBell", "TubularBell", "Vibes", "Marimba", "Kalimba", "Timpani", "Taiko", "Percussive"],
    },
    {
        "family": "percussive_effect",
        "pattern": r"^(?:scr[0-9]*|scratch[a-z0-9]*|hit[a-z0-9]*|click[a-z0-9]*|whipslap[a-z0-9]*|fingersnap[a-z0-9]*)$",
        "candidate_labels": ["Noise", "Applause", "Finger", "Scream", "Percussive", "Castanet"],
    },
)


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


def _family_rule(label: str) -> dict | None:
    normalized = normalize_label(label)
    for rule in FAMILY_RULES:
        if re.fullmatch(rule["pattern"], normalized):
            return rule
    return None


def _family_wave1_candidates(label: str, catalog_index: dict,
                             descriptor_index: dict) -> dict:
    rule = _family_rule(label)
    if rule is None:
        return {
            "status": "no_curated_family_rule",
            "family": None,
            "candidate_waveform_labels": [],
        }
    matches = []
    for candidate_label in rule["candidate_labels"]:
        result = _wave1_candidates(candidate_label, catalog_index, descriptor_index)
        if result["status"] == "wave1_name_candidate":
            matches.append({
                "catalog_label": candidate_label,
                "wave_numbers": result["wave_numbers"],
                "voices": result["voices"],
                "descriptor_zones": result["descriptor_zones"],
            })
    return {
        "status": "family_only_unverified" if matches else "family_rule_without_wave1_catalog_hit",
        "family": rule["family"],
        "match_kind": "curated_semantic_family_only",
        "candidate_waveform_labels": matches,
    }


def _search_bundle(label: str, catalog_index: dict,
                   descriptor_index: dict) -> dict:
    return {
        "exact_name": _wave1_candidates(label, catalog_index, descriptor_index),
        "family_only": _family_wave1_candidates(label, catalog_index, descriptor_index),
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

    search_cache = {}
    def candidate(label: str) -> dict:
        if label not in search_cache:
            search_cache[label] = _search_bundle(label, catalog_index, descriptor_index)
        return search_cache[label]

    output_rows = []
    counts = {
        "same_as_capital_cells": 0,
        "no_assignment_cells": 0,
        "named_cells": 0,
        "exact_wave1_name_candidate_cells": 0,
        "family_only_candidate_cells": 0,
        "no_exact_wave1_label_match_cells": 0,
    }
    unique_named = set()
    unique_capital = set()
    for row in source_rows:
        capital = str(row["capital"])
        unique_capital.add(capital)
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
                if inherited["exact_name"]["status"] == "wave1_name_candidate":
                    counts["exact_wave1_name_candidate_cells"] += 1
                if inherited["family_only"]["status"] == "family_only_unverified":
                    counts["family_only_candidate_cells"] += 1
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
                if search["exact_name"]["status"] == "wave1_name_candidate":
                    counts["exact_wave1_name_candidate_cells"] += 1
                else:
                    counts["no_exact_wave1_label_match_cells"] += 1
                if search["family_only"]["status"] == "family_only_unverified":
                    counts["family_only_candidate_cells"] += 1
                assignments[kit] = {
                    "kind": "named",
                    "name": name,
                    "wave1_search": search,
                }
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
    all_search_labels = unique_named | unique_capital
    for label in sorted(all_search_labels, key=lambda x: (normalize_label(x), x.casefold())):
        contexts = []
        if label in unique_named:
            contexts.append("pre12_named_override")
        if label in unique_capital:
            contexts.append("capital_baseline")
        label_candidates.append({
            "pre12_label": label,
            "source_contexts": contexts,
            **candidate(label),
        })

    return {
        "schema": "cs1x_pre12_wave1_candidate_matrix_v1",
        "status": "PRE12 assignment matrix joined to QS300/MU50 Wave1 exact-name and family-only candidates",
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
            "A curated kick/snare/hat/cymbal/percussion family match is weaker search guidance only, not a sample identity or same-PCM claim.",
            "A missing exact label or family candidate does not imply that a sample resides in IC21.",
            "No IC21 Wave Number, sample address, descriptor or PCM byte is inferred by this report.",
            "The QS300 descriptor directory is a common Wave1 reference; it does not prove physical CS1x IC20 readback.",
        ],
        "summary": {
            "midi_note_count": len(output_rows),
            "kit_program_count": len(kits),
            "unique_pre12_named_labels": len(unique_named),
            "unique_capital_baseline_labels": len(unique_capital),
            **counts,
            "unique_labels_with_exact_wave1_name_candidate": sum(
                1 for label in all_search_labels
                if candidate(label)["exact_name"]["status"] == "wave1_name_candidate"
            ),
            "unique_labels_with_family_only_candidate": sum(
                1 for label in all_search_labels
                if candidate(label)["family_only"]["status"] == "family_only_unverified"
            ),
            "unique_labels_without_exact_wave1_name_match": sum(
                1 for label in all_search_labels
                if candidate(label)["exact_name"]["status"] != "wave1_name_candidate"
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
