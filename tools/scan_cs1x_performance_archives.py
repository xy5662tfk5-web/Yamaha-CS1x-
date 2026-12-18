#!/usr/bin/env python3
"""Find Yamaha CS1x Performance SysEx records in files and ZIP archives.

Unlike a raw F0..F7 byte search, Standard MIDI Files are parsed as SMF tracks
so SysEx event lengths, F7 continuations, and track boundaries are respected.
Only structurally valid CS1x 0x4B bulk-dump packets are used as evidence.
"""
from __future__ import annotations

import argparse
import io
import json
import pathlib
import sys
import zipfile
from typing import Any, Iterator

try:
    from tools.extract_cs1x_sysex_from_smf import (
        SMFFormatError,
        cs1x_checksum_valid,
        parse_smf_sysex,
    )
except ImportError:  # direct execution as: python tools/scan_cs1x_performance_archives.py
    from extract_cs1x_sysex_from_smf import (
        SMFFormatError,
        cs1x_checksum_valid,
        parse_smf_sysex,
    )


# Yamaha CS1x Data List, Preset Performance List, entries P001-P010.
# Names are stored as eight ASCII bytes in the 0x2E Common header.
FACTORY_PRESET_NAMES = {
    1: "um Trax1",
    2: "Sin*Arp",
    3: "Kirmes",
    4: "Classic",
    5: "Sequenza",
    6: "RytField",
    7: "B-Luvva",
    8: "Obie Seq",
    9: "Strobe",
    10: "Fly",
}
FACTORY_NAME_TO_NUMBER = {
    name.rstrip().casefold(): number
    for number, name in FACTORY_PRESET_NAMES.items()
}

SUPPORTED_SUFFIXES = {".mid", ".midi", ".syx", ".sx", ".bin", ".bank"}
MAX_FILE_BYTES = 128 * 1024 * 1024
MAX_ARCHIVE_MEMBER_BYTES = 64 * 1024 * 1024
MAX_NESTED_ARCHIVES = 3


def extract_raw_sysex_messages(data: bytes) -> list[bytes]:
    """Extract contiguous F0...F7 messages from raw .syx/.bin streams."""
    messages: list[bytes] = []
    cursor = 0
    while True:
        start = data.find(b"\xF0", cursor)
        if start < 0:
            break
        end = data.find(b"\xF7", start + 1)
        if end < 0:
            break
        messages.append(data[start:end + 1])
        cursor = end + 1
    return messages


def parse_cs1x_bulk_packet(message: bytes) -> dict[str, Any] | None:
    """Return packet metadata only for a well-framed CS1x 0x4B bulk dump."""
    if len(message) < 12 or message[0] != 0xF0 or message[-1] != 0xF7:
        return None
    if message[1] != 0x43 or message[3] != 0x4B or message[4] != 0x00:
        return None
    if message[2] > 0x0F:
        return None

    count = message[5]
    if len(message) != 11 + count:
        return None
    if any(value > 0x7F for value in message[1:-1]):
        return None

    page, middle, low = message[6:9]
    return {
        "count": count,
        "page": page,
        "middle": middle,
        "low": low,
        "checksum_valid": cs1x_checksum_valid(message),
        "address": f"{page:02X} {middle:02X} {low:02X}",
    }


def inspect_sysex_messages(
    label: str,
    messages: list[bytes],
    source_kind: str,
) -> dict[str, Any] | None:
    packet_count = 0
    valid_checksum_packets = 0
    common_records: list[dict[str, Any]] = []

    for packet_index, message in enumerate(messages):
        packet = parse_cs1x_bulk_packet(message)
        if packet is None:
            continue
        packet_count += 1
        valid_checksum_packets += int(packet["checksum_valid"])

        # Common Performance header: 0x2E bytes at xx 00 00.
        if packet["count"] != 0x2E or packet["low"] != 0x00:
            continue
        if packet["page"] not in (0x60, 0x70) or packet["middle"] != 0x00 and packet["page"] == 0x60:
            continue
        if len(message) < 17:
            continue

        raw_name = message[9:17]
        name = raw_name.decode("ascii", errors="replace").rstrip(" \x00")
        preset_number = FACTORY_NAME_TO_NUMBER.get(name.casefold())
        common_records.append({
            "packet_index": packet_index,
            "page": packet["page"],
            "slot": packet["middle"] if packet["page"] == 0x70 else None,
            "name": name,
            "raw_name_hex": raw_name.hex().upper(),
            "checksum_valid": packet["checksum_valid"],
            "factory_preset_number": preset_number,
        })

    if packet_count == 0:
        return None

    signature_matches = [
        record for record in common_records
        if record["factory_preset_number"] is not None and record["checksum_valid"]
    ]
    return {
        "source": label,
        "source_kind": source_kind,
        "sysex_message_count": len(messages),
        "valid_cs1x_bulk_packet_count": packet_count,
        "checksum_valid_cs1x_packet_count": valid_checksum_packets,
        "checksum_invalid_cs1x_packet_count": packet_count - valid_checksum_packets,
        "common_header_count": len(common_records),
        "factory_signature_matches": signature_matches,
        "common_records": common_records,
    }


