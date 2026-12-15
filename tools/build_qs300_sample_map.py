#!/usr/bin/env python3
"""Convert QS300 AWM2 descriptors to the shared SWP00 Awm2SampleRecord PSV.

The input directory JSON is produced by extract_qs300_awm2_tables.py. This
converter verifies the ordered QS300 4-MiB Wave ROM pair, reproduces SWP00
read footprints for all four formats, validates each span against the actual
4-MiB image, and exports metadata only. Evidence remains hypothesis for a
CS1x runtime because CS1x IC20/IC21 bus wiring has not been proven.
"""
from __future__ import annotations
import argparse
import collections
import hashlib
import json
import pathlib
import zipfile
import zlib

WAVE_MEMBERS = ("xq057c0.ic10", "xq058c0.ic11")
WAVE_SIZE = 0x400000
WAVE_CRC32 = 0x4261C0BC
WAVE_SHA1 = "5286b933976f9e3a9ca82523b8d591b616cf9479"
FORMAT_NAMES = ("pcm16", "pcm12", "pcm8", "compressed8")


class SampleBuildError(ValueError):
    pass


def load_wave_rom_pair(path: pathlib.Path) -> tuple[bytes, dict]:
    if not zipfile.is_zipfile(path):
        raise SampleBuildError("QS300 Wave ROM input must be the original qs300.zip archive")
    with zipfile.ZipFile(path) as archive:
        names = {name.rsplit("/", 1)[-1].lower(): name for name in archive.namelist()}
        missing = [name for name in WAVE_MEMBERS if name.lower() not in names]
        if missing:
            raise SampleBuildError("QS300 ZIP is missing Wave ROM member(s): " + ", ".join(missing))
        first = archive.read(names[WAVE_MEMBERS[0].lower()])
        second = archive.read(names[WAVE_MEMBERS[1].lower()])
    if len(first) != 0x200000 or len(second) != 0x200000:
        raise SampleBuildError("Each QS300 Wave ROM member must be exactly 2 MiB")
    raw = first + second
    crc = zlib.crc32(raw) & 0xFFFFFFFF
    sha = hashlib.sha1(raw).hexdigest()
    if len(raw) != WAVE_SIZE or crc != WAVE_CRC32 or sha.lower() != WAVE_SHA1:
        raise SampleBuildError("Ordered QS300 Wave ROM pair does not match the known 4-MiB reference")
    return raw, {
        "members": list(WAVE_MEMBERS),
        "size_bytes": len(raw),
        "crc32": f"{crc:08X}",
        "sha1": sha,
        "sha256": hashlib.sha256(raw).hexdigest(),
    }


def decode_descriptor(raw: bytes) -> dict:
    if len(raw) != 16:
        raise SampleBuildError("QS300 AWM2 sample descriptor must be 16 bytes")
    control = raw[12]
    format_code = control >> 6
    return {
        "attenuation_raw": raw[0],
        "root_key": raw[1],
        "fine_tune_cents": raw[2] - 256 if raw[2] & 0x80 else raw[2],
        "reserved_3": raw[3],
        "attack_samples": int.from_bytes(raw[4:6], "big"),
        "reserved_6": raw[6],
        "loop_samples": int.from_bytes(raw[7:9], "big"),
        "loop_anchor_address": int.from_bytes(raw[9:12], "big"),
        "format_code": format_code,
        "format_name": FORMAT_NAMES[format_code],
        "format_control": control,
        "unknown_13": raw[13],
        "key_low": raw[14],
        "key_high": raw[15] & 0x7F,
        "terminal_range_flag": bool(raw[15] & 0x80),
        "raw_hex": raw.hex(),
        "descriptor_sha256": hashlib.sha256(raw).hexdigest(),
    }


