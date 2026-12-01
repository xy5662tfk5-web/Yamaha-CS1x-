#!/usr/bin/env python3
"""Summarize 41-byte CS1x Performance layer payloads emitted by cs1x_inspect.

Input may be one text file or a directory containing text inspection reports.
The report preserves raw-byte offsets and value frequencies; it does not infer
additional semantics or convert any value to SWP00 registers.
"""
from __future__ import annotations

import argparse
import json
import pathlib
import re
from collections import Counter
from typing import Iterable

LAYER_BYTES = 0x29
RAW_PATTERN = re.compile(r"raw_layer=([0-9a-fA-F]+)")
FIELD_NAMES = (
    "voiceBankMsb", "voiceBankLsb", "voiceNumberRaw", "playModeRaw",
    "noteShiftRaw", "detuneHighRaw", "detuneLowRaw", "volume",
    "velocitySensitivityDepth", "velocitySensitivityOffsetRaw", "panRaw",
    "noteLimitLow", "noteLimitHigh", "chorusSend", "reverbSend",
    "variationSend", "lfoKeySync", "filterCutoffRaw", "filterResonanceRaw",
    "ampEgAttackRaw", "ampEgDecayRaw", "ampEgReleaseRaw",
    "receiveNoteMuteRaw", "pitchEgInitialLevelRaw", "pitchEgAttackTimeRaw",
    "pitchEgReleaseTimeRaw", "pitchEgReleaseLevelRaw", "velocityLimitLow",
    "velocityLimitHigh", "ampEgSustainLevelRaw", "lfoSpeedRaw", "lfoWave",
    "lfoAmplitudeDepthRaw", "lfoPitchDepthRaw", "lfoFilterDepthRaw",
    "filterEgAttackRaw", "filterEgDecayRaw", "filterEgSustainRaw",
    "filterEgReleaseRaw", "pitchEgAttackLevelRaw", "pitchEgDecayTimeRaw",
)


def input_files(path: pathlib.Path) -> list[pathlib.Path]:
    if path.is_file():
        return [path]
    if path.is_dir():
        return sorted(p for p in path.rglob("*.txt") if p.is_file())
    raise FileNotFoundError(f"Inspection input does not exist: {path}")


def summarize_texts(named_texts: Iterable[tuple[str, str]]) -> dict[str, object]:
    offsets = [Counter() for _ in range(LAYER_BYTES)]
    payload_counts: Counter[str] = Counter()
    total = 0
    sources: list[dict[str, object]] = []

    for name, text in named_texts:
        source_rows = 0
        for match in RAW_PATTERN.finditer(text):
            encoded = match.group(1)
            if len(encoded) != LAYER_BYTES * 2:
                raise ValueError(
                    f"{name}: raw_layer payload has {len(encoded) // 2} bytes; "
                    f"expected {LAYER_BYTES}"
                )
            try:
                payload = bytes.fromhex(encoded)
            except ValueError as exc:
                raise ValueError(f"{name}: invalid raw_layer hex payload") from exc
            if len(payload) != LAYER_BYTES:
                raise ValueError(f"{name}: decoded raw_layer length is not {LAYER_BYTES}")
            total += 1
            source_rows += 1
            payload_counts[encoded.lower()] += 1
            for offset, value in enumerate(payload):
                offsets[offset][value] += 1
        sources.append({"file": name, "layer_rows": source_rows})

    if total == 0:
        raise ValueError("No raw_layer=41-byte payloads found in input")

    fields = []
    for offset, counts in enumerate(offsets):
        ordered = sorted(counts.items(), key=lambda item: (-item[1], item[0]))
        fields.append({
            "offset": f"0x{offset:02X}",
            "field": FIELD_NAMES[offset],
            "unique_values": len(counts),
            "values": [
                {"hex": f"0x{value:02X}", "count": count}
                for value, count in ordered
            ],
        })

    return {
        "payload_bytes": LAYER_BYTES,
        "total_layer_rows": total,
        "unique_layer_payloads": len(payload_counts),
        "duplicate_rows": total - len(payload_counts),
        "sources": sources,
        "fields": fields,
        "most_repeated_payloads": [
            {"hex": value, "count": count}
            for value, count in payload_counts.most_common(10)
        ],
    }


def summarize_paths(path: pathlib.Path) -> dict[str, object]:
    files = input_files(path)
    if not files:
        raise ValueError(f"No .txt inspection reports found under {path}")
    named_texts = []
    for file in files:
        try:
            named_texts.append((str(file), file.read_text(encoding="utf-8", errors="replace")))
        except OSError as exc:
            raise OSError(f"Could not read inspection report {file}: {exc}") from exc
    return summarize_texts(named_texts)


def render_markdown(report: dict[str, object], title: str = "CS1x Layer Parameter Distribution") -> str:
    total = int(report["total_layer_rows"])
    unique = int(report["unique_layer_payloads"])
    fields = report["fields"]
    lines = [
        f"# {title}",
        "",
        f"- Layer payload size: **{report['payload_bytes']} bytes**",
        f"- Inspected layer rows: **{total}**",
        f"- Unique full payloads: **{unique}**",
        f"- Repeated rows beyond unique payload count: **{total - unique}**",
        "",
        "This is a frequency summary of the exact raw Data List layer payloads. "
        "Repeated records may come from overlapping individual Performance files "
        "and bank dumps; counts are observations, not independent hardware samples. "
        "No value is converted to a SWP00 register code.",
        "",
        "| Offset | Field | Unique values | Most common values |",
        "|---|---|---:|---|",
    ]
    for field in fields:
        top = field["values"][:8]
        display = ", ".join(f'{item["hex"]}: {item["count"]}' for item in top)
        lines.append(
            f'| {field["offset"]} | {field["field"]} | '
            f'{field["unique_values"]} | {display} |'
        )
    lines.extend(["", "## Input files", ""])
    for item in report["sources"]:
        lines.append(f'- `{item["file"]}`: {item["layer_rows"]} layer rows')
    lines.extend([
        "",
        "## Interpretation boundary",
        "",
        "This table helps identify constant fields, common defaults and populated "
        "parameter ranges in the supplied Performance collection. It does not "
        "establish parameter scaling, temporal behavior, or CPU-side conversion "
        "to SWP00. Those mappings still require firmware traces, controlled "
        "hardware captures or another verified source.",
        "",
    ])
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", required=True, type=pathlib.Path,
                        help="cs1x_inspect text report or directory of .txt reports")
    parser.add_argument("--json", type=pathlib.Path, help="write machine-readable JSON")
    parser.add_argument("--markdown", type=pathlib.Path, help="write a Markdown frequency report")
    args = parser.parse_args()
    try:
        report = summarize_paths(args.input)
    except (OSError, ValueError) as exc:
        parser.error(str(exc))
    rendered = json.dumps(report, indent=2)
    print(rendered)
    if args.json:
        args.json.write_text(rendered + "\n", encoding="utf-8")
    if args.markdown:
        args.markdown.write_text(render_markdown(report), encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