def inspect_blob(label: str, data: bytes, suffix: str) -> dict[str, Any] | None:
    """Inspect one file/archive member; parse SMF rather than scanning its bytes."""
    suffix = suffix.lower()
    if data.startswith(b"MThd") or suffix in {".mid", ".midi"}:
        if not data.startswith(b"MThd"):
            return None
        try:
            parsed = parse_smf_sysex(data)
        except (SMFFormatError, ValueError) as error:
            return {
                "source": label,
                "source_kind": "smf",
                "error": str(error),
                "sysex_message_count": 0,
                "valid_cs1x_bulk_packet_count": 0,
                "checksum_valid_cs1x_packet_count": 0,
                "checksum_invalid_cs1x_packet_count": 0,
                "common_header_count": 0,
                "factory_signature_matches": [],
                "common_records": [],
            }
        result = inspect_sysex_messages(label, [item["raw"] for item in parsed["messages"]], "smf")
        if result is not None:
            result["midi_format"] = parsed["format"]
            result["midi_tracks"] = parsed["track_count"]
            result["midi_division"] = parsed["division"]
            result["escaped_sysex_events"] = parsed["escaped_sysex_events"]
        return result

    if suffix in SUPPORTED_SUFFIXES or data.startswith(b"\xF0"):
        messages = extract_raw_sysex_messages(data)
        return inspect_sysex_messages(label, messages, "raw-sysex-or-binary")
    return None


def scan_archive_bytes(
    label: str,
    data: bytes,
    depth: int = 0,
) -> Iterator[dict[str, Any]]:
    if depth > MAX_NESTED_ARCHIVES:
        return
    try:
        with zipfile.ZipFile(io.BytesIO(data), "r") as archive:
            for info in archive.infolist():
                if info.is_dir() or info.file_size > MAX_ARCHIVE_MEMBER_BYTES:
                    continue
                member = archive.read(info)
                member_label = f"{label} -> {info.filename}"
                if info.filename.lower().endswith(".zip") or member.startswith(b"PK\x03\x04"):
                    yield from scan_archive_bytes(member_label, member, depth + 1)
                    continue
                suffix = pathlib.PurePosixPath(info.filename).suffix.lower()
                if suffix in SUPPORTED_SUFFIXES or member.startswith(b"MThd"):
                    result = inspect_blob(member_label, member, suffix)
                    if result is not None:
                        yield result
    except (zipfile.BadZipFile, OSError, RuntimeError):
        return


def scan_path(path: pathlib.Path) -> Iterator[dict[str, Any]]:
    try:
        size = path.stat().st_size
        if size > MAX_FILE_BYTES:
            print(f"[skip] {path}: {size} bytes exceeds safety limit", file=sys.stderr)
            return
        data = path.read_bytes()
    except OSError as error:
        print(f"[read-error] {path}: {error}", file=sys.stderr)
        return

    if path.suffix.lower() == ".zip" or data.startswith(b"PK\x03\x04"):
        yield from scan_archive_bytes(str(path), data)
        return

    result = inspect_blob(str(path), data, path.suffix.lower())
    if result is not None:
        yield result


def walk_target(target: pathlib.Path) -> Iterator[dict[str, Any]]:
    if target.is_file():
        yield from scan_path(target)
        return
    if not target.is_dir():
        print(f"[error] target does not exist: {target}", file=sys.stderr)
        return

    for path in sorted(target.rglob("*")):
        if path.is_file() and (
            path.suffix.lower() in SUPPORTED_SUFFIXES
            or path.suffix.lower() == ".zip"
        ):
            yield from scan_path(path)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("target", nargs="?", type=pathlib.Path, default=pathlib.Path("."))
    parser.add_argument("--min-common", type=int, default=8,
                        help="print candidates with at least this many Common headers (default: 8)")
    parser.add_argument("--show-all", action="store_true",
                        help="print every file containing at least one structurally valid CS1x bulk packet")
    parser.add_argument("--json-report", type=pathlib.Path,
                        help="write a JSON report containing all inspected CS1x candidates")
    args = parser.parse_args()

    findings = list(walk_target(args.target))
    shown = 0
    for item in findings:
        if item.get("error"):
            continue
        matches = item["factory_signature_matches"]
        if not args.show_all and item["common_header_count"] < args.min_common and not matches:
            continue
        shown += 1
        print(f"\n[CS1x candidate] {item['source']}")
        print(
            f"  SysEx={item['sysex_message_count']} "
            f"CS1x_bulk={item['valid_cs1x_bulk_packet_count']} "
            f"checksum_ok={item['checksum_valid_cs1x_packet_count']} "
            f"checksum_bad={item['checksum_invalid_cs1x_packet_count']} "
            f"Common={item['common_header_count']}"
        )
        if matches:
            matched = ", ".join(
                f"P{record['factory_preset_number']:03d}={record['name']}"
                for record in matches
            )
            print(f"  Verified-name matches (packet checksum valid): {matched}")
        if item["common_records"]:
            preview = item["common_records"][:10]
            print("  Names: " + " | ".join(
                f"{record['slot'] if record['slot'] is not None else 'Current'}:{record['name']}"
                for record in preview
            ))

    if args.json_report:
        args.json_report.parent.mkdir(parents=True, exist_ok=True)
        args.json_report.write_text(
            json.dumps({
                "format": "CS1X_PERFORMANCE_ARCHIVE_SCAN_V1",
                "target": str(args.target),
                "files_with_cs1x_packets": findings,
                "candidate_count_printed": shown,
                "factory_signature_reference": FACTORY_PRESET_NAMES,
                "notes": [
                    "A matching preset name is a search lead, not proof that a file is the factory bank.",
                    "Only structurally valid CS1x 0x4B bulk packets are counted.",
                    "Checksum-invalid packets are reported but never counted as factory-name matches.",
                    "Wave ROM/sample bytes are not identified by this scanner.",
                ],
            }, indent=2),
            encoding="utf-8",
        )

    print(f"\nScan complete: {len(findings)} files/members with CS1x packets; {shown} candidate(s) printed.")
    if not shown:
        print("No matching Performance bank candidate found.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
