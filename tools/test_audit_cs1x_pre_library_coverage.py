import hashlib
import json
import pathlib
import tempfile
import unittest
import zipfile

try:
    from tools.audit_cs1x_pre_library_coverage import (
        AuditError, add_current_catalog, analyze, normalize_bank_blob, parse_library_banks, summarize_voice_catalog,
    )
except ModuleNotFoundError:
    from audit_cs1x_pre_library_coverage import (
        AuditError, analyze, normalize_bank_blob, parse_library_banks, summarize_voice_catalog,
    )


def packet(count, address, slot, low, payload):
    body = bytearray((0xF0, 0x43, 0x00, 0x4B, 0x00, count, address, slot, low))
    body.extend(payload)
    body.append((-sum(body[5:])) & 0x7F)
    body.append(0xF7)
    return bytes(body)


def make_bank(active_selector=None):
    sizes = (46, 21, 9, 41, 41, 41, 41)
    counts = (0x2E, 0x15, 0x09, 0x29, 0x29, 0x29, 0x29)
    addresses = (0x70, 0x70, 0x70, 0x71, 0x72, 0x73, 0x74)
    lows = (0, 0x30, 0x50, 0, 0, 0, 0)
    records = []
    for slot in range(128):
        messages = []
        for i in range(7):
            data = bytearray(sizes[i])
            if i == 0:
                data[:8] = f"P{slot+1:07d}".encode("ascii")[:8]
            if i >= 3 and active_selector and slot == 0 and i == 3:
                data[:3] = bytes((active_selector[0], active_selector[1], active_selector[2] - 1))
                data[22] = 1
            messages.append(packet(counts[i], addresses[i], slot, lows[i], data))
        records.append(b"".join(messages))
    return b"".join(records)


def make_syx_bank(bank):
    prefix = b"".join(
        bytes((0xF0, 0x43, 0x10, 0x4C, 0x08, i + 4, 0x04, i + 4, 0xF7))
        for i in range(12)
    )
    setup = bytes.fromhex("F0 43 00 4C 00 07 00 00 00 00 04 00 00 7F 00 40 36 F7")
    trailer = packet(0x18, 0x50, 0, 0, bytes(24))
    return prefix + setup + bank + trailer


