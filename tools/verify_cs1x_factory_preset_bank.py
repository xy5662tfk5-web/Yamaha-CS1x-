#!/usr/bin/env python3
"""Verify the recovered 128-slot Yamaha CS1x factory Preset bank."""
from __future__ import annotations
import argparse
import csv
import hashlib
import json
import pathlib
import re
import sys

BANK_SIZE = 40576
BANK_SHA256 = "ebbe08e7ad5efac5bead4e9179e033cfd3df7502eecb352c031c8f00b0b96600"
RECORD_SIZE = 317
PACKET_LENGTHS = (57, 32, 20, 52, 52, 52, 52)
PACKET_COUNTS = (0x2E, 0x15, 0x09, 0x29, 0x29, 0x29, 0x29)
PACKET_ADDRESSES = (0x70, 0x70, 0x70, 0x71, 0x72, 0x73, 0x74)
PACKET_LOW = (0x00, 0x30, 0x50, 0x00, 0x00, 0x00, 0x00)

class BankError(ValueError):
    pass

def split_record(record: bytes, slot: int) -> list[bytes]:
    if len(record) != RECORD_SIZE:
        raise BankError(f"slot {slot+1}: expected {RECORD_SIZE} bytes")
    packets, cursor = [], 0
    for index, length in enumerate(PACKET_LENGTHS):
        packet = record[cursor:cursor+length]
        cursor += length
        if len(packet) != length or packet[0] != 0xF0 or packet[-1] != 0xF7:
            raise BankError(f"slot {slot+1} packet {index+1}: invalid framing/length")
        if packet[5] != PACKET_COUNTS[index]:
            raise BankError(f"slot {slot+1} packet {index+1}: unexpected data count")
        if packet[6] != PACKET_ADDRESSES[index] or packet[7] != slot or packet[8] != PACKET_LOW[index]:
            raise BankError(f"slot {slot+1} packet {index+1}: wrong SysEx address")
        if ((sum(packet[5:-2]) + packet[-2]) & 0x7F) != 0:
            raise BankError(f"slot {slot+1} packet {index+1}: invalid Yamaha checksum")
        packets.append(packet)
    if cursor != len(record):
        raise BankError(f"slot {slot+1}: packet boundaries did not consume record")
    return packets

def parse_layer_voice_selectors(packets: list[bytes]) -> list[dict]:
    if len(packets) != 7:
        raise BankError(f"expected seven packets, received {len(packets)}")
    selectors = []
    for layer_index, packet in enumerate(packets[3:]):
        payload = packet[9:-2]
        if len(payload) != 41:
            raise BankError(f"layer {layer_index+1}: expected 41 payload bytes")
        selectors.append({
            "layer_index":layer_index,
            "enabled":payload[22] != 0,
            "bank_msb":payload[0],
            "bank_lsb":payload[1],
            "program_change":payload[2],
            "program_number":payload[2] + 1,
        })
    return selectors

def layer_voice_map_summary(entries: list[dict]) -> dict:
    active = [
        (entry, selector)
        for entry in entries
        for selector in entry["layer_voice_selectors"]
        if selector["enabled"]
    ]
    bank_counts = {}
    for _, selector in active:
        key=str(selector["bank_lsb"])
        bank_counts[key]=bank_counts.get(key,0)+1
    program_mismatches = [
        {"slot":entry["slot"],"layer_index":selector["layer_index"],
         "program_change":selector["program_change"]}
        for entry,selector in active
        if selector["program_change"] != entry["slot"] - 1
    ]
    bank_mismatches = [
        {"slot":entry["slot"],"layer_index":selector["layer_index"],
         "bank_lsb":selector["bank_lsb"]}
        for entry,selector in active
        if selector["bank_lsb"] != selector["layer_index"]
    ]
    prefix_mismatches = []
    for entry in entries:
        enabled = [s["enabled"] for s in entry["layer_voice_selectors"]]
        expected = [index < entry["active_layers"] for index in range(4)]
        if enabled != expected:
            prefix_mismatches.append(entry["slot"])
    return {
        "active_layer_references":len(active),
        "active_bank_msb_values":sorted({s["bank_msb"] for _,s in active}),
        "active_preset_bank_lsb_counts":bank_counts,
        "active_preset_bank_labels":{
            "0":"PRE00","1":"PRE01","2":"PRE02","3":"PRE03"
        },
        "all_active_layers_use_msb_0x3f":all(s["bank_msb"] == 0x3F for _,s in active),
        "all_active_lsb_matches_layer_index":not bank_mismatches,
        "all_active_program_change_matches_zero_based_slot":not program_mismatches,
        "active_layers_form_prefix_per_performance":not prefix_mismatches,
        "bank_lsb_mismatches":bank_mismatches,
        "program_change_mismatches":program_mismatches,
        "layer_prefix_mismatches":prefix_mismatches,
    }

