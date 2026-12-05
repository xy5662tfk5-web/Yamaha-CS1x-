#!/usr/bin/env python3
"""Validate and export a native Yamaha CS1x Current Performance SysEx dump.

The exporter preserves every raw packet and all 41-byte Layer payloads. It
extracts the documented selector, key-range and velocity-range fields, but it
does not invent AWM2 element counts, Wave IDs, sample offsets or root pitches.
"""
from __future__ import annotations

import argparse
import csv
import hashlib
import json
import pathlib
import zlib
from typing import Any


class CurrentPerformanceError(ValueError):
    """Raised when a dump is not a structurally valid CS1x current snapshot."""


def split_sysex_stream(raw: bytes) -> tuple[list[dict[str, Any]], int]:
    """Split concatenated F0..F7 messages and count bytes outside SysEx."""
    messages: list[dict[str, Any]] = []
    outside_bytes = 0
    cursor = 0
    while cursor < len(raw):
        start = raw.find(b"\xF0", cursor)
        if start < 0:
            outside_bytes += len(raw) - cursor
            break
        outside_bytes += start - cursor
        end = raw.find(b"\xF7", start + 1)
        if end < 0:
            raise CurrentPerformanceError(
                f"unterminated SysEx message beginning at byte offset {start}"
            )
        packet = raw[start:end + 1]
        messages.append({
            "stream_offset": start,
            "raw": packet,
            "raw_hex": packet.hex().upper(),
        })
        cursor = end + 1
    return messages, outside_bytes


def _packet_fields(packet: bytes, index: int) -> dict[str, Any]:
    if len(packet) < 11:
        raise CurrentPerformanceError(f"packet {index + 1}: shorter than minimum 11 bytes")
    if packet[0] != 0xF0 or packet[-1] != 0xF7:
        raise CurrentPerformanceError(f"packet {index + 1}: invalid SysEx delimiters")
    if packet[1] != 0x43 or packet[3] != 0x4B:
        raise CurrentPerformanceError(f"packet {index + 1}: not Yamaha CS1x model 0x4B")
    data_count = packet[5]
    if len(packet) != 11 + data_count:
        raise CurrentPerformanceError(
            f"packet {index + 1}: byte count says {data_count} data bytes, "
            f"but packet length is {len(packet)}"
        )
    data = packet[9:9 + data_count]
    non_7bit = [offset + 9 for offset, value in enumerate(data) if value > 0x7F]
    if non_7bit:
        raise CurrentPerformanceError(
            f"packet {index + 1}: non-7-bit data at packet offsets {non_7bit[:8]}"
        )
    checksum_valid = (sum(packet[5:-1]) & 0x7F) == 0
    return {
        "index": index + 1,
        "device_byte": packet[2],
        "command": packet[5],
        "address": [packet[6], packet[7], packet[8]],
        "data_count": data_count,
        "data_hex": data.hex().upper(),
        "checksum_byte": packet[-2],
        "checksum_valid": checksum_valid,
        "raw_hex": packet.hex().upper(),
        "_data": data,
    }


def _classify_current_performance(
    fields: list[dict[str, Any]],
) -> tuple[dict[str, Any], dict[int, dict[str, Any]], dict[str, Any]]:
    if len(fields) != 7:
        raise CurrentPerformanceError(
            f"expected exactly 7 CS1x packets for Current Performance; got {len(fields)}"
        )

    common: dict[str, Any] = {}
    layers: dict[int, dict[str, Any]] = {}
    for packet in fields:
        command = packet["command"]
        address = packet["address"]
        data_count = packet["data_count"]
        key = (command, tuple(address), data_count)

        if key == (0x2E, (0x60, 0x00, 0x00), 0x2E):
            role = "common_header"
        elif key in (
            (0x15, (0x60, 0x00, 0x30), 0x17),
            (0x17, (0x60, 0x00, 0x30), 0x17),
        ):
            role = "common_effects"
        elif key == (0x09, (0x60, 0x00, 0x50), 0x09):
            role = "common_controls"
        elif command == 0x29 and address[0] == 0x60 and address[2] == 0x00 \
                and address[1] in (1, 2, 3, 4) and data_count == 0x29:
            layer_index = address[1]
            if layer_index in layers:
                raise CurrentPerformanceError(f"duplicate Layer {layer_index} packet")
            packet["role"] = f"layer_{layer_index}"
            layers[layer_index] = packet
            continue
        else:
            raise CurrentPerformanceError(
                f"packet {packet['index']}: unexpected CS1x command/address/count "
                f"{command:02X}/{address[0]:02X} {address[1]:02X} {address[2]:02X}/"
                f"{data_count:02X}"
            )

        if role in common:
            raise CurrentPerformanceError(f"duplicate {role} packet")
        packet["role"] = role
        common[role] = packet

    required_common = {"common_header", "common_effects", "common_controls"}
    missing = sorted(required_common - common.keys())
    missing_layers = sorted(set((1, 2, 3, 4)) - layers.keys())
    if missing or missing_layers:
        raise CurrentPerformanceError(
            f"missing common blocks {missing}; missing layer blocks {missing_layers}"
        )

    header = common["common_header"]["_data"]
    effects = common["common_effects"]["_data"]
    controls = common["common_controls"]["_data"]
    if len(header) != 0x2E or len(effects) != 0x17 or len(controls) != 0x09:
        raise CurrentPerformanceError("Current Performance common payload sizes are invalid")

    return common, layers, {
        "name_raw_hex": header[:8].hex().upper(),
        "name": header[:8].decode("ascii", errors="replace").rstrip(" \x00"),
        "category_raw": header[8],
        "volume_raw": header[9],
        "header_payload_hex": header.hex().upper(),
        "effects_payload_hex": effects.hex().upper(),
        "controls_payload_hex": controls.hex().upper(),
    }


