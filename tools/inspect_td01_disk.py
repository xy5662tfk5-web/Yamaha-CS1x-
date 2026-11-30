#!/usr/bin/env python3
"""Inspect the Yamaha CS1x TD01 tutorial disk and extract real Performance SysEx fixtures."""
from __future__ import annotations
import argparse, hashlib, json, pathlib, re, zipfile, zlib
from collections import Counter
from io import BytesIO


def digest(data):
    return {"size": len(data), "crc32": f"{zlib.crc32(data) & 0xffffffff:08X}",
            "sha1": hashlib.sha1(data).hexdigest(), "sha256": hashlib.sha256(data).hexdigest()}


def vlq(data, pos):
    value = 0
    for _ in range(4):
        if pos >= len(data): raise ValueError("truncated MIDI VLQ")
        b = data[pos]; pos += 1; value = (value << 7) | (b & 0x7f)
        if not b & 0x80: return value, pos
    raise ValueError("invalid MIDI VLQ")


def parse_midi(data, name):
    if len(data) < 14 or data[:4] != b"MThd": raise ValueError("missing MThd")
    hlen = int.from_bytes(data[4:8], "big")
    if hlen < 6 or 8 + hlen > len(data): raise ValueError("bad MThd length")
    fmt, ntracks, division = (int.from_bytes(data[i:i+2], "big") for i in (8, 10, 12))
    pos, tracks = 8 + hlen, []
    for tno in range(ntracks):
        if data[pos:pos+4] != b"MTrk": raise ValueError(f"missing track {tno}")
        size = int.from_bytes(data[pos+4:pos+8], "big")
        track = data[pos+8:pos+8+size]
        if len(track) != size: raise ValueError("truncated MIDI track")
        pos += 8 + size; p = 0; running = None; packets = []; counts = Counter()
        while p < len(track):
            _, p = vlq(track, p)
            if p >= len(track): raise ValueError("truncated MIDI event")
            x = track[p]
            if x & 0x80: status = x; p += 1
            else:
                if running is None: raise ValueError("bad running status")
                status = running
            if status == 0xff:
                running = None
                if p >= len(track): raise ValueError("truncated meta")
                meta = track[p]; p += 1; n, p = vlq(track, p); p += n
                if p > len(track): raise ValueError("meta exceeds track")
                counts["meta"] += 1
                if meta == 0x2f: break
            elif status in (0xf0, 0xf7):
                running = None; n, p = vlq(track, p); payload = track[p:p+n]; p += n
                if len(payload) != n: raise ValueError("SysEx exceeds track")
                if status == 0xf0 and payload.endswith(b"\xf7"): packets.append(b"\xf0" + payload)
                else: counts["incomplete_or_escape_sysex"] += 1
            elif status >= 0xf0:
                running = None
                n = 1 if status in (0xf1, 0xf3) else 0
                p += n; counts["system"] += 1
            else:
                running = status; kind = status & 0xf0
                n = 1 if kind in (0xc0, 0xd0) else 2
                values = track[p:p+n]; p += n
                if len(values) != n: raise ValueError("truncated channel event")
                label = {0x80:"note_off",0x90:"note_on",0xa0:"poly_aftertouch",
                         0xb0:"cc",0xc0:"program",0xd0:"channel_aftertouch",
                         0xe0:"pitch_bend"}.get(kind,"other")
                counts[label] += 1
        tracks.append({"track":tno,"events":dict(counts),"packets":[p.hex() for p in packets]})
    return {"file":name,**digest(data),"format":fmt,"tracks":tracks,
            "track_count":ntracks,"division":division,"valid":True}


def split_raw(data):
    out=[]; p=0
    while p < len(data):
        if data[p] != 0xf0: p += 1; continue
        end=data.find(b"\xf7",p+1)
        if end < 0: break
        out.append(data[p:end+1]); p=end+1
    return out


def valid_cs1x(p):
    return len(p)>=12 and p[0]==0xf0 and p[1]==0x43 and p[3]==0x4b and p[-1]==0xf7 and (sum(p[5:-1])&0x7f)==0


