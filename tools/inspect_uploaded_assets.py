#!/usr/bin/env python3
"""Inspect user-supplied CS1x SysEx and archives without changing source files."""
from __future__ import annotations
import argparse
import hashlib
import json
import pathlib
import shutil
import subprocess
import zlib
import zipfile
from collections import Counter, defaultdict


def digest(data: bytes) -> dict:
    return {"size": len(data), "crc32": f"{zlib.crc32(data) & 0xffffffff:08X}",
            "sha1": hashlib.sha1(data).hexdigest(), "sha256": hashlib.sha256(data).hexdigest()}


def split_sysex(data: bytes):
    messages, stray, pos = [], [], 0
    while pos < len(data):
        if data[pos] != 0xF0:
            stray.append({"offset": pos, "byte": data[pos]})
            pos += 1
            continue
        end = data.find(b"\xF7", pos + 1)
        if end < 0:
            stray.append({"offset": pos, "byte": data[pos]})
            break
        messages.append(data[pos:end + 1])
        pos = end + 1
    return messages, stray


def cs1x_checksum(message: bytes):
    # Only check Yamaha CS1x model 0x4B messages. Do not apply this to XG 0x4C.
    if len(message) < 12 or message[1] != 0x43 or message[3] != 0x4B:
        return None
    return (sum(message[5:-1]) & 0x7f) == 0


def inspect_sysex(name: str, data: bytes) -> dict:
    messages, stray = split_sysex(data)
    checked = [cs1x_checksum(m) for m in messages]
    checked = [v for v in checked if v is not None]
    return {
        "file": name, **digest(data), "message_count": len(messages),
        "model_id_counts": dict(Counter(f"{m[3]:02X}" for m in messages if len(m) > 3)),
        "message_lengths": [len(m) for m in messages],
        "cs1x_checksum_checked": len(checked),
        "cs1x_checksum_passed": sum(v is True for v in checked),
        "cs1x_checksum_failed": sum(v is False for v in checked),
        "stray_byte_count": len(stray),
        "stray_bytes_preview": stray[:10],
    }


def is_perf_header(m: bytes, slot=None) -> bool:
    prefix = bytes((0xf0, 0x43, 0x00, 0x4b, 0x00, 0x2e, 0x70))
    return len(m) >= 9 and m[:7] == prefix and (slot is None or m[7] == slot)


def parse_bank(name: str, data: bytes, source_type: str):
    messages, stray = split_sysex(data)
    start = next((i for i, m in enumerate(messages) if is_perf_header(m, 0)), None)
    if start is None:
        return None
    records = []
    for slot in range(128):
        group = messages[start + slot * 7:start + (slot + 1) * 7]
        if len(group) != 7 or not is_perf_header(group[0], slot):
            break
        payload = b"".join(group)
        name_raw = group[0][9:17]
        patch_name = "".join(chr(c) if 32 <= c < 127 else " " for c in name_raw).rstrip()
        checks = [cs1x_checksum(m) for m in group]
        checks = [v for v in checks if v is not None]
        records.append({
            "slot": slot, "name": patch_name, "raw_name_hex": name_raw.hex(),
            "size": len(payload), "sha256": hashlib.sha256(payload).hexdigest(),
            "message_lengths": [len(m) for m in group],
            "checksum_checked": len(checks),
            "checksum_failed": sum(v is False for v in checks),
            "valid": len(checks) == 7 and all(v is True for v in checks),
        })
    tail_start = start + len(records) * 7
    complete = len(records) == 128 and all(r["valid"] for r in records) and not stray
    return {
        "source": name, "source_type": source_type, **digest(data),
        "message_count": len(messages), "prefix_message_count": start,
        "performance_record_count": len(records),
        "trailing_message_count": max(0, len(messages) - tail_start),
        "record_size_counts": dict(Counter(str(r["size"]) for r in records)),
        "checksum_failures": sum(r["checksum_failed"] for r in records),
        "complete_128_slot_bank": complete, "records": records,
    }


def lha_headers(path: pathlib.Path):
    data, out, pos = path.read_bytes(), [], 0
    for _ in range(20000):
        if pos >= len(data) or data[pos] == 0:
            break
        h = data[pos]
        if pos + 22 > len(data):
            out.append({"offset": pos, "error": "truncated header"})
            break
        method = data[pos + 2:pos + 7].decode("ascii", "replace")
        packed = int.from_bytes(data[pos + 7:pos + 11], "little")
        original = int.from_bytes(data[pos + 11:pos + 15], "little")
        level = data[pos + 20]
        n = data[pos + 21] if level in (0, 1) else 0
        name = data[pos + 22:pos + 22 + n].decode("latin-1", "replace")
        out.append({"name": name, "method": method, "packed_size": packed,
                    "original_size": original, "level": level, "offset": pos})
        next_pos = pos + h + 2 + packed
        if next_pos <= pos or next_pos > len(data):
            out[-1]["error"] = "entry extends beyond archive"
            break
        pos = next_pos
    return out