def parse_bank(data: bytes) -> list[dict]:
    if len(data) != BANK_SIZE:
        raise BankError(f"expected {BANK_SIZE} bytes, received {len(data)}")
    actual_sha = hashlib.sha256(data).hexdigest()
    if actual_sha != BANK_SHA256:
        raise BankError(f"bank SHA-256 mismatch: {actual_sha}")
    results = []
    for slot in range(128):
        record = data[slot*RECORD_SIZE:(slot+1)*RECORD_SIZE]
        packets = split_record(record, slot)
        try:
            name = packets[0][9:17].decode("ascii").lstrip().rstrip()
        except UnicodeDecodeError as exc:
            raise BankError(f"slot {slot+1}: invalid ASCII name") from exc
        if not name:
            raise BankError(f"slot {slot+1}: empty Performance name")
        selectors = parse_layer_voice_selectors(packets)
        active_layers = sum(1 for selector in selectors if selector["enabled"])
        if not 1 <= active_layers <= 4:
            raise BankError(f"slot {slot+1}: invalid active layer count {active_layers}")
        results.append({
            "slot":slot+1,"performance_name":name,"active_layers":active_layers,
            "layer_voice_selectors":selectors
        })
    return results

def verify_reference(entries: list[dict], reference_path: pathlib.Path) -> None:
    raw = reference_path.read_bytes()
    if not raw.startswith(b"slot,performance_name,active_layers\n"):
        raise BankError("factory Preset reference CSV has an invalid header")
    with reference_path.open(newline="", encoding="utf-8") as stream:
        reference = list(csv.DictReader(stream))
    expected = [
        {"slot":int(row["slot"]),
         "performance_name":row["performance_name"],
         "active_layers":int(row["active_layers"])}
        for row in reference
    ]
    comparable = [
        {"slot":entry["slot"],
         "performance_name":entry["performance_name"],
         "active_layers":entry["active_layers"]}
        for entry in entries
    ]
    if len(expected) != 128 or comparable != expected:
        for i,(actual,wanted) in enumerate(zip(comparable,expected)):
            if actual != wanted:
                raise BankError(f"Data List reference mismatch at slot {i+1}: {actual} != {wanted}")
        raise BankError(f"reference must contain 128 rows, received {len(expected)}")

def parse_pre_voice_catalog(
    source: str,
) -> tuple[int, set[tuple[int, int]], int, set[tuple[int, int]]]:
    pre00_match = re.search(r"kPre00Names\s*\{\{([\s\S]*?)\}\};", source)
    if not pre00_match:
        raise BankError("voice_map.cpp does not contain the PRE00 name catalog")
    pre00_entries = re.findall(
        r'\{\s*"[^"]*"\s*,\s*"[^"]*"\s*\}', pre00_match.group(1)
    )
    pre00_declared = re.search(r"std::array<VoiceName,\s*(\d+)>\s+kPre00Names", source)
    if not pre00_declared or len(pre00_entries) != int(pre00_declared.group(1)):
        raise BankError("PRE00 declared size does not match its name entries")

    pre12_match = re.search(r"kPre12DrumNames\s*\{\{([\s\S]*?)\}\};", source)
    pre12_entries = re.findall(
        r'\{\s*"[^"]*"\s*,\s*"[^"]*"\s*\}', pre12_match.group(1)
    ) if pre12_match else []
    pre12_declared = re.search(r"std::array<VoiceName,\s*(\d+)>\s+kPre12DrumNames", source)
    if not pre12_declared or len(pre12_entries) != int(pre12_declared.group(1)):
        raise BankError("PRE12 declared size does not match its drum-kit name entries")

    pre_rows_match = re.search(
        r'kPreBankVoiceRows\s*=\s*R"PREBANK\(([\s\S]*?)\)PREBANK"', source,
    )
    if not pre_rows_match:
        raise BankError("voice_map.cpp does not contain the PRE01..PRE11 catalog")
    rows: set[tuple[int, int]] = set()
    for line in pre_rows_match.group(1).splitlines():
        match = re.match(r"\s*(\d+)\|(\d+)\|([^|]+)\|(.+?)\s*$", line)
        if match:
            rows.add((int(match.group(1)), int(match.group(2))))

    silent_match = re.search(
        r'kPreBankNoSoundRows\s*=\s*R"PRENOSOUND\(([\s\S]*?)\)PRENOSOUND"', source,
    )
    if not silent_match:
        raise BankError("voice_map.cpp does not contain the explicit PRE no-sound selectors")
    no_sound: set[tuple[int, int]] = set()
    for line in silent_match.group(1).splitlines():
        match = re.match(r"\s*(\d+)\|(\d+)\s*$", line)
        if match:
            no_sound.add((int(match.group(1)), int(match.group(2))))
    if rows & no_sound:
        raise BankError("a PRE selector is listed as both a named voice and No Sound")
    return len(pre00_entries), rows, len(pre12_entries), no_sound


