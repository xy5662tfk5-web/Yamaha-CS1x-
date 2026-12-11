#!/usr/bin/env python3
"""Compare two native CS1x seven-packet Performance SysEx snapshots."""
from __future__ import annotations

import argparse
import hashlib
import json
import pathlib
import sys
from dataclasses import dataclass

BANK_BYTES = 40_576
BANK_RECORD_BYTES = 317
PACKET_DATA_COUNTS = {
    (0x2E, 0x15, 0x09, 0x29, 0x29, 0x29, 0x29): "preset-bank-record",
    (0x2E, 0x17, 0x09, 0x29, 0x29, 0x29, 0x29): "edit-buffer-snapshot",
}
PACKET_NAMES = (
    "common-1", "common-2", "common-effects",
    "layer-1", "layer-2", "layer-3", "layer-4",
)


class SnapshotError(ValueError):
    pass


@dataclass(frozen=True)
class PerformanceSnapshot:
    source: str
    source_sha256: str
    source_size: int
    selected_bank_slot: int | None
    record_size: int
    framing: str
    performance_name: str
    packets: tuple[bytes, ...]


def split_sysex_stream(data: bytes) -> list[bytes]:
    if not data:
        raise SnapshotError("input is empty")
    packets: list[bytes] = []
    cursor = 0
    while cursor < len(data):
        if data[cursor] != 0xF0:
            raise SnapshotError(
                f"unexpected byte 0x{data[cursor]:02X} at stream offset 0x{cursor:X}; expected F0"
            )
        end = data.find(b"\xF7", cursor + 1)
        if end < 0:
            raise SnapshotError(f"unterminated SysEx packet at stream offset 0x{cursor:X}")
        packets.append(data[cursor:end + 1])
        cursor = end + 1
    return packets


def validate_packet(packet: bytes, index: int) -> None:
    label = PACKET_NAMES[index] if index < len(PACKET_NAMES) else f"packet-{index+1}"
    if len(packet) < 11 or packet[0] != 0xF0 or packet[-1] != 0xF7:
        raise SnapshotError(f"{label}: invalid SysEx framing")
    if packet[1] != 0x43 or packet[3] != 0x4B:
        raise SnapshotError(f"{label}: expected Yamaha CS1x manufacturer/model header")
    if packet[5] != len(packet) - 11:
        raise SnapshotError(
            f"{label}: data-count byte says {packet[5]}, packet contains {len(packet)-11} data bytes"
        )
    if ((sum(packet[5:-2]) + packet[-2]) & 0x7F) != 0:
        raise SnapshotError(f"{label}: Yamaha 7-bit checksum is invalid")


def _record_from_bytes(
    data: bytes, source: str, source_size: int, source_sha256: str,
    selected_bank_slot: int | None
) -> PerformanceSnapshot:
    packets = split_sysex_stream(data)
    if len(packets) != 7:
        raise SnapshotError(f"expected seven Performance packets, received {len(packets)}")
    for index, packet in enumerate(packets):
        validate_packet(packet, index)

    signature = tuple(packet[5] for packet in packets)
    framing = PACKET_DATA_COUNTS.get(signature)
    if framing is None:
        pretty = ", ".join(f"0x{x:02X}" for x in signature)
        raise SnapshotError(f"unsupported seven-packet data-count signature: {pretty}")
    if any(len(packet[9:-2]) != 41 for packet in packets[3:]):
        raise SnapshotError("each layer packet must contain exactly 41 data bytes")

    try:
        name = packets[0][9:17].decode("ascii").strip(" \x00")
    except UnicodeDecodeError as exc:
        raise SnapshotError("Performance name field is not ASCII") from exc

    return PerformanceSnapshot(
        source=source, source_sha256=source_sha256, source_size=source_size,
        selected_bank_slot=selected_bank_slot, record_size=len(data),
        framing=framing, performance_name=name, packets=tuple(packets),
    )


def load_snapshot(path: pathlib.Path, slot: int | None = None) -> PerformanceSnapshot:
    raw = path.read_bytes()
    digest = hashlib.sha256(raw).hexdigest()
    selected_slot: int | None = None
    if len(raw) == BANK_BYTES:
        if slot is None:
            raise SnapshotError(
                "input is a 128-slot bank; pass --slot with a one-based slot number"
            )
        if not 1 <= slot <= 128:
            raise SnapshotError("--slot must be from 1 through 128")
        start = (slot - 1) * BANK_RECORD_BYTES
        record = raw[start:start + BANK_RECORD_BYTES]
        selected_slot = slot
    else:
        if slot is not None:
            raise SnapshotError("--slot is only valid for a 40,576-byte bank")
        if len(raw) not in (317, 319):
            raise SnapshotError(
                f"expected a 317/319-byte Performance snapshot or 40,576-byte bank, got {len(raw)}"
            )
        record = raw
    return _record_from_bytes(record, str(path), len(raw), digest, selected_slot)