def edit_performance(packets):
    yam=lambda p: len(p)>8 and p[1:5]==b"\x43\x00\x4b\x00"
    h=[p for p in packets if yam(p) and p[5:7]==b"\x2e\x60" and p[7]==0]
    s=[p for p in packets if yam(p) and p[5] in (0x15,0x17) and p[6:8]==b"\x60\x00"]
    t=[p for p in packets if yam(p) and p[5:8]==b"\x09\x60\x00"]
    layers={p[7]:p for p in packets if yam(p) and p[5:7]==b"\x29\x60" and p[7] in (1,2,3,4)}
    if len(h)!=1 or len(s)!=1 or len(t)!=1 or len(layers)!=4: return None
    ordered=[h[0],s[0],t[0],*(layers[i] for i in range(1,5))]
    if not all(valid_cs1x(p) for p in ordered): return None
    raw=b"".join(ordered); name="".join(chr(c) if 32<=c<127 else " " for c in h[0][9:17]).rstrip()
    return {"name":name,"bytes":raw,**digest(raw),"packet_lengths":[len(p) for p in ordered],"checksum_valid":True}


def full_bank(packets):
    prefix=b"\x43\x00\x4b\x00\x2e\x70\x00"
    start=next((i for i,p in enumerate(packets) if len(p)>8 and p[1:8]==prefix),None)
    if start is None or start+896>len(packets): return None
    records=[]
    for slot in range(128):
        group=packets[start+slot*7:start+(slot+1)*7]
        if len(group)!=7 or group[0][7]!=slot or not all(valid_cs1x(p) for p in group): return None
        raw=b"".join(group); nm="".join(chr(c) if 32<=c<127 else " " for c in group[0][9:17]).rstrip()
        records.append({"slot":slot,"name":nm,"sha256":hashlib.sha256(raw).hexdigest(),"bytes":raw})
    return {"prefix_count":start,"trailing_count":len(packets)-(start+896),
            "records":records,"bytes":b"".join(r["bytes"] for r in records)}


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("archive",nargs="?",type=pathlib.Path,default=pathlib.Path("yamaha-cs1x-tutorial-disk-td01-cs1xye.zip"))
    ap.add_argument("--out",type=pathlib.Path,default=pathlib.Path("td01-review"))
    args=ap.parse_args(); args.out.mkdir(parents=True,exist_ok=True)
    output=args.out/"extracted_performances"; output.mkdir(parents=True,exist_ok=True)
    report={"outer":{},"inner":{},"midi":[],"edit_buffer_performances":[],"tutorial_bank":None}
    with zipfile.ZipFile(args.archive) as outer:
        bad=outer.testzip()
        report["outer"]={**digest(args.archive.read_bytes()),"valid":bad is None,"entry_count":len(outer.infolist())}
        inner_name=next((n for n in outer.namelist() if pathlib.PurePosixPath(n).name.upper()=="TD01-CS1XYE.ZIP"),None)
        if inner_name is None: raise SystemExit("inner TD01-CS1xYE.zip not found")
        inner_bytes=outer.read(inner_name)
    midis={}
    with zipfile.ZipFile(BytesIO(inner_bytes)) as inner:
        bad=inner.testzip()
        report["inner"]={**digest(inner_bytes),"valid":bad is None,"entry_count":len(inner.infolist())}
        for m in inner.infolist():
            if not m.is_dir() and pathlib.PurePosixPath(m.filename).suffix.lower() in (".mid",".midi"):
                midis[m.filename]=inner.read(m)
    for name,data in sorted(midis.items()):
        midi=parse_midi(data,name); report["midi"].append(midi)
        packets=[bytes.fromhex(p) for tr in midi["tracks"] for p in tr["packets"]]
        base=pathlib.PurePosixPath(name).name.upper()
        if base=="TUTORPFM.MID":
            bank=full_bank(packets)
            if bank:
                (output/"TUTORPFM_extracted_bank.syx").write_bytes(bank["bytes"])
                report["tutorial_bank"]={"records":len(bank["records"]),"prefix_packets":bank["prefix_count"],
                    "trailing_packets":bank["trailing_count"],"checksums_valid":True,
                    "bank_size":len(bank["bytes"]),"sha256":hashlib.sha256(bank["bytes"]).hexdigest(),
                    "record_names":[r["name"] for r in bank["records"]]}
        candidate=edit_performance(packets)
        if candidate:
            candidate["source_midi"]=name
            fn=re.sub(r"[^A-Za-z0-9_-]+","_",pathlib.PurePosixPath(name).stem)+"_"+candidate["name"].replace(" ","_")+".syx"
            (output/fn).write_bytes(candidate.pop("bytes")); candidate["extracted_file"]=fn
            report["edit_buffer_performances"].append(candidate)
    demos=report["edit_buffer_performances"]
    report["edit_buffer_count"]=len(demos)
    report["edit_buffer_all_checksums_valid"]=all(x["checksum_valid"] for x in demos)
    report["edit_buffer_unique_count"]=len({x["sha256"] for x in demos})
    known=set(); full=set()
    old=pathlib.Path("Performances.zip")
    if old.is_file():
        with zipfile.ZipFile(old) as zf:
            for item in zf.infolist():
                if item.is_dir() or pathlib.PurePosixPath(item.filename).suffix.lower() not in (".syx",".sx"): continue
                pk=split_raw(zf.read(item))
                if len(pk)==7: known.add(hashlib.sha256(b"".join(pk)).hexdigest())
                at=next((i for i,p in enumerate(pk) if len(p)>8 and p[1:8]==b"\x43\x00\x4b\x00\x2e\x70\x00"),None)
                if at is not None:
                    for n in range(128):
                        group=pk[at+n*7:at+(n+1)*7]
                        if len(group)==7:
                            h=hashlib.sha256(b"".join(group)).hexdigest(); known.add(h); full.add(h)
        bank=report["tutorial_bank"]
        bank_hashes=[]
        if bank:
            bank_hashes=[hashlib.sha256(b"".join(split_raw((output/"TUTORPFM_extracted_bank.syx").read_bytes())[n*7:(n+1)*7])).hexdigest() for n in range(128)]
        report["old_zip_comparison"]={
            "tutorial_bank_records_matching":sum(h in full for h in bank_hashes),
            "tutorial_bank_records_total":len(bank_hashes),
            "new_demo_performances":sum(x["sha256"] not in known for x in demos),
            "demo_performance_count":len(demos)}
    (args.out/"td01_report.json").write_text(json.dumps(report,indent=2),encoding="utf-8")
    lines=["# TD01 tutorial disk inspection",
        f"- Outer ZIP valid: {report['outer']['valid']}",
        f"- Inner ZIP valid: {report['inner']['valid']}",
        f"- MIDI files parsed: {len(report['midi'])}",
        f"- New edit-buffer Performance snapshots: {len(demos)}",
        f"- All snapshot checksums valid: {report['edit_buffer_all_checksums_valid']}"]
    for x in demos: lines.append(f"- {x['name']} — {x['source_midi']} ({x['size']} bytes)")
    if report["tutorial_bank"]: lines.append("- TUTORPFM: 128 records, all packet checksums valid")
    if "old_zip_comparison" in report:
        c=report["old_zip_comparison"]; lines.append(f"- Previous TutorialPFM bank record matches: {c['tutorial_bank_records_matching']}/128")
        lines.append(f"- New snapshots absent from earlier Performance ZIP: {c['new_demo_performances']}/6")
    (args.out/"td01_report.md").write_text("\n".join(lines)+"\n",encoding="utf-8")
    print(json.dumps({"outer_valid":report["outer"]["valid"],"inner_valid":report["inner"]["valid"],
        "midi_files":len(report["midi"]),"new_performances":len(demos),
        "performance_names":[x["name"] for x in demos],
        "checksums_valid":report["edit_buffer_all_checksums_valid"],
        "tutorial_bank_records":report["tutorial_bank"]["records"] if report["tutorial_bank"] else 0,
        "old_bank_matches":report.get("old_zip_comparison",{}).get("tutorial_bank_records_matching"),
        "new_performances_vs_old":report.get("old_zip_comparison",{}).get("new_demo_performances")},indent=2))
    return 0 if report["outer"]["valid"] and report["inner"]["valid"] and len(demos)==6 and report["edit_buffer_all_checksums_valid"] and report["tutorial_bank"] else 1


if __name__=="__main__":
    raise SystemExit(main())
