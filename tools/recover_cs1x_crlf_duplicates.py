#!/usr/bin/env python3
"""Recover damaged CS1x edit-buffer dumps only against checksum-valid exact duplicates."""
from __future__ import annotations
import argparse
import hashlib
import json
from pathlib import Path

EXPECTED = {
    (0x60, 0x00, 0x00, 0x2E), (0x60, 0x00, 0x30, 0x17),
    (0x60, 0x00, 0x50, 0x09), (0x60, 0x01, 0x00, 0x29),
    (0x60, 0x02, 0x00, 0x29), (0x60, 0x03, 0x00, 0x29),
    (0x60, 0x04, 0x00, 0x29),
}

def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()

def split_packets(data: bytes) -> list[bytes] | None:
    packets, pos = [], 0
    while pos < len(data):
        if data[pos] != 0xF0:
            return None
        end = data.find(b"\xF7", pos + 1)
        if end < 0:
            return None
        packets.append(data[pos:end + 1])
        pos = end + 1
    return packets or None

def valid_edit_buffer(data: bytes) -> bool:
    packets = split_packets(data)
    if packets is None or len(packets) != 7:
        return False
    actual = set()
    for p in packets:
        if (len(p) < 11 or len(p) != 11 + p[5] or p[0] != 0xF0
                or p[1] != 0x43 or p[3] != 0x4B
                or (sum(p[5:-1]) & 0x7F) != 0):
            return False
        actual.add((p[6], p[7], p[8], p[5]))
    return actual == EXPECTED

def exact_repair(candidate: bytes, references: list[tuple[str, bytes]]):
    src = split_packets(candidate)
    if src is None or len(src) != 7:
        return None
    matches = []
    for name, ref in references:
        if not valid_edit_buffer(ref):
            continue
        dst = split_packets(ref)
        changes, offset, ok = [], 0, True
        if dst is None or len(dst) != len(src):
            continue
        for n, (a, b) in enumerate(zip(src, dst)):
            if len(a) != len(b) or a[:9] != b[:9] or a[-1:] != b[-1:]:
                ok = False
                break
            for i, (x, y) in enumerate(zip(a, b)):
                if x == y:
                    continue
                if not (9 <= i < len(a)-2 and x == 0x0D and y == 0x0A):
                    ok = False
                    break
                changes.append({"packet": n+1, "packet_offset": i,
                                "stream_offset": offset+i, "from": x, "to": y})
            if not ok:
                break
            offset += len(a)
        if not ok or not changes:
            continue
        fixed = b"".join(bytes(y if x == 0x0D and y == 0x0A else x
                              for x, y in zip(a, b))
                         for a, b in zip(src, dst))
        if fixed == ref and valid_edit_buffer(fixed):
            matches.append((fixed, name, changes))
    unique = {item[0] for item in matches}
    if len(unique) != 1:
        return None
    return sorted(matches, key=lambda item: item[1])[0]

def recover(candidates: Path, references: Path, output: Path) -> dict:
    if not candidates.is_dir() or not references.is_dir():
        raise FileNotFoundError("candidate and reference directories must both exist")
    index: dict[str, list[Path]] = {}
    for p in references.rglob("*"):
        if p.is_file() and p.suffix.lower() == ".syx":
            index.setdefault(p.stem.casefold(), []).append(p)
    records = []
    output.mkdir(parents=True, exist_ok=True)
    for p in sorted(candidates.rglob("*.syx")):
        raw, rel = p.read_bytes(), p.relative_to(candidates)
        refs = [(str(q.relative_to(references)), q.read_bytes())
                for q in index.get(p.stem.casefold(), [])]
        result = exact_repair(raw, refs)
        if valid_edit_buffer(raw):
            records.append({"candidate": str(rel), "status": "already_valid"})
        elif result is None:
            records.append({"candidate": str(rel), "status": "unresolved",
                            "reason": "No checksum-valid same-name reference proves only payload 0x0D-to-0x0A changes."})
        else:
            fixed, refname, changes = result
            out = output / rel
            out.parent.mkdir(parents=True, exist_ok=True)
            out.write_bytes(fixed)
            refpath = references / refname
            records.append({"candidate": str(rel), "status": "recovered_exact_duplicate",
                            "reference": refname, "output": str(out), "changed_bytes": changes,
                            "candidate_sha256": sha256(raw),
                            "reference_sha256": sha256(refpath.read_bytes()),
                            "recovered_sha256": sha256(fixed)})
    return {
        "candidate_files": len(records),
        "recovered_exact_duplicates": sum(r["status"] == "recovered_exact_duplicate" for r in records),
        "already_valid": sum(r["status"] == "already_valid" for r in records),
        "unresolved": sum(r["status"] == "unresolved" for r in records),
        "changed_byte_count": sum(len(r.get("changed_bytes", [])) for r in records),
        "records": records,
    }

def markdown(report: dict) -> str:
    rows = ["# CS1x CR-to-LF duplicate recovery", "",
            f"- Candidates: **{report['candidate_files']}**",
            f"- Recovered: **{report['recovered_exact_duplicates']}**",
            f"- Unresolved: **{report['unresolved']}**",
            f"- Exact byte substitutions: **{report['changed_byte_count']}**", "",
            "Recovery requires a checksum-valid same-name reference with identical seven-packet framing and byte identity except payload 0x0D -> 0x0A. The result must pass every packet checksum and equal the reference SHA-256. No checksum-only guessing is used; source files are not modified.", "",
            "| Candidate | Status | Reference | Byte changes |", "|---|---|---|---:|"]
    for r in report["records"]:
        rows.append(f"| {r['candidate']} | {r['status']} | {r.get('reference', '—')} | {len(r.get('changed_bytes', []))} |")
    return "\n".join(rows) + "\n"

def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--candidates", type=Path, required=True)
    ap.add_argument("--references", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--json", type=Path, required=True)
    ap.add_argument("--markdown", type=Path, required=True)
    a = ap.parse_args()
    try:
        report = recover(a.candidates, a.references, a.out)
    except OSError as exc:
        ap.error(str(exc))
    a.json.parent.mkdir(parents=True, exist_ok=True)
    a.markdown.parent.mkdir(parents=True, exist_ok=True)
    a.json.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    a.markdown.write_text(markdown(report), encoding="utf-8")
    print(markdown(report), end="")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
