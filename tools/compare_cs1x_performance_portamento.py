#!/usr/bin/env python3
"""Compare two raw CS1x Performance SysEx captures for Portamento storage.

Capture a Performance dump, change exactly one layer's PORTA SWITCH on the
instrument, dump it again, then run this tool. It reports documented Common
Controller offsets 0x57/0x58, all four 41-byte Layer payload changes, and
additional address blocks which could be per-Layer extensions.

This tool does not infer an undocumented field from one capture pair. It
requires complete, checksum-valid CS1x native parameter blocks.
"""
from __future__ import annotations

import argparse
import json
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable

LAYER_FIELDS = {
    0x00: "Voice Bank Number MSB",
    0x01: "Voice Bank Number LSB",
    0x02: "Voice Number",
    0x03: "Play Mode",
    0x04: "Note Shift",
    0x05: "Detune byte 1",
    0x06: "Detune byte 2",
    0x07: "Volume",
    0x08: "Velocity Sense Depth",
    0x09: "Velocity Sens Offset",
    0x0A: "Pan",
    0x0B: "Note Limit Low",
    0x0C: "Note Limit High",
    0x0D: "Chorus Send",
    0x0E: "Reverb Send",
    0x0F: "Variation Send",
    0x10: "LFO Key Sync",
    0x11: "Filter Cutoff Freq.",
    0x12: "Filter Resonance",
    0x13: "Amp EG Attack Time",
    0x14: "Amp EG Decay Time",
    0x15: "Amp EG Release Time",
    0x16: "Receive Note (Mute)",
    0x17: "PitchEG Initial Level",
    0x18: "PitchEG Attack Time",
    0x19: "PitchEG Release Time",
    0x1A: "PitchEG Release Level",
    0x1B: "Velocity Limit Low",
    0x1C: "Velocity Limit High",
    0x1D: "Amp EG Sustain Level",
    0x1E: "LFO Speed",
    0x1F: "LFO Wave",
    0x20: "LFO AMod Depth",
    0x21: "LFO PMod Depth",
    0x22: "LFO FMod Depth",
    0x23: "FilterEG Attack Time",
    0x24: "FilterEG Decay Time",
    0x25: "FilterEG Sustain Level",
    0x26: "FilterEG Release Time",
    0x27: "PitchEG Attack Level",
    0x28: "PitchEG Decay Time",
}

COMMON_CONTROL_FIELDS = {
    0x00: "MW Filter Control",
    0x01: "MW LFO PMod Depth",
    0x02: "MW LFO FMod Depth",
    0x03: "Bend Pitch Control",
    0x04: "FC Filter Control",
    0x05: "Reserved",
    0x06: "FC LFO FMod Depth",
    0x07: "Portamento Switch",
    0x08: "Portamento Time",
}


@dataclass(frozen=True)
class Packet:
    page: int
    middle: int
    low: int
    payload: bytes
    raw: bytes

    @property
    def key(self) -> tuple[int, int, int]:
        return (self.page, self.middle, self.low)

    @property
    def address(self) -> str:
        return f"{self.page:02X} {self.middle:02X} {self.low:02X}"


def split_sysex(data: bytes) -> list[bytes]:
    """Split concatenated .syx data, ignoring bytes outside F0..F7 messages."""
    messages: list[bytes] = []
    cursor = 0
    while cursor < len(data):
        start = data.find(b"\xF0", cursor)
        if start < 0:
            break
        end = data.find(b"\xF7", start + 1)
        if end < 0:
            raise ValueError(f"unterminated SysEx message at file offset 0x{start:X}")
        messages.append(data[start:end + 1])
        cursor = end + 1
    return messages


def parse_packet(raw: bytes, source: str, index: int) -> Packet:
    prefix = f"{source}: SysEx packet #{index}"
    if len(raw) < 11 or raw[0] != 0xF0 or raw[-1] != 0xF7:
        raise ValueError(f"{prefix}: invalid packet framing")
    if raw[1] != 0x43 or raw[3] != 0x4B:
        raise ValueError(f"{prefix}: not a Yamaha CS1x native packet")
    count = (raw[4] << 7) | raw[5]
    if len(raw) != 11 + count:
        raise ValueError(
            f"{prefix}: byte count says {count}, packet length is {len(raw)}"
        )
    checksum_sum = sum(raw[5:-1]) & 0x7F
    if checksum_sum != 0:
        raise ValueError(f"{prefix}: invalid CS1x checksum (sum&0x7F={checksum_sum:02X})")
    if any(value > 0x7F for value in raw[1:-1]):
        raise ValueError(f"{prefix}: non-7-bit data byte inside CS1x packet")
    return Packet(
        page=raw[6],
        middle=raw[7],
        low=raw[8],
        payload=raw[9:9 + count],
        raw=raw,
    )


