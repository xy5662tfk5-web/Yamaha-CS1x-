#!/usr/bin/env python3
"""Audit Yamaha CS1x Performance banks and individual SysEx dumps.

Reads raw .SYX streams, Standard MIDI files with SysEx events, and PFB
containers. It validates packet addresses, seven-block Performance records,
and CS1x bulk checksums. Optional repair changes only a bulk packet's final
checksum byte and always writes to a separate output file.
"""
from __future__ import annotations
import argparse, csv, json, pathlib, struct, sys
from collections import Counter

PFB_HEADER = b"Tune\x60em uP PFB"
TYPE_NAMES = ["UpOct1","UpOct2","UpOct4","DwOct1","DwOct2","DwOct4",
              "UpDwAOct1","UpDwAOct2","UpDwAOct4","UpDwBOct1","UpDwBOct2",
              "UpDwBOct4","RandmOct1","RandmOct2","RandmOct4","Techno-A",
              "Techno-B","Techno-C","Techno-D","DAHouse","SyncopaA","SyncopaB",
              "Echo&Pan","TekkEcho","SweepLine","PulseLine","BassLineA",
              "BassLineB","BassLineC","BassLineD"]
SUBDIVISIONS = ["3/8","1/4","3/16","1/6","1/8","3/32","1/12","1/16","1/24","1/32"]

class AuditError(ValueError):
    pass

def _vlq(data, pos, limit):
    value = 0
    for _ in range(4):
        if pos >= limit:
            raise AuditError("Truncated MIDI variable-length quantity")
        b = data[pos]; pos += 1
        value = (value << 7) | (b & 0x7f)
        if not b & 0x80:
            return value, pos
    raise AuditError("MIDI variable-length quantity exceeds four bytes")

def parse_midi_sysex(data):
    if len(data) < 14 or data[:4] != b"MThd":
        raise AuditError("Not a Standard MIDI File")
    hlen = int.from_bytes(data[4:8], "big")
    if hlen < 6 or 8 + hlen > len(data):
        raise AuditError("Invalid MIDI header length")
    fmt, tracks, _division = struct.unpack(">HHH", data[8:14])
    if fmt not in (0,1,2):
        raise AuditError("Unsupported MIDI format")
    pos = 8 + hlen
    found = []
    order = 0
    for ti in range(tracks):
        if pos + 8 > len(data) or data[pos:pos+4] != b"MTrk":
            raise AuditError(f"Missing MIDI track {ti}")
        end = pos + 8 + int.from_bytes(data[pos+4:pos+8], "big")
        pos += 8
        if end > len(data):
            raise AuditError("Truncated MIDI track")
        tick = 0; running = None; pending = bytearray()
        while pos < end:
            delta, pos = _vlq(data, pos, end); tick += delta
            if pos >= end:
                raise AuditError("Missing MIDI event")
            first = data[pos]
            if first < 0x80:
                if running is None:
                    raise AuditError("Invalid MIDI running status")
                status, first_data = running, first
                pos += 1
            else:
                status, first_data = first, None
                pos += 1
            if status == 0xff:
                if pos >= end: raise AuditError("Truncated MIDI meta event")
                pos += 1
                n, pos = _vlq(data, pos, end)
                pos += n
                if pos > end: raise AuditError("MIDI meta event exceeds track")
                running = None
            elif status in (0xf0,0xf7):
                n, pos = _vlq(data, pos, end)
                chunk = data[pos:pos+n]
                if len(chunk) != n: raise AuditError("Truncated MIDI SysEx event")
                pos += n
                if status == 0xf0: pending = bytearray(b"\xf0")
                elif not pending: pending = bytearray(b"\xf0")
                pending.extend(chunk)
                if pending and pending[-1] == 0xf7:
                    found.append((tick,ti,order,bytes(pending)))
                    order += 1; pending.clear()
                running = None
            elif status >= 0xf0:
                n = 1 if status in (0xf1,0xf3) else 2 if status == 0xf2 else 0
                pos += n
                if pos > end: raise AuditError("MIDI system event exceeds track")
                running = None
            else:
                running = status
                n = 1 if status & 0xf0 in (0xc0,0xd0) else 2
                pos += n - (1 if first_data is not None else 0)
                if pos > end: raise AuditError("MIDI channel event exceeds track")
        if pending:
            raise AuditError(f"Unterminated SysEx in MIDI track {ti}")
        pos = end
    found.sort(key=lambda x:(x[0],x[1],x[2]))
    return [x[3] for x in found]

def parse_sysex_stream(data):
    result=[]; pos=0
    while pos < len(data):
        if data[pos] != 0xf0:
            raise AuditError(f"Unexpected byte 0x{data[pos]:02X} at offset {pos}")
        end=data.find(b"\xf7",pos+1)
        if end < 0: raise AuditError(f"Missing F7 at offset {pos}")
        result.append(data[pos:end+1]); pos=end+1
    return result