def _selector(packet: bytes, layer_index: int) -> dict:
    payload = packet[9:-2]
    return {
        "layer": layer_index + 1,
        "bank_msb": payload[0],
        "bank_lsb": payload[1],
        "program_change": payload[2],
        "program_number": payload[2] + 1,
        "receive_note_enabled": payload[22] != 0,
    }


def _metadata(snapshot: PerformanceSnapshot) -> dict:
    return {
        "source": snapshot.source,
        "source_size_bytes": snapshot.source_size,
        "source_sha256": snapshot.source_sha256,
        "selected_bank_slot": snapshot.selected_bank_slot,
        "record_size_bytes": snapshot.record_size,
        "framing": snapshot.framing,
        "performance_name": snapshot.performance_name,
        "packet_data_counts": [packet[5] for packet in snapshot.packets],
        "packet_addresses": [
            {"page":packet[6], "slot":packet[7], "offset":packet[8]}
            for packet in snapshot.packets
        ],
        "layer_voice_selectors": [
            _selector(packet, index)
            for index, packet in enumerate(snapshot.packets[3:])
        ],
    }


def compare_snapshots(before: PerformanceSnapshot, after: PerformanceSnapshot) -> dict:
    changed_bytes: list[dict] = []
    packet_summaries: list[dict] = []
    before_offset = 0
    after_offset = 0
    for index, (left, right) in enumerate(zip(before.packets, after.packets)):
        left_payload = left[9:-2]
        right_payload = right[9:-2]
        packet_changes = 0
        for payload_offset in range(min(len(left_payload), len(right_payload))):
            old, new = left_payload[payload_offset], right_payload[payload_offset]
            if old == new:
                continue
            packet_changes += 1
            changed_bytes.append({
                "packet_index":index,
                "packet_name":PACKET_NAMES[index],
                "payload_offset":payload_offset,
                "before":f"0x{old:02X}",
                "after":f"0x{new:02X}",
                "record_offset_before":before_offset + 9 + payload_offset,
                "record_offset_after":after_offset + 9 + payload_offset,
            })
        packet_summaries.append({
            "packet_index":index,
            "packet_name":PACKET_NAMES[index],
            "before_data_bytes":len(left_payload),
            "after_data_bytes":len(right_payload),
            "changed_payload_bytes":packet_changes,
            "payload_length_changed":len(left_payload) != len(right_payload),
        })
        before_offset += len(left)
        after_offset += len(right)

    selector_changes = []
    for layer_index in range(4):
        left = _selector(before.packets[layer_index + 3], layer_index)
        right = _selector(after.packets[layer_index + 3], layer_index)
        fields = [
            key for key in ("bank_msb", "bank_lsb", "program_change", "receive_note_enabled")
            if left[key] != right[key]
        ]
        if fields:
            selector_changes.append({
                "layer":layer_index + 1,
                "changed_fields":fields,
                "before":left,
                "after":right,
            })

    return {
        "status":"compared",
        "before":_metadata(before),
        "after":_metadata(after),
        "performance_name_changed":before.performance_name != after.performance_name,
        "changed_payload_byte_count":len(changed_bytes),
        "changed_packet_count":sum(p["changed_payload_bytes"] > 0 for p in packet_summaries),
        "packet_summaries":packet_summaries,
        "layer_selector_changes":selector_changes,
        "changed_bytes":changed_bytes,
        "interpretation_note":(
            "Only framing, checksums, the Performance name, layer bank/program selectors "
            "and Receive Note enable are interpreted. Other byte changes remain raw offsets."
        ),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--before", type=pathlib.Path, required=True)
    parser.add_argument("--after", type=pathlib.Path, required=True)
    parser.add_argument("--slot", type=int,
                        help="one-based slot when comparing full 128-slot banks")
    parser.add_argument("--json-out", type=pathlib.Path)
    args = parser.parse_args()
    try:
        before = load_snapshot(args.before, args.slot)
        after = load_snapshot(args.after, args.slot)
        rendered = json.dumps(compare_snapshots(before, after), indent=2,
                               ensure_ascii=False) + "\n"
        if args.json_out:
            args.json_out.parent.mkdir(parents=True, exist_ok=True)
            args.json_out.write_text(rendered, encoding="utf-8")
        print(rendered, end="")
        return 0
    except (OSError, SnapshotError) as exc:
        print(f"CS1x Performance dump comparison failed: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