class PreLibraryCoverageTests(unittest.TestCase):
    def test_normalizes_easysounds_sysex_bank_stream(self):
        bank = make_bank((0x3F, 0, 1))
        stream = make_syx_bank(bank)
        self.assertEqual(len(stream), 40737)
        self.assertEqual(normalize_bank_blob(stream, "test.syx"), bank)

    def test_raw_bank_is_returned_without_reframing(self):
        bank = make_bank()
        self.assertEqual(normalize_bank_blob(bank, "test.bank"), bank)

    def test_archive_bank_manifest_and_record_hashes_are_checked(self):
        bank = make_bank((0x3F, 0, 1))
        digest = hashlib.sha256(bank).hexdigest()
        record_hashes = [
            hashlib.sha256(bank[i*317:(i+1)*317]).hexdigest()
            for i in range(128)
        ]
        manifest = {
            "banks": [
                {"id":1, "source":"archive/test", "file":"banks/01_Test.bank",
                 "size":len(bank), "sha256":digest, "slot_count":128,
                 "records":[{"sha256":x} for x in record_hashes]},
                {"id":10, "source":"factory/test", "file":"banks/10_Preset.bank",
                 "size":len(bank), "sha256":digest, "slot_count":128,
                 "records":[{"sha256":x} for x in record_hashes]},
            ]
        }
        with tempfile.TemporaryDirectory() as temp:
            path = pathlib.Path(temp) / "library.zip"
            with zipfile.ZipFile(path, "w") as zf:
                zf.writestr("manifest.json", json.dumps(manifest))
                zf.writestr("banks/01_Test.bank", bank)
                zf.writestr("banks/10_Preset.bank", bank)
            rows, summary, sources = parse_library_banks(path, "different-factory-hash")
        self.assertIn((0x3F, 0, 1), rows)
        self.assertEqual(summary["unique_bank_records_after_sha256_dedup"], 128)
        self.assertEqual(summary["active_layers_in_unique_bank_records"], 1)
        self.assertEqual(len(sources), 1)

    def test_exact_payload_matches_are_combined(self):
        raw = bytearray(41)
        raw[:3] = bytes((0x3F, 0, 0))
        raw[22] = 1
        key = (0x3F, 0, 1)
        factory = {key: {"payload":bytes(raw), "slot":1, "performance_name":"Factory", "layer":1}}
        rows = {key:[{"source_kind":"performance_bank", "bank_file":"TutorialPFM.syx",
                      "slot":3, "payload":bytes(raw)}]}
        report = analyze(factory, rows, {}, [], {})
        self.assertEqual(report["combined_summary"]["selectors_with_archive_examples"], 1)
        self.assertEqual(report["combined_summary"]["exact_factory_payload_match_rows"], 1)

    def test_archive_selectors_distinguish_named_no_sound_pre12_and_unknown_banks(self):
        rows = {
            (0x3F, 0, 2): [{"source_file":"a.syx"}],
            (0x3F, 1, 3): [{"source_file":"b.syx"}],
            (0x3F, 1, 4): [{"source_file":"b.syx"}],
            (0x3F, 12, 5): [{"source_file":"drums.syx"}],
            (0x3F, 127, 5): [{"source_file":"unknown.syx"}],
        }
        summary = summarize_voice_catalog(rows, 2, {(1, 3)}, 6, {(1, 4)})
        self.assertEqual(summary["archive_selectors_in_documented_pre00_to_pre12"], 4)
        self.assertEqual(summary["archive_selectors_resolved_by_voice_map"], 3)
        self.assertEqual(summary["archive_selectors_known_no_sound"], 1)
        self.assertEqual(summary["archive_selectors_missing_from_voice_map"], 0)
        self.assertEqual(summary["archive_selectors_outside_documented_pre_lsb_0_to_12"], {127:1})
        self.assertEqual(summary["archive_selector_accounting_percent"], 100.0)

    def test_current_catalog_adds_only_enabled_pre_layers(self):
        def layer(msb, lsb, program, enabled):
            raw=bytearray(41)
            raw[:3]=bytes((msb,lsb,program-1))
            raw[22]=1 if enabled else 0
            return {
                "raw_payload_hex":raw.hex(),
                "voice_bank_msb":msb,
                "voice_bank_lsb":lsb,
                "program_number_data_list_1_based":program,
                "enabled":enabled,
                "layer":1,
            }
        catalog={
            "format":"CS1X_CURRENT_PERFORMANCE_COLLECTION_V1",
            "strict_valid_performances":[{
                "source":{"sha256":"a"*64,"file":"capture.syx"},
                "capture":{"decoded_name":"Test"},
                "layers":[
                    layer(0x3F,0,1,True),
                    layer(0x3F,1,2,False),
                    layer(0x3F,2,3,True),
                    layer(0x3F,3,4,False),
                ],
            }],
        }
        with tempfile.TemporaryDirectory() as temp:
            path=pathlib.Path(temp)/"catalog.json"
            path.write_text(json.dumps(catalog),encoding="utf-8")
            rows={}
            summary=add_current_catalog(rows,path)
        self.assertEqual(set(rows),{(0x3F,0,1),(0x3F,2,3)})
        self.assertEqual(summary["unique_snapshot_layer_rows"],4)
        self.assertEqual(summary["unique_snapshot_enabled_layer_rows"],2)
        self.assertEqual(summary["current_msb_0x3f_active_layer_rows"],2)
        self.assertEqual(summary["current_msb_0x3f_selectors"],2)

    def test_bad_easysounds_stream_is_rejected(self):
        with self.assertRaises(AuditError):
            normalize_bank_blob(bytes(40737), "bad.syx")


if __name__ == "__main__":
    unittest.main()