def is_cs1x_bulk(m):
    return (len(m)>=12 and m[0]==0xf0 and m[1]==0x43 and m[3]==0x4b
            and m[-1]==0xf7 and len(m)==11+m[5])

def checksum_valid(m):
    return is_cs1x_bulk(m) and (sum(m[5:-1]) & 0x7f)==0

def repair_checksum(m):
    if not is_cs1x_bulk(m): return m
    out=bytearray(m); out[-2]=(-sum(out[5:-2])) & 0x7f
    return bytes(out)

def _payload(m,count,page,middle,low,strict):
    if not is_cs1x_bulk(m) or (m[5],m[6],m[7],m[8])!=(count,page,middle,low):
        raise AuditError("CS1x packet count/address mismatch")
    if strict and not checksum_valid(m):
        raise AuditError("Invalid CS1x bulk checksum")
    return m[9:-2]

def decode_performance(messages, require_checksums=True):
    if len(messages)!=7:
        raise AuditError(f"Performance must have seven packets, got {len(messages)}")
    headers=[m for m in messages if is_cs1x_bulk(m) and m[5]==0x2e and m[6] in (0x60,0x70) and m[8]==0]
    if len(headers)!=1: raise AuditError("Missing/duplicate Performance Common header")
    h=headers[0]; page=h[6]; slot=h[7] if page==0x70 else 0
    mid=slot if page==0x70 else 0
    common=_payload(h,0x2e,page,mid,0,require_checksums)
    eff=[m for m in messages if is_cs1x_bulk(m) and m[6]==page and m[7]==mid and m[8]==0x30 and m[5] in (0x15,0x17)]
    ctl=[m for m in messages if is_cs1x_bulk(m) and m[5]==9 and m[6]==page and m[7]==mid and m[8]==0x50]
    if len(eff)!=1 or len(ctl)!=1: raise AuditError("Missing/duplicate Effects or Controller block")
    _payload(eff[0],eff[0][5],page,mid,0x30,require_checksums)
    _payload(ctl[0],9,page,mid,0x50,require_checksums)
    layer_packets={}
    for m in messages:
        if not is_cs1x_bulk(m) or m[5]!=0x29: continue
        if page==0x70 and m[6] in (0x71,0x72,0x73,0x74) and m[7]==slot and m[8]==0:
            li=m[6]-0x71
        elif page==0x60 and m[6]==0x60 and m[7] in (1,2,3,4) and m[8]==0:
            li=m[7]-1
        else: raise AuditError("Layer packet address does not match Performance slot")
        if li in layer_packets: raise AuditError("Duplicate layer packet")
        _payload(m,0x29,m[6],m[7],0,require_checksums)
        layer_packets[li]=m
    if set(layer_packets)!={0,1,2,3}: raise AuditError("Missing one or more layer blocks")
    if len(common)!=0x2e: raise AuditError("Unexpected Common payload size")
    tempo=(common[41]<<7)|common[42]
    layers=[]
    for i in range(4):
        d=_payload(layer_packets[i],0x29,layer_packets[i][6],layer_packets[i][7],0,require_checksums)
        if len(d)!=0x29: raise AuditError("Unexpected layer payload size")
        layers.append({"layer":i+1,"bank_msb":d[0],"bank_lsb":d[1],
                       "program_raw":d[2],"program_display":d[2]+1,
                       "receive_notes":bool(d[22]),"volume":d[7],
                       "note_low":d[11],"note_high":d[12],
                       "variation_send":d[15],"pitch_eg_attack_time":d[24]})
    atype=common[43]; sub=common[44]; mode=common[45]
    return {"slot_zero_based":slot,"slot_one_based":slot+1 if page==0x70 else None,
            "address_page":page,"name":common[:8].decode("ascii","replace").rstrip(" \x00"),
            "category":common[8],"common_volume":common[9],
            "tempo_raw_14bit":tempo,"tempo_source":"midi_clock" if tempo==0 else "internal",
            "tempo_bpm":None if tempo==0 else tempo,
            "arpeggiator_type_raw":atype,"arpeggiator_type_name":TYPE_NAMES[atype] if atype<len(TYPE_NAMES) else None,
            "subdivide_raw":sub,"subdivide_note":SUBDIVISIONS[sub] if sub<len(SUBDIVISIONS) else None,
            "arpeggiator_mode_raw":mode,"arpeggiator_state_low_bits":mode&3,
            "split_bit2_raw":bool(mode&4),
            "active_layer_count":sum(1 for l in layers if l["receive_notes"]),
            "layers":layers,"packets_checksum_valid":all(checksum_valid(m) for m in messages)}

