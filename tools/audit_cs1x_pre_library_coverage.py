#!/usr/bin/env python3
"""Cross-check factory CS1x PRE selectors against archived full banks and current snapshots."""
from __future__ import annotations
import argparse, hashlib, json, pathlib, sys, zipfile
from collections import Counter, defaultdict
from typing import Any

try:
    from tools.verify_cs1x_factory_preset_bank import BankError, parse_bank, parse_pre_voice_catalog, split_record
except ModuleNotFoundError:
    from verify_cs1x_factory_preset_bank import BankError, parse_bank, parse_pre_voice_catalog, split_record

RECORD_SIZE = 317
BANK_SIZE = 128 * RECORD_SIZE
SYX_BANK_SIZE = 40737


class AuditError(ValueError):
    pass


def split_sysex(data: bytes) -> list[bytes]:
    packets, pos = [], 0
    while pos < len(data):
        if data[pos] != 0xF0:
            raise AuditError(f"non-SysEx byte at stream offset 0x{pos:X}")
        end = data.find(b"\xF7", pos + 1)
        if end < 0:
            raise AuditError(f"unterminated SysEx at stream offset 0x{pos:X}")
        packets.append(data[pos:end + 1])
        pos = end + 1
    return packets


def normalize_bank_blob(raw: bytes, source_name: str) -> bytes:
    if len(raw) == BANK_SIZE:
        return raw
    if len(raw) != SYX_BANK_SIZE:
        raise AuditError(f"{source_name}: expected 40,576-byte bank or 40,737-byte EASYSOUNDS stream, got {len(raw)}")
    packets = split_sysex(raw)
    if len(packets) != 910:
        raise AuditError(f"{source_name}: expected 910 SysEx messages, got {len(packets)}")
    for index, packet in enumerate(packets[:12]):
        if len(packet) != 9 or packet[0] != 0xF0 or packet[-1] != 0xF7:
            raise AuditError(f"{source_name}: malformed EASYSOUNDS prefix message {index}")
    setup = packets[12]
    if (len(setup) != 18
            or setup[1:9] != bytes((0x43, 0x00, 0x4C, 0x00, 0x07, 0x00, 0x00, 0x00))
            or ((sum(setup[5:-2]) + setup[-2]) & 0x7F) != 0):
        raise AuditError(f"{source_name}: invalid setup SysEx message")
    trailer = packets[-1]
    if (len(trailer) != 35 or trailer[5] != 0x18
            or trailer[6:9] != bytes((0x50, 0, 0))
            or ((sum(trailer[5:-2]) + trailer[-2]) & 0x7F) != 0):
        raise AuditError(f"{source_name}: invalid EASYSOUNDS trailer message")
    middle = b"".join(packets[13:-1])
    if len(middle) != BANK_SIZE:
        raise AuditError(f"{source_name}: extracted bank body is {len(middle)} bytes")
    return middle


def payload_selector(payload: bytes) -> tuple[int, int, int]:
    if len(payload) != 41:
        raise AuditError("layer payload is not 41 bytes")
    return payload[0], payload[1], payload[2] + 1


def factory_layers(bank_data: bytes) -> dict[tuple[int, int, int], dict[str, Any]]:
    try:
        entries = parse_bank(bank_data)
    except BankError as exc:
        raise AuditError(f"factory Preset bank check failed: {exc}") from exc
    result = {}
    for slot in range(128):
        packets = split_record(bank_data[slot * 317:(slot + 1) * 317], slot)
        for layer_index, packet in enumerate(packets[3:]):
            payload = packet[9:-2]
            if payload[22] == 0:
                continue
            key = payload_selector(payload)
            if key in result:
                raise AuditError(f"duplicate factory PRE selector {key}")
            result[key] = {
                "payload": payload, "slot": slot + 1,
                "performance_name": entries[slot]["performance_name"],
                "layer": layer_index + 1,
            }
    return result