def load_capture(path: Path) -> dict[tuple[int, int, int], Packet]:
    if not path.is_file():
        raise FileNotFoundError(f"capture not found: {path}")
    raw_data = path.read_bytes()
    messages = split_sysex(raw_data)
    if not messages:
        raise ValueError(f"{path}: no F0..F7 SysEx messages found")
    packets: dict[tuple[int, int, int], Packet] = {}
    for i, raw in enumerate(messages, start=1):
        packet = parse_packet(raw, str(path), i)
        if packet.key in packets:
            raise ValueError(f"{path}: duplicate address block {packet.address}")
        packets[packet.key] = packet
    return packets


def layer_number(packet: Packet, slot: int | None) -> int | None:
    if packet.low != 0x00:
        return None
    if packet.page == 0x60 and packet.middle in (1, 2, 3, 4):
        return packet.middle
    if packet.page in (0x71, 0x72, 0x73, 0x74):
        if slot is None or packet.middle == slot:
            return packet.page - 0x70
    return None


def common_control_key(reference: Packet) -> tuple[int, int, int]:
    if reference.page == 0x60:
        return (0x60, 0x00, 0x50)
    if reference.page == 0x70:
        return (0x70, reference.middle, 0x50)
    raise ValueError("capture uses an unsupported Performance address page")


def classify_capture(packets: dict[tuple[int, int, int], Packet]) -> tuple[int, int]:
    common = [p for p in packets.values() if p.low == 0x50 and
              ((p.page == 0x60 and p.middle == 0x00) or
               (p.page == 0x70))]
    if len(common) != 1:
        raise ValueError("capture must contain exactly one documented Common Controller block")
    control = common[0]
    if len(control.payload) != 0x09:
        raise ValueError(
            f"Common Controller block at {control.address} must contain 9 bytes"
        )
    slot = control.middle if control.page == 0x70 else 0
    page = control.page
    common_middle = slot if page == 0x70 else 0
    expected_effect_size = 0x17 if page == 0x60 else 0x15

    required_blocks = {
        (page, common_middle, 0x00): 0x2E,
        (page, common_middle, 0x30): expected_effect_size,
        (page, common_middle, 0x50): 0x09,
    }
    for layer in range(1, 5):
        layer_key = (
            (0x60, layer, 0x00) if page == 0x60
            else (0x70 + layer, slot, 0x00)
        )
        required_blocks[layer_key] = 0x29

    for key, expected_size in required_blocks.items():
        packet = packets.get(key)
        address = f"{key[0]:02X} {key[1]:02X} {key[2]:02X}"
        if packet is None:
            raise ValueError(f"capture is missing required Performance block {address}")
        if len(packet.payload) != expected_size:
            raise ValueError(
                f"Performance block {address} has {len(packet.payload)} bytes; "
                f"expected {expected_size}"
            )
    return page, slot


