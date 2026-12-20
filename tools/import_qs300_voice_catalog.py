#!/usr/bin/env python3
"""Extract validated QS300 Voice SysEx records from the community workbook.

Accepts an .xlsx workbook directly or qs300Voices.zip containing the original
.xls workbook (the latter requires xlrd 2.x). Exports metadata only.
"""
from __future__ import annotations
import argparse
import hashlib
import json
import pathlib
import re
import zipfile

VOICE_SHEET = "QS300 Voices Manager"
DATA_START_ROW = 3
SYSEX_COLUMN = 8
VOICE_COMMON_BYTES = 61
ELEMENT_BYTES = 80
VOICE_DATA_BYTES = 381
SYSEX_BYTES = 392
MODEL_ID = 0x4B


class VoiceImportError(ValueError):
    pass


def _open_rows(path: pathlib.Path):
    if path.suffix.lower() == ".xlsx":
        try:
            from openpyxl import load_workbook
        except ImportError as exc:
            raise VoiceImportError("openpyxl is required for .xlsx input") from exc
        wb = load_workbook(path, data_only=True, read_only=True)
        if VOICE_SHEET not in wb.sheetnames:
            raise VoiceImportError(f"workbook has no {VOICE_SHEET!r} sheet")
        return wb, wb[VOICE_SHEET].iter_rows(min_row=DATA_START_ROW + 1, values_only=True)
    if path.suffix.lower() == ".xls":
        try:
            import xlrd
        except ImportError as exc:
            raise VoiceImportError("Install xlrd 2.x to read legacy .xls workbooks") from exc
        wb = xlrd.open_workbook(str(path), on_demand=True)
        try:
            sheet = wb.sheet_by_name(VOICE_SHEET)
        except xlrd.XLRDError as exc:
            raise VoiceImportError(f"workbook has no {VOICE_SHEET!r} sheet") from exc
        return wb, (sheet.row_values(i) for i in range(DATA_START_ROW, sheet.nrows))
    raise VoiceImportError("input must be .xlsx, .xls, or a ZIP containing one of them")


def _read_source(path: pathlib.Path) -> tuple[pathlib.Path, dict]:
    if path.suffix.lower() in (".xls", ".xlsx"):
        raw = path.read_bytes()
        return path, {"workbook": path.name, "workbook_sha256": hashlib.sha256(raw).hexdigest()}
    if zipfile.is_zipfile(path):
        with zipfile.ZipFile(path) as archive:
            candidates = [
                n for n in archive.namelist()
                if pathlib.PurePosixPath(n).suffix.lower() in (".xls", ".xlsx")
            ]
            if len(candidates) != 1:
                raise VoiceImportError(
                    f"ZIP must contain exactly one .xls/.xlsx workbook; found {len(candidates)}"
                )
            member = candidates[0]
            raw = archive.read(member)
            suffix = pathlib.PurePosixPath(member).suffix.lower()
            temp = pathlib.Path(f"/tmp/qs300-voice-source{suffix}")
            temp.write_bytes(raw)
            return temp, {
                "archive": path.name,
                "member": member,
                "member_sha256": hashlib.sha256(raw).hexdigest(),
            }
    raise VoiceImportError("input is not a workbook or supported ZIP archive")


