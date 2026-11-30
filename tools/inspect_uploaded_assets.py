#!/usr/bin/env python3
"""Inspect the user-uploaded CS1x archives without changing their source bytes."""
from __future__ import annotations

import argparse
import hashlib
import json
import pathlib
import re
import shutil
import subprocess
import tempfile
import zlib
import zipfile


def digest(data: bytes) -> dict:
    return {
        "size": len(data),
        "crc32": f"{zlib.crc32(data) & 0xffffffff:08X}",
        "sha1": hashlib.sha1(data).hexdigest(),
        "sha256": hashlib.sha256(data).hexdigest(),
    }


def inspect_sysex(name: str, data: bytes) -> dict:
    messages = []
    pos = 0
    stray = []
    while pos < len(data):
        if data[pos] != 0xF0:
            stray.append({"offset": pos, "byte": data[pos]})
            pos += 1
            continue
        end = data.find(b"\xF7", pos + 1)
        if end < 0:
            messages.append({"offset": pos, "error": "unterminated SysEx"})
            break
        msg = data[pos:end + 1]
        checksum_valid = None
        if len(msg) >= 8 and msg[1] == 0x43:
            # Yamaha CS1x bulk/parameter packets use a 7-bit checksum.
            checksum_valid = (sum(msg[5:-1]) & 0x7F) == 0
        messages.append({
            "offset": pos,
            "length": len(msg),
            "manufacturer": f"{msg[1]:02X}" if len(msg) > 1 else None,
            "model_id": f"{msg[3]:02X}" if len(msg) > 3 else None,
            "command_or_address": [f"{x:02X}" for x in msg[5:9]],
            "checksum_valid_yamaha_cs1x_rule": checksum_valid,
        })
        pos = end + 1
    return {
        "file": name,
        **digest(data),
        "is_sysex_stream": data.startswith(b"\xF0") and data.endswith(b"\xF7"),
        "message_count": len(messages),
        "messages": messages,
        "stray_bytes": stray[:20],
    }


def lha_header_listing(path: pathlib.Path) -> list[dict]:
    data = path.read_bytes()
    entries = []
    pos = 0
    guard = 0
    while pos < len(data) and guard < 20000:
        guard += 1
        header_size = data[pos]
        if header_size == 0:
            break
        if pos + 22 > len(data):
            entries.append({"offset": pos, "error": "truncated header"})
            break
        method = data[pos + 2:pos + 7].decode("ascii", "replace")
        packed = int.from_bytes(data[pos + 7:pos + 11], "little")
        original = int.from_bytes(data[pos + 11:pos + 15], "little")
        level = data[pos + 20]
        if level in (0, 1):
            name_len = data[pos + 21]
            name = data[pos + 22:pos + 22 + name_len].decode("latin-1", "replace")
        else:
            name_len = 0
            name = "(level 2+ name not decoded)"
        header_len = header_size + 2
        entries.append({
            "name": name,
            "method": method,
            "packed_size": packed,
            "original_size": original,
            "level": level,
            "header_offset": pos,
        })
        next_pos = pos + header_len + packed
        if next_pos <= pos or next_pos > len(data):
            entries[-1]["error"] = "entry data extends beyond archive"
            break
        pos = next_pos
    return entries


