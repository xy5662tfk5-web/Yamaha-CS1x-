from __future__ import annotations

import hashlib
import importlib.util
import pathlib
import tempfile
import unittest
import warnings
import zipfile
import zlib
from unittest import mock


SCRIPT = pathlib.Path(__file__).with_name("audit_qs300_mame_rom_set.py")
SPEC = importlib.util.spec_from_file_location("audit_qs300_mame_rom_set", SCRIPT)
assert SPEC and SPEC.loader
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


def fingerprint(data: bytes) -> dict:
    return {
        "size_bytes": len(data),
        "crc32": f"{zlib.crc32(data) & 0xFFFFFFFF:08X}",
        "sha1": hashlib.sha1(data).hexdigest(),
        "sha256": hashlib.sha256(data).hexdigest(),
    }


def synthetic_layout(payloads: dict[str, bytes]) -> dict:
    return {
        "maincpu": {
            "region_size": 8,
            "region_declaration": "ROM_REGION test maincpu",
            "loads": [
                {"member": "main-a.bin", "offset": 0, "load": "ROM_LOAD16_WORD_SWAP",
                 "size": len(payloads["main-a.bin"]), **fingerprint(payloads["main-a.bin"])},
                {"member": "main-b.bin", "offset": 4, "load": "ROM_LOAD16_WORD_SWAP",
                 "size": len(payloads["main-b.bin"]), **fingerprint(payloads["main-b.bin"])},
            ],
        },
        "subcpu": {
            "region_size": 4,
            "region_declaration": "ROM_REGION test subcpu",
            "loads": [
                {"member": "sub.bin", "offset": 0, "load": "ROM_LOAD16_WORD_SWAP",
                 "size": len(payloads["sub.bin"]), **fingerprint(payloads["sub.bin"])},
            ],
        },
        "swp00": {
            "region_size": 8,
            "region_declaration": "ROM_REGION16_LE test swp00",
            "loads": [
                {"member": "wave-a.bin", "offset": 0, "load": "ROM_LOAD",
                 "size": len(payloads["wave-a.bin"]), **fingerprint(payloads["wave-a.bin"])},
                {"member": "wave-b.bin", "offset": 4, "load": "ROM_LOAD",
                 "size": len(payloads["wave-b.bin"]), **fingerprint(payloads["wave-b.bin"])},
            ],
        },
        "lcd_cgrom": {
            "region_size": 2,
            "region_declaration": "ROM_REGION test lcd",
            "loads": [
                {"member": "lcd.bin", "offset": 0, "load": "ROM_LOAD",
                 "size": len(payloads["lcd.bin"]), **fingerprint(payloads["lcd.bin"])},
            ],
        },
    }