def parse_library_banks(zip_path: pathlib.Path, factory_bank_sha: str):
    rows: dict[tuple[int, int, int], list[dict[str, Any]]] = defaultdict(list)
    record_hashes: set[str] = set()
    total_slots = unique_records = active_layers = 0
    bank_summaries = []
    with zipfile.ZipFile(zip_path) as zf:
        manifest = json.loads(zf.read("manifest.json"))
        banks = manifest.get("banks")
        if not isinstance(banks, list) or not banks:
            raise AuditError("performance library ZIP manifest has no banks array")
        for bank in banks:
            bank_id = int(bank["id"])
            raw = zf.read(bank["file"])
            if len(raw) != int(bank["size"]):
                raise AuditError(f"{bank['file']}: manifest size mismatch")
            if hashlib.sha256(raw).hexdigest() != bank["sha256"]:
                raise AuditError(f"{bank['file']}: manifest SHA-256 mismatch")
            if bank_id == 10 or bank["sha256"] == factory_bank_sha:
                continue
            normalized = normalize_bank_blob(raw, bank["file"])
            manifest_records = bank.get("records")
            if not isinstance(manifest_records, list) or len(manifest_records) != 128:
                raise AuditError(f"{bank['file']}: manifest must contain 128 record references")
            if int(bank.get("slot_count", 128)) != 128:
                raise AuditError(f"{bank['file']}: manifest slot_count is not 128")
            active_for_bank = unique_for_bank = 0
            for slot in range(128):
                total_slots += 1
                record = normalized[slot * RECORD_SIZE:(slot + 1) * RECORD_SIZE]
                digest = hashlib.sha256(record).hexdigest()
                if digest != manifest_records[slot].get("sha256"):
                    raise AuditError(f"{bank['file']} slot {slot + 1}: record SHA-256 disagrees with manifest")
                if digest in record_hashes:
                    continue
                record_hashes.add(digest)
                unique_records += 1
                unique_for_bank += 1
                packets = split_record(record, slot)
                name = packets[0][9:17].decode("ascii", "replace").strip()
                for layer_index, packet in enumerate(packets[3:]):
                    payload = packet[9:-2]
                    if payload[22] == 0:
                        continue
                    active_for_bank += 1
                    key = payload_selector(payload)
                    if key[0] != 0x3F:
                        continue
                    rows[key].append({
                        "source_kind": "performance_bank",
                        "bank_id": bank_id,
                        "bank_source": bank["source"],
                        "bank_file": bank["file"],
                        "record_sha256": digest,
                        "slot": slot + 1,
                        "performance_name": name,
                        "layer": layer_index + 1,
                        "payload": payload,
                    })
            active_layers += active_for_bank
            bank_summaries.append({
                "bank_id": bank_id,
                "source": bank["source"],
                "file": bank["file"],
                "raw_bytes": len(raw),
                "unique_records_after_global_dedup": unique_for_bank,
                "active_layers_in_new_unique_records": active_for_bank,
            })
    lsb_counts = Counter(key[1] for key in rows)
    return rows, {
        "non_factory_bank_sources": len(bank_summaries),
        "bank_slot_occurrences": total_slots,
        "unique_bank_records_after_sha256_dedup": unique_records,
        "active_layers_in_unique_bank_records": active_layers,
        "unique_msb_0x3f_selectors": len(rows),
        "unique_msb_0x3f_selectors_by_lsb": {str(k): v for k, v in sorted(lsb_counts.items())},
    }, bank_summaries