LAYER_FIELDS = (
    "voice_bank_msb",
    "voice_bank_lsb",
    "program_change_zero_based",
    "play_mode_raw",
    "note_shift_raw",
    "detune_raw_0",
    "detune_raw_1",
    "volume_raw",
    "velocity_sensitivity_depth_raw",
    "velocity_sensitivity_offset_raw",
    "pan_raw",
    "key_low",
    "key_high",
    "chorus_send_raw",
    "reverb_send_raw",
    "variation_send_raw",
    "lfo_key_sync_raw",
    "filter_cutoff_raw",
    "filter_resonance_raw",
    "amp_eg_attack_raw",
    "amp_eg_decay_raw",
    "amp_eg_release_raw",
    "receive_note_mute_raw",
    "pitch_eg_initial_level_raw",
    "pitch_eg_attack_time_raw",
    "pitch_eg_release_time_raw",
    "pitch_eg_release_level_raw",
    "velocity_low",
    "velocity_high",
    "amp_eg_sustain_level_raw",
    "lfo_speed_raw",
    "lfo_wave_raw",
    "lfo_amplitude_depth_raw",
    "lfo_pitch_depth_raw",
    "lfo_filter_depth_raw",
    "filter_eg_attack_raw",
    "filter_eg_decay_raw",
    "filter_eg_sustain_raw",
    "filter_eg_release_raw",
    "pitch_eg_attack_level_raw",
    "pitch_eg_decay_time_raw",
)


def _decode_layer(index: int, packet: dict[str, Any]) -> dict[str, Any]:
    data = packet["_data"]
    if len(data) != len(LAYER_FIELDS):
        raise CurrentPerformanceError(
            f"Layer {index}: expected 41 bytes, got {len(data)}"
        )
    values = dict(zip(LAYER_FIELDS, data))
    values.update({
        "layer": index,
        "enabled": data[22] != 0,
        "program_number_data_list_1_based": data[2] + 1,
        "note_shift_semitones": data[4] - 0x40,
        "key_range_valid": data[11] <= data[12],
        "velocity_range_valid": data[27] <= data[28],
        "raw_payload_hex": data.hex().upper(),
        "packet_raw_hex": packet["raw_hex"],
        "packet_stream_offset": packet["stream_offset"],
    })
    warnings = []
    if not values["key_range_valid"]:
        warnings.append("key_low_exceeds_key_high")
    if not values["velocity_range_valid"]:
        warnings.append("velocity_low_exceeds_velocity_high")
    if values["program_change_zero_based"] > 127:
        warnings.append("program_change_out_of_range")
    values["warnings"] = warnings
    return values