def extract_lha(path: pathlib.Path, out_dir: pathlib.Path):
    exe = shutil.which("lha") or shutil.which("lhasa")
    if not exe:
        return False, "lha/lhasa not installed"
    out_dir.mkdir(parents=True, exist_ok=True)
    p = subprocess.run([exe, f"xw={out_dir}", str(path)], stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, text=True, timeout=120, check=False)
    return p.returncode == 0, p.stdout[-4000:]


def safe_zip_path(base: pathlib.Path, member: str):
    target = (base / pathlib.PurePosixPath(member)).resolve()
    if not target.is_relative_to(base.resolve()):
        raise ValueError(f"Unsafe ZIP path: {member}")
    return target



def inspect_tutorial_archive(path: pathlib.Path, out_dir: pathlib.Path) -> dict:
    info = {"archive": digest(path.read_bytes()), "valid_zip": False,
            "entry_count": 0, "files": [], "sysex_files": [],
            "performance_banks": [], "nested_archives": []}
    target_root = out_dir / "tutorial_disk"
    target_root.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(path) as archive:
        bad = archive.testzip()
        info["valid_zip"] = bad is None
        info["first_bad_member"] = bad
        info["entry_count"] = len(archive.infolist())
        for member in archive.infolist():
            if member.is_dir():
                continue
            name = member.filename
            target = safe_zip_path(target_root, name)
            target.parent.mkdir(parents=True, exist_ok=True)
            raw = archive.read(member)
            target.write_bytes(raw)
            suffix = pathlib.PurePosixPath(name).suffix.lower()
            row = {"name": name, "compressed_size": member.compress_size,
                   "uncompressed_size": member.file_size, "crc32": f"{member.CRC:08X}",
                   **digest(raw)}
            row["header_hex"] = raw[:32].hex(" ")
            row["header_ascii"] = "".join(chr(x) if 32 <= x < 127 else "." for x in raw[:32])
            if suffix in {".syx", ".sx", ".mid", ".midi"}:
                sx = inspect_sysex(name, raw)
                row["sysex"] = sx
                info["sysex_files"].append(sx)
                if suffix in {".syx", ".sx"}:
                    bank = parse_bank(name, raw, "tutorial-disk ZIP")
                    if bank:
                        info["performance_banks"].append(bank)
            elif suffix in {".zip", ".lha", ".lzh", ".adf", ".dms", ".img", ".ima"}:
                row["container_or_disk_image_candidate"] = True
                info["nested_archives"].append({"name": name, "suffix": suffix,
                                                 "size": len(raw), "header_hex": raw[:16].hex(" ")})
            else:
                row["container_or_disk_image_candidate"] = False
            if suffix in {".txt", ".md", ".nfo", ".readme", ".pfn", ".ini", ".cfg", ".html", ".htm"}:
                try:
                    row["text_preview"] = raw[:1200].decode("utf-8-sig")
                    row["text_encoding"] = "utf-8"
                except UnicodeDecodeError:
                    row["text_preview"] = raw[:1200].decode("latin-1", "replace")
                    row["text_encoding"] = "latin-1"
            info["files"].append(row)
    # A second pass identifies nested ZIP payloads while keeping extraction bounded.
    for nested in list(info["nested_archives"]):
        if nested["suffix"] != ".zip":
            continue
        nested_path = safe_zip_path(target_root, nested["name"])
        try:
            with zipfile.ZipFile(nested_path) as child:
                nested["valid_zip"] = child.testzip() is None
                nested["entry_count"] = len(child.infolist())
                nested["entries"] = [
                    {"name": x.filename, "size": x.file_size, "crc32": f"{x.CRC:08X}"}
                    for x in child.infolist() if not x.is_dir()
                ]
        except (zipfile.BadZipFile, OSError) as exc:
            nested["valid_zip"] = False
            nested["error"] = str(exc)
    return info


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", type=pathlib.Path, default=pathlib.Path("asset-review"))
    out = ap.parse_args().out
    out.mkdir(parents=True, exist_ok=True)
    root = pathlib.Path(".")
    report = {"source_files": {}, "performances_zip": {}, "cs1x_editor_lha": {},
              "performance_banks": [], "auxiliary_files": []}
    for filename in ("1550.syx", "Performances.zip", "CS1xEdit12.lha", "yamaha-cs1x-tutorial-disk-td01-cs1xye.zip"):
        p = root / filename
        if p.is_file():
            report["source_files"][filename] = digest(p.read_bytes())
    if (root / "1550.syx").is_file():
        report["source_files"]["1550.syx"]["sysex"] = inspect_sysex(
            "1550.syx", (root / "1550.syx").read_bytes())

    zp = root / "Performances.zip"
    if zp.is_file():
        z = {"archive": digest(zp.read_bytes()), "valid_zip": False, "entry_count": 0,
             "appledouble_sidecar_count": 0, "sysex_files": [], "auxiliary_files": []}
        with zipfile.ZipFile(zp) as archive:
            z["valid_zip"] = archive.testzip() is None
            z["entry_count"] = len(archive.infolist())
            for item in archive.infolist():
                if item.is_dir():
                    continue
                name = item.filename
                leaf = pathlib.PurePosixPath(name).name
                if name.startswith("__MACOSX/") or leaf.startswith("._"):
                    if pathlib.PurePosixPath(name).suffix.lower() == ".syx":
                        z["appledouble_sidecar_count"] += 1
                    continue
                suffix = pathlib.PurePosixPath(name).suffix.lower()
                if suffix in {".syx", ".sx", ".mid", ".midi", ".pfn", ".txt", ".mht", ".bank"}:
                    payload = archive.read(item)
                    target = safe_zip_path(out / "performances_zip", name)
                    target.parent.mkdir(parents=True, exist_ok=True)
                    target.write_bytes(payload)
                    if suffix in {".syx", ".sx", ".mid", ".midi"}:
                        z["sysex_files"].append(inspect_sysex(name, payload))
                    else:
                        info = {"name": name, **digest(payload)}
                        z["auxiliary_files"].append(info)
                        report["auxiliary_files"].append({"archive": "Performances.zip", **info})
        syx = z["sysex_files"]
        groups = defaultdict(list)
        for x in syx:
            groups[x["sha1"]].append(x["file"])
        z["unique_sysex_content_count"] = len(groups)
        z["duplicate_groups"] = [{"sha1": h, "files": paths} for h, paths in groups.items() if len(paths) > 1]
        z["size_counts"] = dict(Counter(str(x["size"]) for x in syx))
        z["message_count_counts"] = dict(Counter(str(x["message_count"]) for x in syx))
        z["complete_single_performance_count"] = sum(x["message_count"] == 7 for x in syx)
        z["unparsed_extension_count"] = sum(x["message_count"] == 0 for x in syx)
        z["partial_or_nonstandard_count"] = sum(x["message_count"] not in (0, 7, 910) for x in syx)
        z["single_performance_checksum_pass_count"] = sum(
            x["message_count"] == 7 and x["cs1x_checksum_checked"] == 7 and x["cs1x_checksum_failed"] == 0 for x in syx)
        z["single_performance_checksum_fail_count"] = sum(
            x["message_count"] == 7 and x["cs1x_checksum_failed"] > 0 for x in syx)
        unique_banks = {}
        for x in syx:
            if x["size"] != 40737:
                continue
            path = safe_zip_path(out / "performances_zip", x["file"])
            if not path.is_file():
                continue
            sha = x["sha256"]
            if sha not in unique_banks:
                bank = parse_bank(x["file"], path.read_bytes(), "Performances.zip")
                if bank:
                    bank["duplicate_paths"] = []
                    unique_banks[sha] = bank
            else:
                unique_banks[sha]["duplicate_paths"].append(x["file"])
        report["performance_banks"].extend(unique_banks.values())
        report["performances_zip"] = z

    lp = root / "CS1xEdit12.lha"
    if lp.is_file():
        l = {"archive": digest(lp.read_bytes()), "entries": lha_headers(lp)}
        extracted = out / "cs1x_editor_lha"
        ok, log = extract_lha(lp, extracted)
        l["extraction_ok"], l["extract_log_tail"] = ok, log
        files = []
        if ok:
            for p in sorted(extracted.rglob("*")):
                if not p.is_file():
                    continue
                rel, raw = p.relative_to(extracted).as_posix(), p.read_bytes()
                info = {"name": rel, **digest(raw)}
                if p.suffix.lower() in {".sx", ".syx"}:
                    info["sysex"] = inspect_sysex(rel, raw)
                elif p.suffix.lower() == ".bank":
                    bank = parse_bank(rel, raw, "CS1xEdit12.lha")
                    if bank:
                        report["performance_banks"].append(bank)
                if p.suffix.lower() in {".pfn", ".txt", ".mht"}:
                    report["auxiliary_files"].append({"archive": "CS1xEdit12.lha", **info})
                files.append(info)
        l["extracted_files"] = files
        l["bank_file_count"] = sum(x["name"].lower().endswith(".bank") for x in files)
        l["individual_performance_file_count"] = sum(
            pathlib.PurePosixPath(x["name"]).suffix.lower() in {".sx", ".syx"} for x in files)
        l["individual_performance_checksum_pass_count"] = sum(
            x.get("sysex", {}).get("message_count") == 7
            and x.get("sysex", {}).get("cs1x_checksum_checked") == 7
            and x.get("sysex", {}).get("cs1x_checksum_failed") == 0 for x in files)
        report["cs1x_editor_lha"] = l


    tutorial_path = root / "yamaha-cs1x-tutorial-disk-td01-cs1xye.zip"
    if tutorial_path.is_file():
        tutorial = inspect_tutorial_archive(tutorial_path, out)
        report["tutorial_disk_zip"] = tutorial
        report["performance_banks"].extend(tutorial["performance_banks"])

    unique_records = {}
    for bank in report["performance_banks"]:
        for rec in bank["records"]:
            h = rec["sha256"]
            if h not in unique_records:
                unique_records[h] = {"name": rec["name"], "size": rec["size"], "sha256": h, "origins": []}
            unique_records[h]["origins"].append({
                "bank": bank["source"], "source_type": bank["source_type"], "slot": rec["slot"]})
    report["performance_bank_count"] = len(report["performance_banks"])
    report["performance_bank_record_copies"] = sum(b["performance_record_count"] for b in report["performance_banks"])
    report["performance_catalog_unique_records"] = len(unique_records)
    report["performance_bank_all_complete"] = all(
        b["complete_128_slot_bank"] for b in report["performance_banks"])
    (out / "performance_catalog.json").write_text(
        json.dumps(sorted(unique_records.values(), key=lambda x: (x["name"], x["sha256"])), indent=2),
        encoding="utf-8")
    (out / "asset_report.json").write_text(json.dumps(report, indent=2), encoding="utf-8")

    md = [
        "# Uploaded Yamaha CS1x asset review", "",
        f"- ZIP valid: {report.get('performances_zip', {}).get('valid_zip')}",
        f"- ZIP entries: {report.get('performances_zip', {}).get('entry_count')}",
        f"- Non-sidecar SysEx files: {len(report.get('performances_zip', {}).get('sysex_files', []))}",
        f"- Unique SysEx files by SHA-1: {report.get('performances_zip', {}).get('unique_sysex_content_count')}",
        f"- Single Performance files with all checksums valid: {report.get('performances_zip', {}).get('single_performance_checksum_pass_count')}",
        f"- Single Performance files with checksum failures: {report.get('performances_zip', {}).get('single_performance_checksum_fail_count')}",
        f"- LHA extracted: {report.get('cs1x_editor_lha', {}).get('extraction_ok')}",
        f"- LHA bank files: {report.get('cs1x_editor_lha', {}).get('bank_file_count')}",
        f"- LHA individual performances: {report.get('cs1x_editor_lha', {}).get('individual_performance_file_count')}",
        f"- Complete bank sources: {report['performance_bank_count']}",
        f"- Performance record copies: {report['performance_bank_record_copies']}",
        f"- Unique performance payloads by SHA-256: {report['performance_catalog_unique_records']}",
        f"- All bank sources contain 128 sequential checksum-valid records: {report['performance_bank_all_complete']}",
        f"- Auxiliary PFN/TXT/MHT files: {len(report['auxiliary_files'])}",
        "", "Full paths and hashes are in asset_report.json. Extracted content is preserved under performances_zip/ and cs1x_editor_lha/."
    ]
    (out / "asset_report.md").write_text("\n".join(md) + "\n", encoding="utf-8")
    print(json.dumps({
        "zip_valid": report.get("performances_zip", {}).get("valid_zip"),
        "zip_entries": report.get("performances_zip", {}).get("entry_count"),
        "zip_sysex_files": len(report.get("performances_zip", {}).get("sysex_files", [])),
        "zip_unique_sysex": report.get("performances_zip", {}).get("unique_sysex_content_count"),
        "zip_checksum_pass": report.get("performances_zip", {}).get("single_performance_checksum_pass_count"),
        "zip_checksum_fail": report.get("performances_zip", {}).get("single_performance_checksum_fail_count"),
        "lha_extracted": report.get("cs1x_editor_lha", {}).get("extraction_ok"),
        "lha_banks": report.get("cs1x_editor_lha", {}).get("bank_file_count"),
        "lha_individual": report.get("cs1x_editor_lha", {}).get("individual_performance_file_count"),
        "bank_count": report["performance_bank_count"],
        "record_copies": report["performance_bank_record_copies"],
        "unique_records": report["performance_catalog_unique_records"],
        "all_banks_valid": report["performance_bank_all_complete"],
        "auxiliary_files": len(report["auxiliary_files"]),
    }, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