def add_current_catalog(rows, catalog_path: pathlib.Path | None) -> dict[str, Any]:
    if catalog_path is None:
        return {
            "strict_snapshots":0, "unique_source_hashes":0,
            "current_msb_0x3f_selectors":0,
            "current_msb_0x3f_active_layer_rows":0,
        }
    catalog_bytes = catalog_path.read_bytes()
    catalog = json.loads(catalog_bytes)
    if catalog.get("format") != "CS1X_CURRENT_PERFORMANCE_COLLECTION_V1":
        raise AuditError("Current Performance catalog format mismatch")
    snapshots = catalog.get("strict_valid_performances", [])
    seen: set[str] = set()
    unique = layer_rows = enabled_layer_rows = active_pre_rows = 0
    for snapshot in snapshots:
        source = snapshot.get("source") or {}
        digest = source.get("sha256")
        if not isinstance(digest, str) or len(digest) != 64:
            raise AuditError("Current Performance snapshot missing SHA-256")
        try:
            int(digest, 16)
        except ValueError as exc:
            raise AuditError("Current Performance source SHA-256 is not hexadecimal") from exc
        digest = digest.lower()
        if digest in seen:
            continue
        seen.add(digest)
        unique += 1
        filename = str(source.get("file", ""))
        name = str((snapshot.get("capture") or {}).get("decoded_name", ""))
        layers = snapshot.get("layers", [])
        if len(layers) != 4:
            raise AuditError(f"{filename}: expected four layer records")
        for layer in layers:
            layer_rows += 1
            try:
                payload = bytes.fromhex(layer["raw_payload_hex"])
            except (KeyError, ValueError, TypeError) as exc:
                raise AuditError(f"{filename}: invalid raw layer payload") from exc
            key = payload_selector(payload)
            declared = (
                int(layer.get("voice_bank_msb", -1)),
                int(layer.get("voice_bank_lsb", -1)),
                int(layer.get("program_number_data_list_1_based", -1)),
            )
            if key != declared:
                raise AuditError(f"{filename}: parsed selector disagrees with raw payload")
            enabled = bool(layer.get("enabled", False))
            if enabled != (payload[22] != 0):
                raise AuditError(f"{filename}: enabled flag disagrees with raw layer payload")
            enabled_layer_rows += int(enabled)
            if not enabled or key[0] != 0x3F:
                continue
            active_pre_rows += 1
            rows.setdefault(key, []).append({
                "source_kind":"current_capture", "source_sha256":digest,
                "source_file":filename, "performance_name":name,
                "slot":None, "layer":int(layer.get("layer", 0)), "payload":payload,
            })
    current_keys = {
        key for key, values in rows.items()
        if any(value["source_kind"] == "current_capture" for value in values)
    }
    return {
        "strict_snapshots":len(snapshots),
        "unique_source_hashes":unique,
        "duplicate_snapshot_occurrences_removed":len(snapshots)-unique,
        "unique_snapshot_layer_rows":layer_rows,
        "unique_snapshot_enabled_layer_rows":enabled_layer_rows,
        "current_msb_0x3f_active_layer_rows":active_pre_rows,
        "current_msb_0x3f_selectors":len(current_keys),
        "catalog_sha256":hashlib.sha256(catalog_bytes).hexdigest(),
    }


def summarize_voice_catalog(archive_rows, pre00_count, pre_bank_rows, pre12_count, no_sound_rows):
    observed_by_lsb = Counter(key[1] for key in archive_rows)
    catalogue_by_lsb = Counter(bank for bank, _program in pre_bank_rows)
    missing = []
    documented_observed = resolved = known_no_sound = 0
    outside_range = {}
    for key, rows in sorted(archive_rows.items()):
        bank, program = key[1], key[2]
        if bank == 0:
            documented_observed += 1
            named = 1 <= program <= pre00_count
        elif 1 <= bank <= 11:
            documented_observed += 1
            named = (bank, program) in pre_bank_rows
        elif bank == 12:
            documented_observed += 1
            named = 1 <= program <= pre12_count
        else:
            outside_range[bank] = outside_range.get(bank, 0) + 1
            continue
        silent = bank in range(1, 12) and (bank, program) in no_sound_rows
        if named:
            resolved += 1
        elif silent:
            known_no_sound += 1
        else:
            missing.append({
                "bank_lsb":bank,
                "program_number":program,
                "source_files":sorted({r.get("bank_file",r.get("source_file","")) for r in rows})[:8],
            })
    accounted = resolved + known_no_sound
    return {
        "pre00_name_count":pre00_count,
        "pre01_to_pre11_catalog_entries":len(pre_bank_rows),
        "pre12_drum_name_count":pre12_count,
        "explicit_pre_no_sound_selector_count":len(no_sound_rows),
        "archive_selectors_in_documented_pre00_to_pre12":documented_observed,
        "archive_selectors_resolved_by_voice_map":resolved,
        "archive_selectors_known_no_sound":known_no_sound,
        "archive_voice_name_coverage_percent":round(100*resolved/documented_observed,2) if documented_observed else 0.0,
        "archive_selector_accounting_percent":round(100*accounted/documented_observed,2) if documented_observed else 0.0,
        "archive_selectors_missing_from_voice_map":len(missing),
        "missing_selectors":missing,
        "archive_selectors_outside_documented_pre_lsb_0_to_12":dict(sorted(outside_range.items())),
        "archive_selectors_by_lsb":dict(sorted(observed_by_lsb.items())),
        "catalogue_entries_by_lsb":dict(sorted(catalogue_by_lsb.items())),
    }