def safe_extract_lha(path: pathlib.Path, out_dir: pathlib.Path) -> tuple[bool, str]:
    exe = shutil.which("lha") or shutil.which("lhasa")
    if not exe:
        return False, "lha/lhasa utility not installed; header listing only"
    out_dir.mkdir(parents=True, exist_ok=True)
    # The archive is user-supplied; extraction occurs in a disposable CI workspace.
    # Only regular files are retained in the generated report/artifact.
    proc = subprocess.run(
        [exe, f"xw={out_dir}", str(path)],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        timeout=120,
        check=False,
    )
    return proc.returncode == 0, proc.stdout[-8000:]


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", type=pathlib.Path, default=pathlib.Path("asset-review"))
    args = parser.parse_args()
    root = pathlib.Path(".")
    out = args.out
    out.mkdir(parents=True, exist_ok=True)
    report: dict = {"source_files": {}, "performances_zip": {}, "cs1x_editor_lha": {}}
    md = ["# Uploaded CS1x asset inspection", "", "Source files were read-only; extracted copies are stored in this report artifact.", ""]

    for filename in ("1550.syx", "Performances.zip", "CS1xEdit12.lha"):
        p = root / filename
        if p.is_file():
            report["source_files"][filename] = digest(p.read_bytes())
    if (root / "1550.syx").is_file():
        report["source_files"]["1550.syx"]["sysex"] = inspect_sysex("1550.syx", (root / "1550.syx").read_bytes())

    zip_path = root / "Performances.zip"
    if zip_path.is_file():
        zinfo = {"archive": digest(zip_path.read_bytes()), "valid_zip": False, "entries": [], "sysex": []}
        with zipfile.ZipFile(zip_path) as zf:
            bad = zf.testzip()
            zinfo["valid_zip"] = bad is None
            zinfo["first_bad_member"] = bad
            for item in zf.infolist():
                row = {
                    "name": item.filename,
                    "compressed_size": item.compress_size,
                    "uncompressed_size": item.file_size,
                    "crc32": f"{item.CRC:08X}",
                    "compression": item.compress_type,
                    "is_dir": item.is_dir(),
                }
                zinfo["entries"].append(row)
                # Read only likely data files; never execute archive content.
                if not item.is_dir() and pathlib.PurePosixPath(item.filename).suffix.lower() in {".syx", ".sx", ".mid", ".midi"}:
                    payload = zf.read(item)
                    safe_name = re.sub(r"[^A-Za-z0-9._-]+", "_", pathlib.PurePosixPath(item.filename).name)
                    (out / "performances_zip" / safe_name).parent.mkdir(parents=True, exist_ok=True)
                    (out / "performances_zip" / safe_name).write_bytes(payload)
                    zinfo["sysex"].append(inspect_sysex(item.filename, payload))
        report["performances_zip"] = zinfo
        md += ["## Performances.zip", "", f"- ZIP integrity: **{'PASS' if zinfo['valid_zip'] else 'FAIL'}**",
               f"- Entries: **{len(zinfo['entries'])}**",
               f"- SysEx/MIDI-like members: **{len(zinfo['sysex'])}**", ""]
        for item in zinfo["entries"]:
            md.append(f"- `{item['name']}` — {item['uncompressed_size']} bytes, CRC32 {item['crc32']}")

    lha_path = root / "CS1xEdit12.lha"
    if lha_path.is_file():
        linfo = {"archive": digest(lha_path.read_bytes()), "entries": lha_header_listing(lha_path)}
        extracted = out / "cs1x_editor_lha"
        ok, log = safe_extract_lha(lha_path, extracted)
        linfo["extraction_ok"] = ok
        linfo["extract_log_tail"] = log
        extracted_files = []
        if ok:
            for p in sorted(extracted.rglob("*")):
                if p.is_file():
                    raw = p.read_bytes()
                    item = {"name": p.relative_to(extracted).as_posix(), **digest(raw)}
                    if p.suffix.lower() in {".sx", ".syx"}:
                        item["sysex"] = inspect_sysex(item["name"], raw)
                    extracted_files.append(item)
        linfo["extracted_files"] = extracted_files
        report["cs1x_editor_lha"] = linfo
        md += ["", "## CS1xEdit12.lha", "", f"- LHA entries in header: **{len(linfo['entries'])}**",
               f"- Extraction: **{'PASS' if ok else 'NOT AVAILABLE/FAILED'}**",
               f"- Extracted files: **{len(extracted_files)}**", ""]
        for item in linfo["entries"]:
            md.append(f"- `{item.get('name')}` — {item.get('original_size')} bytes ({item.get('method')})")

    (out / "asset_report.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    (out / "asset_report.md").write_text("\n".join(md) + "\n", encoding="utf-8")
    print(json.dumps({
        "source_files": report["source_files"],
        "zip_valid": report.get("performances_zip", {}).get("valid_zip"),
        "zip_entry_count": len(report.get("performances_zip", {}).get("entries", [])),
        "zip_sysex_count": len(report.get("performances_zip", {}).get("sysex", [])),
        "lha_entry_count": len(report.get("cs1x_editor_lha", {}).get("entries", [])),
        "lha_extraction_ok": report.get("cs1x_editor_lha", {}).get("extraction_ok"),
        "lha_extracted_count": len(report.get("cs1x_editor_lha", {}).get("extracted_files", [])),
    }, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