class Qs300MameRomSetAuditTest(unittest.TestCase):
    def setUp(self):
        self.payloads = {
            "main-a.bin": bytes([0, 1, 2, 3]),
            "main-b.bin": bytes([4, 5, 6, 7]),
            "sub.bin": bytes([8, 9, 10, 11]),
            "wave-a.bin": bytes([12, 13, 14, 15]),
            "wave-b.bin": bytes([16, 17, 18, 19]),
            "lcd.bin": bytes([20, 21]),
        }
        self.layout = synthetic_layout(self.payloads)
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = pathlib.Path(self.temp.name)
        self.archive = self.root / "qs300-fixture.zip"
        with zipfile.ZipFile(self.archive, "w") as out:
            for name, data in self.payloads.items():
                out.writestr(name, data)

    def run_audit(self, output_dir=None):
        with mock.patch.object(MODULE, "ROM_LAYOUT", self.layout):
            return MODULE.audit_qs300_rom_set(self.archive, output_dir)

    def test_all_regions_are_assembled_using_declared_load_operations(self):
        output = self.root / "regions"
        report = self.run_audit(output)
        self.assertEqual(report["status"], "all MAME QS300 ROM members verified")
        self.assertEqual(report["region_order"],
                         ["maincpu", "subcpu", "swp00", "lcd_cgrom"])

        expected_main = bytes([1, 0, 3, 2, 5, 4, 7, 6])
        expected_sub = bytes([9, 8, 11, 10])
        expected_wave = self.payloads["wave-a.bin"] + self.payloads["wave-b.bin"]
        expected_lcd = self.payloads["lcd.bin"]
        self.assertEqual((output / "maincpu.bin").read_bytes(), expected_main)
        self.assertEqual((output / "subcpu.bin").read_bytes(), expected_sub)
        self.assertEqual((output / "wave1.bin").read_bytes(), expected_wave)
        self.assertEqual((output / "lcd-cgrom.bin").read_bytes(), expected_lcd)
        self.assertEqual(report["regions"]["swp00"]["image_fingerprint"],
                         fingerprint(expected_wave))
        self.assertEqual(report["extraction"]["output_dir"], str(output))
        self.assertTrue((output / "romset-audit.json").is_file())

    def test_wave_rom_bytes_are_not_word_swapped(self):
        output = self.root / "regions"
        self.run_audit(output)
        expected = self.payloads["wave-a.bin"] + self.payloads["wave-b.bin"]
        self.assertEqual((output / "wave1.bin").read_bytes(), expected)
        self.assertNotEqual((output / "wave1.bin").read_bytes(),
                            MODULE.word_swap_16(expected))

    def test_missing_member_fails_closed(self):
        with zipfile.ZipFile(self.archive, "w") as out:
            for name, data in self.payloads.items():
                if name != "wave-b.bin":
                    out.writestr(name, data)
        with mock.patch.object(MODULE, "ROM_LAYOUT", self.layout):
            with self.assertRaisesRegex(MODULE.Qs300RomAuditError, "missing"):
                MODULE.audit_qs300_rom_set(self.archive)

    def test_wrong_rom_fingerprint_fails_closed(self):
        altered = dict(self.payloads)
        altered["sub.bin"] = bytes([8, 9, 10, 12])
        with zipfile.ZipFile(self.archive, "w") as out:
            for name, data in altered.items():
                out.writestr(name, data)
        with mock.patch.object(MODULE, "ROM_LAYOUT", self.layout):
            with self.assertRaisesRegex(MODULE.Qs300RomAuditError, "fingerprint mismatch"):
                MODULE.audit_qs300_rom_set(self.archive)

    def test_duplicate_member_basenames_are_rejected(self):
        with warnings.catch_warnings():
            warnings.simplefilter("ignore", UserWarning)
            with zipfile.ZipFile(self.archive, "w") as out:
                out.writestr("first/main-a.bin", self.payloads["main-a.bin"])
                out.writestr("second/main-a.bin", self.payloads["main-a.bin"])
                for name, data in self.payloads.items():
                    if name != "main-a.bin":
                        out.writestr(name, data)
        with mock.patch.object(MODULE, "ROM_LAYOUT", self.layout):
            with self.assertRaisesRegex(MODULE.Qs300RomAuditError, "duplicate ROM basenames"):
                MODULE.audit_qs300_rom_set(self.archive)

    def test_full_size_subcpu_region_attaches_pitch_curve_audit(self):
        payloads = dict(self.payloads)
        payloads["sub.bin"] = bytes((index & 0xFF) for index in range(0x80000))
        layout = synthetic_layout(payloads)
        layout["subcpu"]["region_size"] = 0x80000
        self.archive.unlink()
        with zipfile.ZipFile(self.archive, "w") as out:
            for name, data in payloads.items():
                out.writestr(name, data)
        expected_curve = {
            "status": "verified QS300 cents-to-mantissa pitch curve",
            "verified_all_entries": True,
            "entry_count": 1201,
        }
        expected_meg_registers = {"status": "static QS300 SubCPU MEG index-table extraction"}
        expected_meg_effects = {
            "status": "QS300 static effect-parameter map extraction",
            "runtime_values_extracted": False,
            "complete_meg_image_extracted": False,
        }
        with (
            mock.patch.object(MODULE, "ROM_LAYOUT", layout),
            mock.patch(
                "extract_qs300_awm2_tables.extract_pitch_curve",
                return_value=expected_curve,
            ) as pitch_audit,
            mock.patch(
                "extract_qs300_meg_tables.extract",
                return_value=expected_meg_registers,
            ) as meg_register_audit,
            mock.patch(
                "extract_qs300_meg_effect_parameter_maps.extract",
                return_value=expected_meg_effects,
            ) as meg_effect_audit,
        ):
            report = MODULE.audit_qs300_rom_set(self.archive)
        normalized_subcpu = MODULE.word_swap_16(payloads["sub.bin"])
        pitch_audit.assert_called_once_with(normalized_subcpu)
        meg_register_audit.assert_called_once()
        meg_effect_audit.assert_called_once()
        self.assertEqual(pitch_audit.call_args.args[0], normalized_subcpu)
        self.assertEqual(meg_register_audit.call_args.args[0], normalized_subcpu)
        self.assertEqual(meg_effect_audit.call_args.args[0], normalized_subcpu)
        self.assertEqual(report["pitch_curve"], expected_curve)
        self.assertEqual(report["meg_register_index_tables"], expected_meg_registers)
        self.assertEqual(report["meg_effect_parameter_maps"], expected_meg_effects)

    def test_odd_word_swap_input_is_rejected(self):
        with self.assertRaisesRegex(ValueError, "even byte length"):
            MODULE.word_swap_16(b"\x00")

    def test_incomplete_region_layout_is_rejected(self):
        broken = dict(self.layout)
        broken["maincpu"] = dict(self.layout["maincpu"])
        broken["maincpu"]["region_size"] = 9
        with mock.patch.object(MODULE, "ROM_LAYOUT", broken):
            with self.assertRaisesRegex(MODULE.Qs300RomAuditError, "unmapped region byte"):
                MODULE.audit_qs300_rom_set(self.archive)


if __name__ == "__main__":
    unittest.main()