def analyze(factory, archive_rows, library_summary, bank_summaries, current_summary, voice_catalog_summary=None):
    factory_keys = set(factory)
    archive_keys = set(archive_rows)
    overlap = factory_keys & archive_keys
    exact_rows = 0
    exact_selectors = []
    per_bank: dict[int, dict[str, int]] = {}
    selector_rows = []
    for key in sorted(factory_keys):
        ref = factory[key]
        rows = archive_rows.get(key, [])
        exact = [row for row in rows if row["payload"] == ref["payload"]]
        exact_rows += len(exact)
        if exact:
            exact_selectors.append({
                "bank_lsb": key[1], "program_number": key[2],
                "factory_slot": ref["slot"], "exact_rows": len(exact),
                "sources": sorted({row.get("bank_file", row.get("source_file", "")) for row in exact}),
            })
        stats = per_bank.setdefault(key[1], {"factory_selectors": 0, "archive_examples": 0, "exact_matches": 0})
        stats["factory_selectors"] += 1
        stats["archive_examples"] += int(bool(rows))
        stats["exact_matches"] += len(exact)
        selector_rows.append({
            "bank_msb": key[0], "bank_lsb": key[1], "program_number": key[2],
            "factory_slot": ref["slot"], "factory_name": ref["performance_name"],
            "archive_rows": len(rows),
            "archive_unique_payloads": len({row["payload"] for row in rows}),
            "exact_factory_payload_matches": len(exact),
            "sources": sorted({row.get("bank_file", row.get("source_file", "")) for row in rows}),
        })
    return {
        "format": "CS1X_FACTORY_PRE_LIBRARY_COVERAGE_V1",
        "library_archive_summary": library_summary,
        "current_catalog_summary": current_summary,
        "voice_catalog_coverage": voice_catalog_summary or {},
        "combined_summary": {
            "factory_active_pre_selectors": len(factory),
            "selectors_with_archive_examples": len(overlap),
            "selectors_without_examples": len(factory_keys - archive_keys),
            "coverage_percent": round(100 * len(overlap) / len(factory), 2),
            "combined_msb_0x3f_selectors_in_archives": len(archive_keys),
            "exact_factory_payload_match_rows": exact_rows,
            "selectors_with_exact_factory_payload_match": len(exact_selectors),
            "exact_match_details": exact_selectors,
            "coverage_by_pre_lsb": {str(key): value for key, value in sorted(per_bank.items())},
        },
        "library_bank_sources": bank_summaries,
        "factory_selectors": selector_rows,
        "interpretation_boundary": [
            "Full-bank records are deduplicated by exact 317-byte record SHA-256; current snapshots are deduplicated by whole-file source SHA-256.",
            "Only active layer selectors with Bank MSB 0x3F are grouped. LSB values are retained as raw selector values; PRE labels are assigned only to documented LSB 0..11.",
            "A matching selector or layer payload does not expose the underlying AWM2 voice element directory, Wave IDs, sample offsets, or SWP00 register setup.",
            "Archive coverage is evidence of selectors being used in a Performance collection; it is not proof of physical CS1x Wave ROM address mappings.",
        ],
    }


