#!/usr/bin/env python3
"""Join validated QS300 voice elements to the firmware AWM2 directory."""
from __future__ import annotations
import argparse
import json
import pathlib


class CrosswalkError(ValueError):
    pass


def build_crosswalk(catalog: dict, directory: dict) -> dict:
    if catalog.get("schema") != "qs300_voice_catalog_v1":
        raise CrosswalkError("input is not qs300_voice_catalog_v1")
    if directory.get("status") != "QS300 SubCPU AWM2 directory extracted":
        raise CrosswalkError("input is not an extracted QS300 AWM2 directory")
    groups = {int(g["wave_number"]): g for g in directory.get("wave_groups", [])}
    if len(groups) != len(directory.get("wave_groups", [])):
        raise CrosswalkError("duplicate Wave Number group in directory")

    rows, missing_group, no_zone = [], [], []
    overlap_count = 0
    for voice in catalog.get("voices", []):
        for element in voice.get("elements", []):
            wave = int(element["wave_number"])
            group = groups.get(wave)
            if group is None:
                missing_group.append({"voice": voice.get("name"), "element": element.get("element"), "wave_number": wave})
                continue
            overlaps = []
            for descriptor in group.get("descriptors", []):
                low = max(int(element["key_low"]), int(descriptor["key_low"]))
                high = min(int(element["key_high"]), int(descriptor["key_high"]))
                if low <= high:
                    overlaps.append({
                        "descriptor_index": int(descriptor["descriptor_index"]),
                        "key_low": low,
                        "key_high": high,
                        "velocity_low": int(element["velocity_low"]),
                        "velocity_high": int(element["velocity_high"]),
                        "sample_control_byte": int(descriptor["sample_control_byte"]),
                        "terminal_range_flag": bool(descriptor["terminal_range_flag"]),
                    })
            overlap_count += len(overlaps)
            if not overlaps:
                no_zone.append({
                    "voice": voice.get("name"),
                    "element": element.get("element"),
                    "wave_number": wave,
                    "element_key_range": [element["key_low"], element["key_high"]],
                    "group_descriptor_count": group.get("descriptor_count", 0),
                })
            rows.append({
                "voice_name": voice.get("name"),
                "original_bank": voice.get("original_bank"),
                "default_program": voice.get("default_program"),
                "element": int(element["element"]),
                "wave_number": wave,
                "element_key_range": [int(element["key_low"]), int(element["key_high"])],
                "velocity_range": [int(element["velocity_low"]), int(element["velocity_high"])],
                "note_shift_raw": int(element["note_shift_raw"]),
                "detune_raw": int(element["detune_raw"]),
                "address_offset_raw": int(element["address_offset_raw"]),
                "group_first_descriptor": int(group["first_descriptor"]),
                "group_descriptor_count": int(group["descriptor_count"]),
                "descriptor_overlaps": overlaps,
            })

    report = {
        "schema": "qs300_voice_wave_crosswalk_v1",
        "status": "QS300 voice elements joined to firmware sample-descriptor groups",
        "evidence": "QS300 H8 Wave Number lookup + checksum-valid voice SysEx + normalized QS300 firmware directory",
        "summary": {
            "voices": len(catalog.get("voices", [])),
            "active_elements": len(rows) + len(missing_group),
            "wave_numbers": len({r["wave_number"] for r in rows} | {x["wave_number"] for x in missing_group}),
            "elements_with_no_group": len(missing_group),
            "elements_with_no_descriptor_zone": len(no_zone),
            "intersecting_element_descriptor_pairs": overlap_count,
        },
        "missing_wave_groups": missing_group,
        "elements_without_descriptor_zone": no_zone,
        "elements": rows,
    }
    if missing_group or no_zone:
        raise CrosswalkError(
            f"incomplete voice/directory join: {len(missing_group)} missing groups, "
            f"{len(no_zone)} elements without any descriptor zone"
        )
    return report


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("voice_catalog", type=pathlib.Path)
    parser.add_argument("awm2_directory", type=pathlib.Path)
    parser.add_argument("--json-out", type=pathlib.Path, required=True)
    args = parser.parse_args()
    try:
        catalog = json.loads(args.voice_catalog.read_text(encoding="utf-8"))
        directory = json.loads(args.awm2_directory.read_text(encoding="utf-8"))
        result = build_crosswalk(catalog, directory)
    except (OSError, json.JSONDecodeError, CrosswalkError, KeyError, TypeError, ValueError) as exc:
        parser.error(str(exc))
    args.json_out.parent.mkdir(parents=True, exist_ok=True)
    args.json_out.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(result["summary"], indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