def _pcm12_bounds(first: int, last: int) -> tuple[int, int]:
    def bnd(position: int) -> tuple[int, int]:
        base = (position // 4) * 6
        return ((base, base + 4), (base, base + 6),
                (base + 2, base + 6), (base + 4, base + 8))[position & 3]

    windows = []
    for residue in range(4):
        first_r = first + ((residue - (first & 3)) & 3)
        last_r = last - ((last - residue) & 3)
        if first_r <= last_r:
            windows.append(bnd(first_r))
            if first_r != last_r:
                windows.append(bnd(last_r))
    if not windows:
        windows.append(bnd(first))
    return min(x[0] for x in windows), max(x[1] for x in windows)


def calculate_sample_window(descriptor: dict) -> dict:
    control = descriptor["format_control"]
    format_code = descriptor["format_code"]
    attack = descriptor["attack_samples"]
    loop = descriptor["loop_samples"]
    anchor = descriptor["loop_anchor_address"]
    fraction = (control & 0x3F) if format_code != 3 else 0

    if loop > 0:
        first = -attack if attack else 0
        last = loop - 1 + (1 if fraction else 0)
    elif attack > 0:
        first, last = -attack, -1
    else:
        first = last = 0

    if format_code == 0:
        start_offset, end_offset = first * 2, (last + 2) * 2
    elif format_code == 1:
        start_offset, end_offset = _pcm12_bounds(first, last)
    elif format_code == 2:
        start_offset, end_offset = first, last + 2
    else:
        start_offset = 1 - attack if attack else 1
        end_offset = last + 2

    read_start = anchor + start_offset
    read_end = anchor + end_offset
    data_address = min(anchor, read_start)
    if read_start < 0 or read_end <= data_address:
        raise SampleBuildError("Descriptor computes a negative or empty SWP00 read window")
    encoded_length = read_end - data_address
    return {
        "data_address": data_address,
        "encoded_byte_length": encoded_length,
        "loop_anchor_address": anchor,
        "pre_loop_samples": attack,
        "loop_samples": loop,
        "read_start": read_start,
        "read_end_exclusive": read_end,
    }


def build_sample_map(directory: dict, wave_rom: bytes) -> tuple[str, dict]:
    if directory.get("status") != "QS300 SubCPU AWM2 directory extracted":
        raise SampleBuildError("Input JSON is not a QS300 SubCPU AWM2 directory report")
    if len(wave_rom) != WAVE_SIZE:
        raise SampleBuildError("Wave ROM reference must be exactly 4 MiB")

    lines = [
        "# QS300 SubCPU AWM2 descriptor map; generated metadata only.",
        "# Evidence is hypothesis for CS1x until CS1x physical bus/ROM wiring is verified.",
        "# id|name|dataAddress|encodedByteLength|loopAnchorAddress|preLoopSamples|loopSamples|format|formatControl|evidence|sourceNote",
    ]
    descriptors, invalid, formats = [], [], collections.Counter()
    max_end = 0
    descriptor_seen = set()

    for group in directory.get("wave_groups", []):
        wave_number = int(group["wave_number"])
        for item in group.get("descriptors", []):
            index = int(item["descriptor_index"])
            raw = bytes.fromhex(item["raw_hex"])
            decoded = decode_descriptor(raw)
            window = calculate_sample_window(decoded)
            start = window["data_address"]
            end = start + window["encoded_byte_length"]
            if start < 0 or end > len(wave_rom):
                invalid.append({
                    "descriptor_index": index,
                    "wave_number": wave_number,
                    "status": "outside_wave_rom",
                    "data_address": start,
                    "end_exclusive": end,
                })
                continue
            if index in descriptor_seen:
                raise SampleBuildError(f"duplicate descriptor index {index}")
            descriptor_seen.add(index)
            formats[decoded["format_name"]] += 1
            max_end = max(max_end, end)
            sid = f"qs300-sample-{index:04d}"
            note = (
                f"QS300 xq056e0.ic09 descriptor {index}, Wave Number {wave_number}; "
                "QS300 Wave ROM pair xq057c0.ic10+xq058c0.ic11; "
                "descriptor sample span validated; hypothesis for CS1x bus"
            )
            lines.append("|".join([
                sid,
                f"QS300 WN{wave_number:03d} descriptor {index:04d}",
                f"0x{start:06X}",
                f"0x{window['encoded_byte_length']:X}",
                f"0x{window['loop_anchor_address']:06X}",
                str(window["pre_loop_samples"]),
                str(window["loop_samples"]),
                decoded["format_name"],
                f"0x{decoded['format_control']:02X}",
                "hypothesis",
                note,
            ]))
            descriptors.append({
                "descriptor_index": index,
                "wave_number": wave_number,
                **decoded,
                **window,
                "sample_id": sid,
            })

    expected = int(directory["rom_addresses"]["descriptor_count"])
    if len(descriptor_seen) + len(invalid) != expected:
        raise SampleBuildError(
            f"processed {len(descriptor_seen) + len(invalid)} descriptors, expected {expected}"
        )
    report = {
        "schema": "qs300_swp00_sample_map_v1",
        "status": "QS300 sample descriptors decoded and read-footprint validated",
        "wave_rom": {
            "size_bytes": len(wave_rom),
            "crc32": f"{zlib.crc32(wave_rom) & 0xFFFFFFFF:08X}",
            "sha1": hashlib.sha1(wave_rom).hexdigest(),
            "sha256": hashlib.sha256(wave_rom).hexdigest(),
        },
        "summary": {
            "descriptor_count": len(descriptor_seen),
            "invalid_span_count": len(invalid),
            "format_counts": dict(formats),
            "maximum_sample_end_exclusive": max_end,
            "wave_rom_size": len(wave_rom),
        },
        "invalid_spans": invalid,
        "descriptors": descriptors,
    }
    if invalid:
        raise SampleBuildError(f"{len(invalid)} descriptor sample windows exceed the 4-MiB Wave ROM")
    return "\n".join(lines) + "\n", report


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory_json", type=pathlib.Path)
    parser.add_argument("qs300_zip", type=pathlib.Path)
    parser.add_argument("--samples-psv", type=pathlib.Path, required=True)
    parser.add_argument("--json-out", type=pathlib.Path, required=True)
    args = parser.parse_args()
    try:
        directory = json.loads(args.directory_json.read_text(encoding="utf-8"))
        wave_rom, wave_meta = load_wave_rom_pair(args.qs300_zip)
        psv, report = build_sample_map(directory, wave_rom)
    except (OSError, zipfile.BadZipFile, json.JSONDecodeError, SampleBuildError) as exc:
        parser.error(str(exc))
    report["wave_rom_source"] = wave_meta
    args.samples_psv.parent.mkdir(parents=True, exist_ok=True)
    args.json_out.parent.mkdir(parents=True, exist_ok=True)
    args.samples_psv.write_text(psv, encoding="utf-8")
    args.json_out.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report["summary"], indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