def compare_captures(baseline_path: Path, changed_path: Path) -> dict[str, object]:
    baseline = load_capture(baseline_path)
    changed = load_capture(changed_path)
    baseline_page, baseline_slot = classify_capture(baseline)
    changed_page, changed_slot = classify_capture(changed)
    if (baseline_page, baseline_slot) != (changed_page, changed_slot):
        raise ValueError("baseline and changed captures refer to different Performance pages/slots")

    slot = baseline_slot
    all_keys = sorted(set(baseline) | set(changed))
    packet_changes: list[dict[str, object]] = []
    common_switch_change = None
    common_time_change = None
    per_layer_extension_blocks: list[dict[str, object]] = []
    layer_payload_changes: list[dict[str, object]] = []

    for key in all_keys:
        old = baseline.get(key)
        new = changed.get(key)
        if old is None or new is None:
            item = {
                "address": f"{key[0]:02X} {key[1]:02X} {key[2]:02X}",
                "kind": "packet_added" if old is None else "packet_removed",
                "baseline_size": len(old.payload) if old else None,
                "changed_size": len(new.payload) if new else None,
            }
            packet_changes.append(item)
            candidate_layer = (
                (key[0] == 0x60 and key[1] in (1, 2, 3, 4) and key[2] == 0x50) or
                (key[0] in (0x71, 0x72, 0x73, 0x74) and key[2] == 0x50)
            )
            if candidate_layer:
                per_layer_extension_blocks.append({
                    **item,
                    "kind": "per_layer_controller_extension_candidate",
                    "baseline_payload": None if old is None else old.payload.hex(" ").upper(),
                    "changed_payload": None if new is None else new.payload.hex(" ").upper(),
                    "warning": "Not listed in the published CS1x Data List; do not assign semantics from address alone.",
                })
            continue

        if len(old.payload) != len(new.payload):
            packet_changes.append({
                "address": old.address,
                "kind": "payload_size_changed",
                "baseline_size": len(old.payload),
                "changed_size": len(new.payload),
            })

        changes = []
        is_common_control = (
            old.low == 0x50 and (
                (old.page == 0x60 and old.middle == 0x00) or
                old.page == 0x70
            )
        )
        is_per_layer_control_candidate = (
            old.low == 0x50 and (
                (old.page == 0x60 and old.middle in (1, 2, 3, 4)) or
                (old.page in (0x71, 0x72, 0x73, 0x74) and old.middle == slot)
            )
        )
        max_len = max(len(old.payload), len(new.payload))
        for offset in range(max_len):
            a = old.payload[offset] if offset < len(old.payload) else None
            b = new.payload[offset] if offset < len(new.payload) else None
            if a == b:
                continue

            layer = layer_number(old, slot)
            if is_common_control and offset < len(COMMON_CONTROL_FIELDS):
                field = COMMON_CONTROL_FIELDS[offset]
            elif is_per_layer_control_candidate:
                field = "UNDOCUMENTED per-Layer controller byte"
            elif layer is not None and offset in LAYER_FIELDS:
                field = LAYER_FIELDS[offset]
            else:
                field = "UNDOCUMENTED / unmapped"

            change = {
                "payload_offset": f"0x{offset:02X}",
                "baseline": None if a is None else f"0x{a:02X}",
                "changed": None if b is None else f"0x{b:02X}",
                "field": field,
            }
            changes.append(change)

            if is_common_control and offset == 0x07:
                common_switch_change = change | {"address": old.address}
            if is_common_control and offset == 0x08:
                common_time_change = change | {"address": old.address}

        if changes:
            packet_changes.append({
                "address": old.address,
                "kind": "payload_changed",
                "changes": changes,
            })
            layer = layer_number(old, slot)
            if layer is not None:
                layer_payload_changes.append({
                    "layer": layer,
                    "address": old.address,
                    "changes": changes,
                })
            if is_per_layer_control_candidate:
                per_layer_extension_blocks.append({
                    "address": old.address,
                    "kind": "per_layer_controller_extension_candidate",
                    "baseline_payload": old.payload.hex(" ").upper(),
                    "changed_payload": new.payload.hex(" ").upper(),
                    "changed_offsets": [change["payload_offset"] for change in changes],
                    "warning": "Not listed in the published CS1x Data List; do not assign semantics from address alone.",
                })

    layer_blocks = [
        p for p in baseline.values() if layer_number(p, slot) is not None
    ]
    expected_layer_count = 4
    summary: list[str] = []
    if common_switch_change:
        summary.append("The documented Common Controller Portamento Switch byte (offset 0x07) changed.")
    if common_time_change:
        summary.append("The documented Common Controller Portamento Time byte (offset 0x08) changed.")
    if layer_payload_changes:
        summary.append("One or more documented Layer payloads changed; the changed bytes are listed by layer and Data List field.")
    if per_layer_extension_blocks:
        summary.append("A non-standard per-Layer controller-block address was present or changed; this is only a candidate extension, not a confirmed Yamaha field.")
    if not summary:
        summary.append("No Portamento-related or Layer payload differences were detected in this capture pair.")

    if common_switch_change and not layer_payload_changes and not per_layer_extension_blocks:
        conclusion = "only_documented_common_switch_changed"
    elif per_layer_extension_blocks:
        conclusion = "undocumented_per_layer_extension_candidate"
    elif layer_payload_changes:
        conclusion = "layer_payload_changed_but_portamento_semantics_unproven"
    else:
        conclusion = "no_layer_switch_mapping_resolved"

    return {
        "baseline": str(baseline_path),
        "changed": str(changed_path),
        "performance_address_page": f"0x{baseline_page:02X}",
        "user_performance_slot": slot if baseline_page == 0x70 else None,
        "baseline_packet_count": len(baseline),
        "changed_packet_count": len(changed),
        "baseline_documented_layer_blocks": len(layer_blocks),
        "expected_layer_blocks": expected_layer_count,
        "common_portamento_switch_change": common_switch_change,
        "common_portamento_time_change": common_time_change,
        "layer_payload_changes": layer_payload_changes,
        "per_layer_controller_extension_candidates": per_layer_extension_blocks,
        "all_packet_changes": packet_changes,
        "conclusion": conclusion,
        "summary": summary,
        "caution": (
            "A single pair of dumps only reports observed byte/address differences. "
            "A layer-byte difference is not Portamento evidence unless the only "
            "instrument action between captures was changing that layer's Porta "
            "Switch. Unknown address blocks must be captured repeatedly and "
            "correlated with controlled edits before being assigned semantics."
        ),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path, help="baseline CS1x Performance .syx capture")
    parser.add_argument("changed", type=Path, help="capture after changing one layer's PORTA SWITCH")
    parser.add_argument("--json", type=Path, help="optional JSON report output path")
    args = parser.parse_args()

    try:
        report = compare_captures(args.baseline, args.changed)
    except (OSError, ValueError) as exc:
        parser.error(str(exc))

    rendered = json.dumps(report, indent=2)
    print(rendered)
    if args.json:
        args.json.write_text(rendered + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
