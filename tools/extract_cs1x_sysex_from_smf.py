#!/usr/bin/env python3
"""Extract CS1x SysEx events from Standard MIDI Files without changing source bytes.

Checksum repair is opt-in and applies only to Yamaha CS1x model 0x4B packets.
The default extraction path is byte-preserving.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import pathlib
import re
import sys
from typing import Any


class SMFFormatError(ValueError):
    pass


def read_vlq(data: bytes, position: int, limit: int) -> tuple[int, int]:
    value = 0
    for _ in range(4):
        if position >= limit:
            raise SMFFormatError("truncated variable-length quantity")
        byte = data[position]
        position += 1
        value = (value << 7) | (byte & 0x7F)
        if not byte & 0x80:
            return value, position
    raise SMFFormatError("variable-length quantity exceeds four bytes")


def _chunk(data: bytes, position: int) -> tuple[bytes, bytes, int]:
    if position + 8 > len(data):
        raise SMFFormatError("truncated MIDI chunk header")
    kind = data[position:position + 4]
    size = int.from_bytes(data[position + 4:position + 8], "big")
    start = position + 8
    end = start + size
    if end > len(data):
        raise SMFFormatError(f"truncated {kind!r} chunk")
    return kind, data[start:end], end


def parse_smf_sysex(data: bytes) -> dict[str, Any]:
    """Parse SMF tracks and return complete F0...F7 messages with track/tick."""
    if len(data) < 14 or data[:4] != b"MThd":
        raise SMFFormatError("missing or truncated MThd header")
    header_size = int.from_bytes(data[4:8], "big")
    if header_size < 6 or 8 + header_size > len(data):
        raise SMFFormatError("invalid MThd header length")
    midi_format = int.from_bytes(data[8:10], "big")
    track_count = int.from_bytes(data[10:12], "big")
    division = int.from_bytes(data[12:14], "big")
    if midi_format not in (0, 1, 2):
        raise SMFFormatError(f"unsupported MIDI format {midi_format}")
    if track_count < 1 or (midi_format == 0 and track_count != 1):
        raise SMFFormatError("invalid track count for MIDI format")
    if division == 0 or division & 0x8000:
        raise SMFFormatError("SMPTE time division is not supported by this utility")

    position = 8 + header_size
    messages: list[dict[str, Any]] = []
    escaped_sysex_events = 0
    track_summaries: list[dict[str, int]] = []

    for track_index in range(track_count):
        kind, track, position = _chunk(data, position)
        if kind != b"MTrk":
            raise SMFFormatError(f"expected MTrk chunk, found {kind!r}")
        cursor = 0
        tick = 0
        running_status: int | None = None
        pending: bytearray | None = None
        pending_tick = 0
        track_message_count = 0
        saw_end = False

        while cursor < len(track):
            delta, cursor = read_vlq(track, cursor, len(track))
            tick += delta
            if cursor >= len(track):
                raise SMFFormatError("track ends after delta time")
            first = track[cursor]
            first_data_byte: int | None = None
            if first & 0x80:
                status = first
                cursor += 1
            else:
                if running_status is None:
                    raise SMFFormatError("data byte encountered without running status")
                status = running_status
                first_data_byte = first

            if status == 0xFF:
                running_status = None
                if cursor >= len(track):
                    raise SMFFormatError("truncated meta event")
                meta_type = track[cursor]
                cursor += 1
                length, cursor = read_vlq(track, cursor, len(track))
                end = cursor + length
                if end > len(track):
                    raise SMFFormatError("truncated meta-event payload")
                cursor = end
                if meta_type == 0x2F:
                    saw_end = True
                    if pending is not None:
                        raise SMFFormatError("unterminated SysEx at end of track")
                    if cursor != len(track):
                        raise SMFFormatError("bytes remain after End-of-Track event")
                    break
                continue

            if status in (0xF0, 0xF7):
                running_status = None
                length, cursor = read_vlq(track, cursor, len(track))
                end = cursor + length
                if end > len(track):
                    raise SMFFormatError("truncated SysEx event payload")
                payload = track[cursor:end]
                cursor = end
                if status == 0xF0:
                    if pending is not None:
                        raise SMFFormatError("new F0 event before prior SysEx was terminated")
                    pending = bytearray([0xF0])
                    pending.extend(payload)
                    pending_tick = tick
                elif pending is not None:
                    pending.extend(payload)
                else:
                    escaped_sysex_events += 1
                    continue

                if pending is not None and pending and pending[-1] == 0xF7:
                    raw = bytes(pending)
                    if len(raw) < 2 or raw[0] != 0xF0:
                        raise SMFFormatError("invalid reconstructed SysEx framing")
                    messages.append({
                        "track": track_index,
                        "tick": pending_tick,
                        "raw": raw,
                    })
                    track_message_count += 1
                    pending = None
                continue

            if 0x80 <= status <= 0xEF:
                if first_data_byte is None:
                    running_status = status
                data_length = 1 if (status & 0xF0) in (0xC0, 0xD0) else 2
                if first_data_byte is None:
                    start = cursor
                else:
                    start = cursor
                needed = data_length - (1 if first_data_byte is not None else 0)
                if start + needed > len(track):
                    raise SMFFormatError("truncated channel event")
                event_data = ([first_data_byte] if first_data_byte is not None else [])
                event_data.extend(track[start:start + needed])
                if any(value & 0x80 for value in event_data):
                    raise SMFFormatError("status byte found inside channel event data")
                cursor = start + needed
                continue

            # System-common and real-time events outside SysEx.
            running_status = None
            system_lengths = {0xF1: 1, 0xF2: 2, 0xF3: 1, 0xF6: 0,
                              0xF8: 0, 0xF9: 0, 0xFA: 0, 0xFB: 0,
                              0xFC: 0, 0xFD: 0, 0xFE: 0}
            if status not in system_lengths:
                raise SMFFormatError(f"unsupported system status 0x{status:02X}")
            length = system_lengths[status]
            if cursor + length > len(track):
                raise SMFFormatError("truncated system event")
            if any(value & 0x80 for value in track[cursor:cursor + length]):
                raise SMFFormatError("status byte found inside system event data")
            cursor += length

        if pending is not None:
            raise SMFFormatError("unterminated SysEx at end of track")
        track_summaries.append({
            "track": track_index,
            "sysex_messages": track_message_count,
            "ticks": tick,
            "end_of_track_seen": int(saw_end),
        })

    if position != len(data):
        raise SMFFormatError("trailing data after declared MIDI tracks")
    return {
        "format": midi_format,
        "track_count": track_count,
        "division": division,
        "messages": messages,
        "escaped_sysex_events": escaped_sysex_events,
        "tracks": track_summaries,
    }


def cs1x_checksum_valid(packet: bytes) -> bool:
    return (
        len(packet) >= 12 and packet[0] == 0xF0 and packet[-1] == 0xF7
        and packet[1] == 0x43 and packet[3] == 0x4B
        and (sum(packet[5:-1]) & 0x7F) == 0
    )


def repair_cs1x_checksum(packet: bytes) -> bytes:
    if len(packet) < 12 or packet[0] != 0xF0 or packet[-1] != 0xF7:
        return packet
    if packet[1] != 0x43 or packet[3] != 0x4B:
        return packet
    data = bytearray(packet)
    data[-2] = (-sum(data[5:-2])) & 0x7F
    return bytes(data)


def inspect_seven_packet_groups(messages: list[bytes]) -> list[dict[str, Any]]:
    groups: list[dict[str, Any]] = []
    for offset in range(0, len(messages), 7):
        group = messages[offset:offset + 7]
        if len(group) != 7:
            groups.append({
                "group": offset // 7 + 1,
                "packet_count": len(group),
                "standard_packet_shape": False,
                "reason": "incomplete-seven-packet-group",
            })
            continue
        counts = [packet[5] if len(packet) > 5 else None for packet in group]
        standard = (
            counts[0] == 0x2E and counts[1] in (0x15, 0x17)
            and counts[2] == 0x09 and counts[3:] == [0x29] * 4
        )
        header = next((p for p in group if len(p) >= 17 and p[5] == 0x2E), None)
        slot = header[7] if header is not None and header[6] == 0x70 else None
        name = ""
        if header is not None:
            name = bytes(header[9:17]).decode("ascii", errors="replace").rstrip(" \x00")
        duplicate_09 = (
            len(group[1]) == len(group[2]) and group[1] == group[2]
            and counts[1] == counts[2] == 0x09
        )
        groups.append({
            "group": offset // 7 + 1,
            "slot_index": slot,
            "name": name,
            "packet_count": 7,
            "count_bytes": counts,
            "standard_packet_shape": standard,
            "duplicate_09_identical": duplicate_09,
            "all_checksums_valid": all(cs1x_checksum_valid(p) for p in group),
            "packet_sizes": [len(p) for p in group],
        })
    return groups


def _safe_name(value: str) -> str:
    value = re.sub(r"[^A-Za-z0-9._-]+", "_", value.strip())
    return (value[:48] or "unnamed").strip("._") or "unnamed"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=pathlib.Path, help="source .mid/.midi file")
    parser.add_argument("--output", type=pathlib.Path, required=True,
                        help="write concatenated SysEx stream to this new file")
    parser.add_argument("--manifest-json", type=pathlib.Path,
                        help="write packet and seven-message group diagnostics")
    parser.add_argument("--split-seven-dir", type=pathlib.Path,
                        help="write each consecutive group of seven messages as a .syx file")
    parser.add_argument("--repair-checksums", action="store_true",
                        help="write a derived stream with recalculated CS1x 0x4B checksums")
    args = parser.parse_args()

    try:
        source = args.input.read_bytes()
        parsed = parse_smf_sysex(source)
        messages = [item["raw"] for item in parsed["messages"]]
        written = [repair_cs1x_checksum(p) for p in messages] if args.repair_checksums else messages
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_bytes(b"".join(written))

        groups = inspect_seven_packet_groups(written)
        if args.split_seven_dir:
            args.split_seven_dir.mkdir(parents=True, exist_ok=True)
            for group_index, group in enumerate(groups):
                packet_group = written[group_index * 7:(group_index + 1) * 7]
                label = group.get("name") or f"group_{group_index + 1:03d}"
                slot = group.get("slot_index")
                prefix = f"{slot:03d}_" if isinstance(slot, int) else f"{group_index + 1:03d}_"
                output_name = prefix + _safe_name(label) + ".syx"
                (args.split_seven_dir / output_name).write_bytes(b"".join(packet_group))

        manifest = {
            "format": "CS1X_SMF_SYSEX_EXTRACTION_V1",
            "source": {
                "file": str(args.input),
                "byte_size": len(source),
                "sha256": hashlib.sha256(source).hexdigest(),
            },
            "midi": {
                "format": parsed["format"],
                "tracks": parsed["track_count"],
                "division": parsed["division"],
                "track_summaries": parsed["tracks"],
                "escaped_sysex_events_without_f0": parsed["escaped_sysex_events"],
            },
            "extraction": {
                "message_count": len(messages),
                "output_byte_size": sum(map(len, written)),
                "checksum_repair_requested": args.repair_checksums,
                "checksum_valid_packets": sum(cs1x_checksum_valid(p) for p in written),
                "checksum_invalid_packets": sum(not cs1x_checksum_valid(p) for p in written),
                "seven_packet_group_count": len(groups),
                "standard_packet_shape_groups": sum(g.get("standard_packet_shape", False) for g in groups),
                "nonstandard_or_incomplete_groups": sum(not g.get("standard_packet_shape", False) for g in groups),
            },
            "groups": groups,
            "packets": [
                {
                    "index": index,
                    "track": item["track"],
                    "tick": item["tick"],
                    "byte_size": len(item["raw"]),
                    "command_or_count": item["raw"][5] if len(item["raw"]) > 5 else None,
                    "address": item["raw"][6:9].hex().upper() if len(item["raw"]) >= 9 else "",
                    "checksum_valid": cs1x_checksum_valid(written[index]),
                    "sha256": hashlib.sha256(item["raw"]).hexdigest(),
                }
                for index, item in enumerate(parsed["messages"])
            ],
        }
        if args.manifest_json:
            args.manifest_json.parent.mkdir(parents=True, exist_ok=True)
            args.manifest_json.write_text(json.dumps(manifest, indent=2), encoding="utf-8")

        print(
            f"sysex_messages={len(messages)} "
            f"groups={len(groups)} "
            f"standard_groups={manifest['extraction']['standard_packet_shape_groups']} "
            f"checksum_valid={manifest['extraction']['checksum_valid_packets']} "
            f"checksum_invalid={manifest['extraction']['checksum_invalid_packets']} "
            f"repair_checksums={'yes' if args.repair_checksums else 'no'}"
        )
        return 0
    except (OSError, SMFFormatError, ValueError) as error:
        print(f"extract_cs1x_sysex_from_smf: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
