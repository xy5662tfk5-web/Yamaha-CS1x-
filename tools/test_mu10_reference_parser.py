from __future__ import annotations

import json
import pathlib
import subprocess
import sys
import tempfile
import unittest

from tools.mu10_reference_parser import (
    MU10_FIRMWARE_BYTES,
    SAMPLE_DESCRIPTOR_OFFSET,
    SAMPLE_DESCRIPTOR_COUNT,
    SAMPLE_DESCRIPTOR_BYTES,
    SAMPLE_SET_REFERENCE_OFFSET,
    SAMPLE_SET_REFERENCE_COUNT,
    parse_sample_descriptor,
    parse_firmware,
    word_swap_16,
)


class Mu10ReferenceParserTests(unittest.TestCase):
    def test_word_swap_is_per_16_bit_word_and_involutive(self) -> None:
        source = bytes([0x12, 0x34, 0x56, 0x78])
        self.assertEqual(word_swap_16(source), bytes([0x34, 0x12, 0x78, 0x56]))
        self.assertEqual(word_swap_16(word_swap_16(source)), source)

    def test_word_swap_rejects_odd_byte_count(self) -> None:
        with self.assertRaises(ValueError):
            word_swap_16(b"abc")

    def test_sample_descriptor_big_endian_fields_and_signed_pitch(self) -> None:
        record = bytes([
            0x05, 0xFE, 0x7F, 0x00, 0x12, 0x34, 0x00, 0x01,
            0x02, 0x12, 0x34, 0x56, 0x52, 0xA5, 0x24, 0xFF
        ])
        parsed = parse_sample_descriptor(record, 7)
        self.assertEqual(parsed["index"], 7)
        self.assertEqual(parsed["attenuation"], 5)
        self.assertEqual(parsed["pitch_coarse_signed"], -2)
        self.assertEqual(parsed["pitch_fine_signed_cents"], 127)
        self.assertEqual(parsed["attack_preloop_samples"], 0x1234)
        self.assertEqual(parsed["loop_length_samples"], 0x0102)
        self.assertEqual(parsed["loop_point_address_24bit"], 0x123456)
        self.assertEqual(parsed["sample_format_code"], 1)
        self.assertEqual(parsed["sample_format"], "pcm12")
        self.assertEqual(parsed["format_fraction_or_dpcm_parameters"], 0x12)
        self.assertEqual(parsed["note_limit_low"], 0x24)
        self.assertTrue(parsed["note_limit_high_is_all_notes_sentinel"])
        self.assertTrue(parsed["loop_point_within_4mib_wave_region"])

    def test_parse_rejects_wrong_firmware_size(self) -> None:
        with self.assertRaisesRegex(ValueError, "exactly 0x80000 bytes"):
            parse_firmware(b"too short")

    def test_sample_table_boundaries_match_published_reference_layout(self) -> None:
        self.assertEqual(
            SAMPLE_DESCRIPTOR_OFFSET + SAMPLE_DESCRIPTOR_COUNT * SAMPLE_DESCRIPTOR_BYTES,
            SAMPLE_SET_REFERENCE_OFFSET,
        )
        self.assertEqual(
            SAMPLE_SET_REFERENCE_OFFSET + SAMPLE_SET_REFERENCE_COUNT * 2,
            0x4B3AE,
        )

    def test_format_code_mapping_is_explicit_and_keeps_raw_control(self) -> None:
        base = bytearray(16)
        for code, expected in ((0, "unknown"), (1, "pcm12"), (2, "pcm8"), (3, "dpcm")):
            base[12] = (code << 6) | 0x15
            parsed = parse_sample_descriptor(bytes(base), code)
            self.assertEqual(parsed["sample_format_code"], code)
            self.assertEqual(parsed["sample_format"], expected)
            self.assertEqual(parsed["format_fraction_or_dpcm_parameters"], 0x15)
            self.assertEqual(parsed["sample_control_raw"], (code << 6) | 0x15)

    def test_parse_firmware_outputs_mu10_only_scope_and_table_counts(self) -> None:
        firmware = bytearray(MU10_FIRMWARE_BYTES)
        report = parse_firmware(bytes(firmware), include_records=False)
        self.assertEqual(report["source_model"], "Yamaha MU10")
        self.assertIsNone(report["target_model"])
        self.assertIn("not asserted to be CS1x", report["applicability"])
        self.assertEqual(report["tables"]["sample_descriptors"]["count"], 1141)
        self.assertEqual(report["tables"]["sample_set_references"]["count"], 247)
        self.assertEqual(report["sample_descriptor_records"], [])
        self.assertEqual(report["sample_set_reference_records"], [])

    def test_cli_writes_json_without_modifying_source_firmware(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            firmware = root / "mu10-firmware.bin"
            report_path = root / "mu10-report.json"
            payload = bytes([0x12, 0x34]) * (MU10_FIRMWARE_BYTES // 2)
            firmware.write_bytes(payload)
            completed = subprocess.run(
                [sys.executable, "tools/mu10_reference_parser.py",
                 str(firmware), "--json-report", str(report_path), "--summary-only"],
                check=False, capture_output=True, text=True,
            )
            self.assertEqual(completed.returncode, 0, completed.stderr + completed.stdout)
            report = json.loads(report_path.read_text(encoding="utf-8"))
            self.assertEqual(report["raw_firmware"]["size_bytes"], MU10_FIRMWARE_BYTES)
            self.assertEqual(report["tables"]["sample_descriptors"]["count"], 1141)
            self.assertIn("MU10 (cross-model reference only)", completed.stdout)
            self.assertEqual(firmware.read_bytes(), payload)

    def test_cli_refuses_to_overwrite_source_firmware(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            firmware = pathlib.Path(directory) / "mu10-firmware.bin"
            payload = bytes([0xAB, 0xCD]) * (MU10_FIRMWARE_BYTES // 2)
            firmware.write_bytes(payload)
            completed = subprocess.run(
                [sys.executable, "tools/mu10_reference_parser.py",
                 str(firmware), "--json-report", str(firmware)],
                check=False, capture_output=True, text=True,
            )
            self.assertNotEqual(completed.returncode, 0)
            self.assertEqual(firmware.read_bytes(), payload)


if __name__ == "__main__":
    unittest.main()