def render_markdown(report):
    summary = report["combined_summary"]
    labels = {0: "PRE00", 1: "PRE01", 2: "PRE02", 3: "PRE03"}
    lines = [
        "# CS1x factory PRE selector coverage from archived Performance banks", "",
        f"- Factory active PRE selectors: **{summary['factory_active_pre_selectors']}**",
        f"- Selectors represented by archive/current snapshots: **{summary['selectors_with_archive_examples']} ({summary['coverage_percent']}%)**",
        f"- Selectors without examples: **{summary['selectors_without_examples']}**",
        f"- Byte-identical 41-byte factory layer payload matches: **{summary['exact_factory_payload_match_rows']} across {summary['selectors_with_exact_factory_payload_match']} selectors**",
        f"- Archived selectors resolved to named voices in PRE00-PRE12: **{report['voice_catalog_coverage']['archive_selectors_resolved_by_voice_map']} / {report['voice_catalog_coverage']['archive_selectors_in_documented_pre00_to_pre12']}** ({report['voice_catalog_coverage']['archive_voice_name_coverage_percent']}%)",
        f"- Archived selectors explicitly classified No Sound: **{report['voice_catalog_coverage']['archive_selectors_known_no_sound']}**",
        f"- Unresolved documented PRE selectors: **{report['voice_catalog_coverage']['archive_selectors_missing_from_voice_map']}**",
        f"- Selectors outside documented PRE00-PRE12 banks: **{report['voice_catalog_coverage']['archive_selectors_outside_documented_pre_lsb_0_to_12']}**",
        "", "## Coverage by factory bank", "",
        "| Bank | Factory selectors | Archive examples | Exact matches |",
        "|---|---:|---:|---:|",
    ]
    for bank, stats in sorted(summary["coverage_by_pre_lsb"].items(), key=lambda item: int(item[0])):
        label = labels.get(int(bank), f"LSB 0x{int(bank):02X}")
        lines.append(f"| {label} | {stats['factory_selectors']} | {stats['archive_examples']} | {stats['exact_matches']} |")
    lines.extend(["", "## Exact factory payload matches", "",
                  "| Bank | Program | Factory slot | Source(s) |",
                  "|---|---:|---:|---|"])
    for match in summary["exact_match_details"]:
        bank = labels.get(match["bank_lsb"], f"LSB 0x{match['bank_lsb']:02X}")
        lines.append(f"| {bank} | {match['program_number']} | {match['factory_slot']} | {'; '.join(match['sources'])} |")
    lines.extend([
        "", "## Limitations", "",
        "Coverage means that a PRE bank/program selector appears in at least one supplied full Performance bank or strict Current Performance snapshot. It does not recover the underlying AWM2 element count, Wave IDs, key/velocity zones, sample addresses, loop points or SWP00 register profiles. Those still require CS1x IC15 host-ROM evidence and verified Wave ROM captures.", "",
    ])
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--library-zip", required=True, type=pathlib.Path)
    parser.add_argument("--factory-bank", required=True, type=pathlib.Path)
    parser.add_argument("--current-catalog", type=pathlib.Path)
    parser.add_argument("--json-report", required=True, type=pathlib.Path)
    parser.add_argument("--markdown", type=pathlib.Path)
    args = parser.parse_args()
    try:
        bank = args.factory_bank.read_bytes()
        factory = factory_layers(bank)
        archive, library_summary, bank_summaries = parse_library_banks(
            args.library_zip, hashlib.sha256(bank).hexdigest()
        )
        current_summary = add_current_catalog(archive, args.current_catalog)
        voice_map_path = pathlib.Path(__file__).resolve().parents[1] / "src" / "voice_map.cpp"
        voice_map_source = voice_map_path.read_text(encoding="utf-8")
        pre00_count, pre_bank_rows, pre12_count, no_sound_rows = parse_pre_voice_catalog(voice_map_source)
        voice_catalog = summarize_voice_catalog(
            archive, pre00_count, pre_bank_rows, pre12_count, no_sound_rows
        )
        report = analyze(factory, archive, library_summary, bank_summaries, current_summary, voice_catalog)
        args.json_report.parent.mkdir(parents=True, exist_ok=True)
        args.json_report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        if args.markdown:
            args.markdown.parent.mkdir(parents=True, exist_ok=True)
            args.markdown.write_text(render_markdown(report), encoding="utf-8")
        print(json.dumps(report["combined_summary"], indent=2))
        return 0
    except (OSError, zipfile.BadZipFile, json.JSONDecodeError, KeyError, ValueError, AuditError) as exc:
        print(f"CS1x factory PRE library audit failed: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