def group_performance_packets(messages,require_checksums=True):
    groups={}; other=[]
    for m in messages:
        if not is_cs1x_bulk(m) or m[5] not in (9,0x15,0x17,0x29,0x2e):
            other.append(m); continue
        if m[6]==0x70: key=(0x70,m[7])
        elif m[6] in (0x71,0x72,0x73,0x74): key=(0x70,m[7])
        elif m[6]==0x60: key=(0x60,0)
        else: other.append(m); continue
        groups.setdefault(key,[]).append(m)
    records=[]
    for key,packets in sorted(groups.items()):
        if len(packets)!=7:
            raise AuditError(f"Performance group {key} has {len(packets)} packets, expected seven")
        rec=decode_performance(packets,require_checksums)
        if key[0]==0x70 and rec["slot_zero_based"]!=key[1]:
            raise AuditError("Performance slot grouping mismatch")
        records.append(rec)
    return records,other

def audit_file(path,require_checksums=True):
    data=path.read_bytes()
    if data.startswith(PFB_HEADER):
        kind="pfb"; messages=parse_sysex_stream(data[len(PFB_HEADER):])
    elif data.startswith(b"MThd"):
        kind="midi"; messages=parse_midi_sysex(data)
    else:
        kind="syx"; messages=parse_sysex_stream(data)
    records,other=group_performance_packets(messages,require_checksums)
    if not records: raise AuditError("No CS1x Performance records found")
    slots=[(r["address_page"],r["slot_zero_based"]) for r in records]
    if len(set(slots))!=len(slots): raise AuditError("Duplicate Performance slots")
    checks=[checksum_valid(m) for m in messages if is_cs1x_bulk(m)]
    return {"input":str(path),"format":kind,"file_size":len(data),
            "sysex_message_count":len(messages),"performance_count":len(records),
            "performance_slots_zero_based":[r["slot_zero_based"] for r in records],
            "non_performance_message_count":len(other),
            "cs1x_bulk_packet_count":len(checks),"valid_cs1x_bulk_checksums":sum(checks),
            "invalid_cs1x_bulk_checksums":len(checks)-sum(checks),
            "arpeggiator_type_distribution":dict(sorted(Counter(r["arpeggiator_type_raw"] for r in records).items())),
            "subdivide_distribution":dict(sorted(Counter(r["subdivide_raw"] for r in records).items())),
            "records":records}

def write_csv(path,records):
    fields=["slot_zero_based","slot_one_based","name","category","common_volume",
            "tempo_raw_14bit","tempo_source","tempo_bpm","arpeggiator_type_raw",
            "arpeggiator_type_name","subdivide_raw","subdivide_note","arpeggiator_mode_raw",
            "arpeggiator_state_low_bits","split_bit2_raw","active_layer_count","packets_checksum_valid"]
    with path.open("w",newline="",encoding="utf-8-sig") as f:
        w=csv.DictWriter(f,fieldnames=fields); w.writeheader()
        for row in records: w.writerow({k:row.get(k) for k in fields})

def repair_stream_file(source,destination):
    if source.resolve()==destination.resolve(): raise AuditError("Refusing to overwrite source")
    data=source.read_bytes()
    if data.startswith(b"MThd") or data.startswith(PFB_HEADER):
        raise AuditError("Repair writes raw .SYX only")
    messages=parse_sysex_stream(data); fixed=[]; changed=0
    for m in messages:
        n=repair_checksum(m); changed += (n!=m); fixed.append(n)
    destination.parent.mkdir(parents=True,exist_ok=True)
    destination.write_bytes(b"".join(fixed))
    return {"output":str(destination),"messages":len(messages),"checksum_bytes_changed":changed}

def main(argv=None):
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("input",type=pathlib.Path)
    p.add_argument("--csv",type=pathlib.Path)
    p.add_argument("--json",dest="json_path",type=pathlib.Path)
    p.add_argument("--repair-output",type=pathlib.Path)
    p.add_argument("--allow-invalid-checksums",action="store_true")
    a=p.parse_args(argv)
    try:
        report=audit_file(a.input,not a.allow_invalid_checksums)
        if a.csv:
            a.csv.parent.mkdir(parents=True,exist_ok=True); write_csv(a.csv,report["records"])
        if a.json_path:
            a.json_path.parent.mkdir(parents=True,exist_ok=True)
            a.json_path.write_text(json.dumps(report,indent=2),encoding="utf-8")
        if a.repair_output: report["repair"]=repair_stream_file(a.input,a.repair_output)
        short={k:v for k,v in report.items() if k!="records"}
        short["performance_names"]=[r["name"] for r in report["records"]]
        print(json.dumps(short,indent=2)); return 0
    except (OSError,AuditError) as e:
        print(f"cs1x_performance_bank_audit: error: {e}",file=sys.stderr); return 2

if __name__=="__main__":
    raise SystemExit(main())
