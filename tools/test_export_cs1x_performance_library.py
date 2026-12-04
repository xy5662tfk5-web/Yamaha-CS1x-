import json
import tempfile
import unittest
import zipfile
from pathlib import Path

from tools.export_cs1x_performance_library import export_library


class ExportPerformanceLibraryTests(unittest.TestCase):
    def test_exports_complete_banks_and_deduplicated_singles_byte_for_byte(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / "asset-review"
            (root / "performances_zip" / "Performances" / "EASYSOUNDS").mkdir(parents=True)
            (root / "cs1x_editor_lha" / "CS1xEditor" / "Banks").mkdir(parents=True)
            (root / "cs1x_editor_lha" / "CS1xEditor" / "Performances").mkdir(parents=True)

            import hashlib
            bank_bytes = b"complete bank fixture"
            editor_bank_bytes = b"complete editor bank fixture"
            single_bytes = b"seven-packet single fixture"
            editor_bytes = b"editor single fixture"
            bank_path = "Performances/EASYSOUNDS/Fixture.syx"
            (root / "performances_zip" / bank_path).write_bytes(bank_bytes)
            editor_bank_path = "CS1xEditor/Banks/Preset.bank"
            (root / "cs1x_editor_lha" / editor_bank_path).write_bytes(editor_bank_bytes)
            (root / "performances_zip" / "Performances" / "single.syx").write_bytes(single_bytes)
            (root / "cs1x_editor_lha" / "CS1xEditor" / "Performances" / "editor.sx").write_bytes(editor_bytes)

            records = [
                {"slot": slot, "name": f"Voice {slot}", "sha256": hashlib.sha256(f"record{slot}".encode()).hexdigest(), "valid": True}
                for slot in range(128)
            ]
            report = {
                "performance_banks": [{
                    "source": bank_path,
                    "source_type": "Performances.zip",
                    "sha256": hashlib.sha256(bank_bytes).hexdigest(),
                    "complete_128_slot_bank": True,
                    "performance_record_count": 128,
                    "checksum_failures": 0,
                    "records": records,
                }, {
                    "source": editor_bank_path,
                    "source_type": "CS1xEdit12.lha",
                    "sha256": hashlib.sha256(editor_bank_bytes).hexdigest(),
                    "complete_128_slot_bank": True,
                    "performance_record_count": 128,
                    "checksum_failures": 0,
                    "records": records,
                }],
                "performance_catalog_unique_records": 256,
                "performances_zip": {"single_performance_checksum_pass_count": 1, "sysex_files": [{
                    "file": "Performances/single.syx",
                    "size": len(single_bytes),
                    "sha256": hashlib.sha256(single_bytes).hexdigest(),
                    "message_count": 7,
                    "cs1x_checksum_checked": 7,
                    "cs1x_checksum_passed": 7,
                }]},
                "cs1x_editor_lha": {
                    "individual_performance_checksum_pass_count": 1,
                    "extracted_files": [{
                        "name": "CS1xEditor/Performances/editor.sx",
                        "sha256": hashlib.sha256(editor_bytes).hexdigest(),
                    }],
                },
            }
            (root / "asset_report.json").write_text(json.dumps(report), encoding="utf-8")
            output = Path(temporary) / "library.zip"

            manifest = export_library(root, output)

            self.assertEqual(manifest["metrics"]["complete_128_slot_banks"], 2)
            self.assertEqual(manifest["metrics"]["bank_slot_occurrences"], 256)
            self.assertEqual(manifest["metrics"]["unique_single_performances"], 2)
            with zipfile.ZipFile(output) as archive:
                self.assertEqual(archive.read("banks/performances_zip/01_Fixture.syx"), bank_bytes)
                self.assertEqual(archive.read("banks/cs1x_editor/02_Preset.bank"), editor_bank_bytes)
                single_targets = [item["file"] for item in manifest["single_performances"]]
                self.assertEqual({archive.read(name) for name in single_targets}, {single_bytes, editor_bytes})

    def test_rejects_source_path_outside_asset_review(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / "asset-review"
            root.mkdir()
            report = {
                "performance_banks": [{
                    "source": "../../../outside.syx",
                    "source_type": "Performances.zip",
                    "sha256": "0" * 64,
                    "complete_128_slot_bank": True,
                    "performance_record_count": 128,
                    "checksum_failures": 0,
                    "records": [
                        {"slot": slot, "name": f"V{slot}", "sha256": "0" * 64, "valid": True}
                        for slot in range(128)
                    ],
                }],
            }
            (root / "asset_report.json").write_text(json.dumps(report), encoding="utf-8")
            with self.assertRaises(ValueError):
                export_library(root, Path(temporary) / "bad.zip")


if __name__ == "__main__":
    unittest.main()