def validate_active_voice_catalog(entries: list[dict], voice_map_source: str) -> dict:
    pre00_count, pre_rows, pre12_count, no_sound_rows = parse_pre_voice_catalog(voice_map_source)
    active = [
        (entry, selector)
        for entry in entries
        for selector in entry["layer_voice_selectors"]
        if selector["enabled"]
    ]
    unresolved = []
    resolved = no_sound = 0
    for entry, selector in active:
        bank = selector["bank_lsb"]
        program = selector["program_number"]
        named = (
            1 <= program <= pre00_count if bank == 0
            else (bank, program) in pre_rows if 1 <= bank <= 11
            else 1 <= program <= pre12_count if bank == 12
            else False
        )
        silent = bank in range(1, 12) and (bank, program) in no_sound_rows
        if selector["bank_msb"] != 0x3F or not (named or silent):
            unresolved.append({
                "slot":entry["slot"],
                "performance_name":entry["performance_name"],
                "layer_index":selector["layer_index"],
                "bank_msb":selector["bank_msb"],
                "bank_lsb":bank,
                "program_number":program,
            })
        elif named:
            resolved += 1
        else:
            no_sound += 1
    if unresolved:
        preview = unresolved[:10]
        raise BankError(
            f"{len(unresolved)} active factory PRE selectors are missing from "
            f"voice_map.cpp; first unresolved entries: {preview}"
        )
    return {
        "pre00_name_count":pre00_count,
        "pre01_to_pre11_catalog_entries":len(pre_rows),
        "pre12_drum_name_count":pre12_count,
        "explicit_no_sound_selector_count":len(no_sound_rows),
        "active_layer_references":len(active),
        "resolved_active_layer_references":resolved,
        "known_no_sound_active_layer_references":no_sound,
        "unresolved_active_layer_references":unresolved,
    }


def main() -> int:
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bank",type=pathlib.Path,required=True)
    parser.add_argument("--reference",type=pathlib.Path,required=True)
    parser.add_argument("--json-out",type=pathlib.Path)
    args=parser.parse_args()
    try:
        data=args.bank.read_bytes()
        entries=parse_bank(data)
        verify_reference(entries,args.reference)
        voice_map_path=pathlib.Path(__file__).resolve().parents[1] / "src" / "voice_map.cpp"
        voice_map_coverage=validate_active_voice_catalog(
            entries, voice_map_path.read_text(encoding="utf-8")
        )
        report={
            "status":"verified",
            "size_bytes":len(data),
            "sha256":hashlib.sha256(data).hexdigest(),
            "slots":len(entries),
            "packets":len(entries)*7,
            "checksums_valid":True,
            "names_and_active_layers_match_reference":True,
            "layer_voice_map_audit":layer_voice_map_summary(entries),
            "voice_catalog_coverage":voice_map_coverage,
            "first":entries[0],
            "last":entries[-1]
        }
        print(json.dumps(report,indent=2))
        if args.json_out:
            args.json_out.parent.mkdir(parents=True,exist_ok=True)
            args.json_out.write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
        return 0
    except (OSError,BankError,KeyError,ValueError) as exc:
        print(f"factory Preset bank verification failed: {exc}",file=sys.stderr)
        return 2

if __name__ == "__main__":
    raise SystemExit(main())