def parse_current_performance(
    raw: bytes,
    *,
    source_file: str,
    label: str | None = None,
    require_valid_checksums: bool = True,
) -> dict[str, Any]:
    messages, outside_bytes = split_sysex_stream(raw)
    fields = [_packet_fields(item["raw"], i) for i, item in enumerate(messages)]
    for field, message in zip(fields, messages):
        field["stream_offset"] = message["stream_offset"]
    if require_valid_checksums:
        failures = [item["index"] for item in fields if not item["checksum_valid"]]
        if failures:
            raise CurrentPerformanceError(
                "invalid CS1x checksum in packet(s): " +
                ", ".join(str(index) for index in failures)
            )

    common, layers, decoded_common = _classify_current_performance(fields)
    decoded_layers = [
        _decode_layer(index, layers[index])
        for index in (1, 2, 3, 4)
    ]
    warnings = []
    if outside_bytes:
        warnings.append(f"{outside_bytes} byte(s) outside F0..F7 SysEx messages were ignored")
    for layer in decoded_layers:
        warnings.extend(f"Layer {layer['layer']}: {item}" for item in layer["warnings"])

    return {
        "format": "CS1X_CURRENT_PERFORMANCE_CAPTURE_V1",
        "source": {
            "file": source_file,
            "byte_size": len(raw),
            "crc32": f"{zlib.crc32(raw) & 0xFFFFFFFF:08X}",
            "sha1": hashlib.sha1(raw).hexdigest().upper(),
            "sha256": hashlib.sha256(raw).hexdigest().upper(),
            "label": label,
            "outside_sysex_bytes_ignored": outside_bytes,
        },
        "capture": {
            "address_page": "0x60",
            "current_edit_buffer": True,
            "packet_count": len(fields),
            "all_checksums_valid": all(item["checksum_valid"] for item in fields),
            "decoded_name": decoded_common["name"],
            "name_raw_hex": decoded_common["name_raw_hex"],
            "warnings": warnings,
            "common": decoded_common,
        },
        "layers": decoded_layers,
        "packets": [
            {key: value for key, value in item.items() if key != "_data"}
            for item in fields
        ],
        "evidence_boundary": {
            "recovers": [
                "Current Performance name/category/volume bytes",
                "four raw Layer payloads",
                "Bank MSB/LSB and Program selectors",
                "Layer enabled/mute flag",
                "key and velocity limits",
                "documented Performance layer controls",
            ],
            "does_not_recover": [
                "AWM2 element counts not published by the CS1x Data List",
                "Wave IDs or physical sample ROM offsets",
                "sample format/loop address/root pitch",
                "native SWP00 0x20..0x2F register profiles",
            ],
            "raw_source_modified": False,
            "raw_packets_embedded_in_report": True,
        },
    }


def write_layers_csv(path: pathlib.Path, layers: list[dict[str, Any]]) -> None:
    columns = [
        "layer", "enabled", "voice_bank_msb", "voice_bank_lsb",
        "program_change_zero_based", "program_number_data_list_1_based",
        "key_low", "key_high", "velocity_low", "velocity_high",
        "note_shift_raw", "note_shift_semitones", "volume_raw",
        "pan_raw", "chorus_send_raw", "reverb_send_raw", "variation_send_raw",
        "raw_payload_hex",
    ]
    with path.open("w", newline="", encoding="utf-8") as output:
        writer = csv.DictWriter(output, fieldnames=columns, extrasaction="ignore")
        writer.writeheader()
        writer.writerows(layers)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=pathlib.Path, help="raw .syx Current Performance reply")
    parser.add_argument("--label", help="optional human label, e.g. factory PRE Performance name")
    parser.add_argument("--json-report", type=pathlib.Path, help="write full JSON report")
    parser.add_argument("--layers-csv", type=pathlib.Path, help="write a compact four-layer CSV")
    parser.add_argument(
        "--allow-invalid-checksums", action="store_true",
        help="export damaged captures for diagnosis; report invalid packet checksums",
    )
    args = parser.parse_args()

    if not args.input.is_file():
        parser.error(f"not a readable file: {args.input}")
    try:
        raw = args.input.read_bytes()
        if not raw:
            parser.error("input dump is empty")
        output_paths = [p.resolve() for p in (args.json_report, args.layers_csv) if p is not None]
        if args.input.resolve() in output_paths:
            parser.error("an output file must not overwrite the input SysEx dump")
        if len(set(output_paths)) != len(output_paths):
            parser.error("--json-report and --layers-csv must use different paths")
        for path in (args.json_report, args.layers_csv):
            if path is not None and not path.parent.is_dir():
                parser.error(f"output directory does not exist: {path.parent}")
        report = parse_current_performance(
            raw,
            source_file=args.input.name,
            label=args.label,
            require_valid_checksums=not args.allow_invalid_checksums,
        )
        if args.json_report is not None:
            args.json_report.write_text(
                json.dumps(report, indent=2, sort_keys=True) + "\n",
                encoding="utf-8",
            )
        if args.layers_csv is not None:
            write_layers_csv(args.layers_csv, report["layers"])
    except (OSError, CurrentPerformanceError) as exc:
        parser.error(str(exc))

    print(json.dumps(report, indent=2, sort_keys=True))
    if args.json_report is not None:
        print(f"JSON report: {args.json_report}")
    if args.layers_csv is not None:
        print(f"Layers CSV: {args.layers_csv}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