def parse_voice_sysex(hex_text: str, *, workbook_name: str = "",
                      original_bank: str = "", default_program: int | None = None,
                      waveform_labels: list[str | None] | None = None) -> dict:
    compact = re.sub(r"\s+", "", hex_text or "")
    if not compact or len(compact) % 2:
        raise VoiceImportError("empty or odd-length SysEx hex string")
    try:
        msg = bytes.fromhex(compact)
    except ValueError as exc:
        raise VoiceImportError("SysEx contains non-hexadecimal text") from exc
    if len(msg) != SYSEX_BYTES or msg[0] != 0xF0 or msg[-1] != 0xF7:
        raise VoiceImportError(f"expected a {SYSEX_BYTES}-byte QS300 voice SysEx frame")
    if msg[1] != 0x43 or msg[3] != MODEL_ID:
        raise VoiceImportError("SysEx manufacturer/model does not identify QS300")
    declared_length = (msg[4] << 7) | msg[5]
    if declared_length != VOICE_DATA_BYTES:
        raise VoiceImportError(
            f"QS300 voice block length is {declared_length}, expected {VOICE_DATA_BYTES}"
        )
    if any(x > 0x7F for x in msg[1:-1]):
        raise VoiceImportError("QS300 data bytes must be 7-bit values")
    if sum(msg[4:-1]) & 0x7F:
        raise VoiceImportError("QS300 SysEx checksum is invalid")

    data = msg[9:-2]
    common = data[:VOICE_COMMON_BYTES]
    common_name = common[:8].decode("ascii", "replace").rstrip(" \x00")
    switch = common[11]
    elements = []
    for index in range(4):
        if not (switch & (1 << index)):
            continue
        e = data[VOICE_COMMON_BYTES + index * ELEMENT_BYTES:
                 VOICE_COMMON_BYTES + (index + 1) * ELEMENT_BYTES]
        key_low, key_high = e[2], e[3]
        velocity_low, velocity_high = e[4], e[5]
        if key_low > key_high or velocity_low > velocity_high:
            raise VoiceImportError(f"element {index + 1} has an inverted key/velocity range")
        elements.append({
            "element": index + 1,
            "wave_number": (e[0] << 7) | e[1],
            "key_low": key_low,
            "key_high": key_high,
            "velocity_low": velocity_low,
            "velocity_high": velocity_high,
            "note_shift_raw": e[15],
            "note_shift_centered": e[15] - 64,
            "detune_raw": e[16],
            "detune_centered": e[16] - 64,
            "address_offset_raw": (e[77] << 7) | e[78],
            "element_bytes_sha256": hashlib.sha256(e).hexdigest(),
        })
    if len(elements) != (switch & 0x0F).bit_count():
        raise VoiceImportError("QS300 element switch did not produce the expected active elements")
    return {
        "name": common_name or workbook_name.strip(),
        "workbook_name": workbook_name.strip(),
        "original_bank": original_bank,
        "default_program": default_program,
        "device_number": msg[2],
        "start_address_7bit": list(msg[6:9]),
        "element_switch_raw": switch,
        "active_element_count": len(elements),
        "waveform_labels": waveform_labels or [],
        "elements": elements,
        "source_sysex_sha256": hashlib.sha256(msg).hexdigest(),
    }


def import_workbook(path: pathlib.Path) -> dict:
    source_path, source_meta = _read_source(path)
    wb, rows = _open_rows(source_path)
    voices, invalid = [], []
    try:
        for row_index, row in enumerate(rows, start=DATA_START_ROW + 1):
            if len(row) <= SYSEX_COLUMN or not row[SYSEX_COLUMN]:
                continue
            workbook_name = str(row[0] or "").strip()
            original_bank = str(row[1] or "").strip()
            default_program = int(row[2]) if isinstance(row[2], (int, float)) else None
            labels = [str(x).strip() if x not in (None, "") else None for x in row[4:8]]
            try:
                voice = parse_voice_sysex(
                    str(row[SYSEX_COLUMN]), workbook_name=workbook_name,
                    original_bank=original_bank, default_program=default_program,
                    waveform_labels=labels,
                )
                voice["workbook_row"] = row_index
                voices.append(voice)
            except (VoiceImportError, ValueError) as exc:
                invalid.append({"row": row_index, "name": workbook_name, "error": str(exc)})
    finally:
        close = getattr(wb, "close", None)
        if close:
            close()
    active = [e for voice in voices for e in voice["elements"]]
    wave_numbers = sorted({e["wave_number"] for e in active})
    return {
        "schema": "qs300_voice_catalog_v1",
        "status": "metadata-only QS300 voice catalogue",
        "source": source_meta,
        "summary": {
            "voice_count": len(voices),
            "invalid_records": len(invalid),
            "active_element_count": len(active),
            "wave_number_count": len(wave_numbers),
            "wave_numbers": wave_numbers,
            "element_count_distribution": {
                str(n): sum(v["active_element_count"] == n for v in voices)
                for n in range(1, 5)
            },
        },
        "invalid_records": invalid,
        "voices": voices,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=pathlib.Path, help="qs300Voices.zip, .xls or .xlsx")
    parser.add_argument("--json-out", type=pathlib.Path, required=True)
    args = parser.parse_args()
    try:
        result = import_workbook(args.input)
    except (OSError, zipfile.BadZipFile, VoiceImportError) as exc:
        parser.error(str(exc))
    args.json_out.parent.mkdir(parents=True, exist_ok=True)
    args.json_out.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(result["summary"], indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
