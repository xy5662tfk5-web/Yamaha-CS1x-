#!/usr/bin/env python3
"""Verify the recovered 128-slot Yamaha CS1x factory Preset bank."""
from __future__ import annotations
import argparse
import csv
import hashlib
import json
import pathlib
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
        active_layers = sum(1 for packet in packets[3:] if packet[9+22] != 0)
        if not 1 <= active_layers <= 4:
            raise BankError(f"slot {slot+1}: invalid active layer count {active_layers}")
        results.append({"slot":slot+1,"performance_name":name,"active_layers":active_layers})
    return results

def verify_reference(entries: list[dict], reference_path: pathlib.Path) -> None:
    raw = reference_path.read_bytes()
    expected_csv_sha = "1e24d889e0bf5c0a707a83b9b16dca349eff55768b0b03cb7935dfb119b5adb0"
    if hashlib.sha256(raw).hexdigest() != expected_csv_sha:
        raise BankError("factory Preset reference CSV fingerprint mismatch")
    with reference_path.open(newline="", encoding="utf-8") as stream:
        reference = list(csv.DictReader(stream))
    expected = [
        {"slot":int(row["slot"]),
         "performance_name":row["performance_name"],
         "active_layers":int(row["active_layers"])}
        for row in reference
    ]
    if len(expected) != 128 or entries != expected:
        for i,(actual,wanted) in enumerate(zip(entries,expected)):
            if actual != wanted:
                raise BankError(f"Data List reference mismatch at slot {i+1}: {actual} != {wanted}")
        raise BankError(f"reference must contain 128 rows, received {len(expected)}")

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
        report={
            "status":"verified",
            "size_bytes":len(data),
            "sha256":hashlib.sha256(data).hexdigest(),
            "slots":len(entries),
            "packets":len(entries)*7,
            "checksums_valid":True,
            "names_and_active_layers_match_reference":True,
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
