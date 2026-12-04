#!/usr/bin/env python3
"""Unit tests for the CS1x-aware ROM audit profiles."""
from __future__ import annotations

import json
import os
import pathlib
import subprocess
import sys
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools" / "rom_audit.py"


class RomAuditTests(unittest.TestCase):
    def run_audit(self, image: pathlib.Path, *arguments: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(SCRIPT), str(image), *arguments],
            check=False,
            capture_output=True,
            text=True,
        )

    def test_wave1_profile_checks_exact_4_mib_size_and_identifiers(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            image = pathlib.Path(directory) / "arbitrary-filename.bin"
            image.write_bytes(bytes([0x5A]) * 0x400000)
            result = self.run_audit(image, "--cs1x-chip", "wave1")
        self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
        self.assertIn("Wave ROM 1", result.stdout)
        self.assertIn("XR709A00", result.stdout)
        self.assertIn("IC20", result.stdout)
        self.assertIn("MX23C3210MC-12", result.stdout)
        self.assertIn("CS1x physical ROM size check: PASS", result.stdout)
        self.assertIn("does not establish chip-select wiring", result.stdout)

    def test_wave2_profile_checks_exact_512_kib_size(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            image = pathlib.Path(directory) / "wave2.dump"
            image.write_bytes(bytes([0xA5]) * 0x080000)
            result = self.run_audit(image, "--cs1x-chip", "wave2")
        self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
        self.assertIn("Wave ROM 2", result.stdout)
        self.assertIn("XS291A00", result.stdout)
        self.assertIn("MSM534021B", result.stdout)
        self.assertIn("IC21", result.stdout)
        self.assertIn("CS1x physical ROM size check: PASS", result.stdout)

    def test_main_rom_profile_checks_exact_1_mib_size_and_identifiers(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            image = pathlib.Path(directory) / "firmware.bin"
            image.write_bytes(bytes([0xC3]) * 0x100000)
            result = self.run_audit(image, "--cs1x-chip", "main")
        self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
        self.assertIn("Main ROM", result.stdout)
        self.assertIn("XR725C00", result.stdout)
        self.assertIn("IC15", result.stdout)
        self.assertIn("272AV***", result.stdout)
        self.assertIn("CS1x physical ROM size check: PASS", result.stdout)

    def test_wrong_capacity_fails_even_when_filename_looks_right(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            image = pathlib.Path(directory) / "XR709A00.bin"
            image.write_bytes(bytes([0x00]) * 1024)
            result = self.run_audit(image, "--cs1x-chip", "wave1")
        self.assertEqual(result.returncode, 2)
        self.assertIn("CS1x physical ROM size check: FAIL", result.stdout)

    def test_mu10_crc_and_sha1_are_reported_as_candidate_not_authenticity_proof(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            image = pathlib.Path(directory) / "wave1.bin"
            image.write_bytes(bytes([0x11]) * 0x400000)
            result = self.run_audit(
                image, "--cs1x-chip", "wave1", "--compare-mu10-wave1-candidate"
            )
        self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
        self.assertIn("MAME MU10 XR709A00 candidate CRC32: DIFFERENT", result.stdout)
        self.assertIn("MAME MU10 XR709A00 candidate SHA1: DIFFERENT", result.stdout)
        self.assertIn(
            "reference 5286B933976F9E3A9CA82523B8D591B616CF9479", result.stdout
        )
        self.assertIn("does not prove provenance from a physical CS1x", result.stdout)

    def test_mu10_candidate_option_requires_wave1_profile(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            image = pathlib.Path(directory) / "wave2.bin"
            image.write_bytes(bytes([0x22]) * 0x080000)
            result = self.run_audit(
                image, "--cs1x-chip", "wave2", "--compare-mu10-wave1-candidate"
            )
        self.assertEqual(result.returncode, 2)
        self.assertIn("requires --cs1x-chip wave1", result.stderr)

    def test_json_report_contains_hashes_profile_and_non_authenticity_note(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            base = pathlib.Path(directory)
            image = base / "wave1.bin"
            report_path = base / "wave1-audit.json"
            image.write_bytes(bytes([0x5A]) * 0x400000)
            result = self.run_audit(
                image, "--cs1x-chip", "wave1",
                "--compare-mu10-wave1-candidate",
                "--json-report", str(report_path),
            )
            self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
            report = json.loads(report_path.read_text(encoding="utf-8"))
        self.assertEqual(report["format"], "CS1X_ROM_AUDIT_V1")
        self.assertEqual(report["profile"]["slot"], "wave1")
        self.assertEqual(report["profile"]["yamaha_part_number"], "XR709A00")
        self.assertEqual(report["profile"]["dm_reference_designator"], "IC20")
        self.assertEqual(report["actual"]["size_bytes"], 0x400000)
        self.assertEqual(len(report["actual"]["sha256"]), 64)
        self.assertFalse(report["reference"]["proves_cs1x_board_provenance"])
        self.assertTrue(report["checks"]["overall_passed"])
        self.assertIn("does not prove physical-board provenance", report["interpretation"])

    def test_json_report_is_written_even_when_size_check_fails(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            base = pathlib.Path(directory)
            image = base / "wrong-size.bin"
            report_path = base / "failed-audit.json"
            image.write_bytes(b"wrong")
            result = self.run_audit(
                image, "--cs1x-chip", "wave1", "--json-report", str(report_path)
            )
            self.assertEqual(result.returncode, 2)
            report = json.loads(report_path.read_text(encoding="utf-8"))
        self.assertFalse(report["checks"]["size"]["passed"])
        self.assertFalse(report["checks"]["overall_passed"])

    def test_json_report_cannot_overwrite_source_rom_through_hard_link(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            image = pathlib.Path(directory) / "wave2.bin"
            hard_link = pathlib.Path(directory) / "wave2-audit.json"
            payload = bytes([0x6B]) * 0x080000
            image.write_bytes(payload)
            try:
                os.link(image, hard_link)
            except OSError as exc:
                self.skipTest(f"hard links unavailable on this filesystem: {exc}")
            result = self.run_audit(
                image, "--cs1x-chip", "wave2", "--json-report", str(hard_link)
            )
            self.assertEqual(result.returncode, 2)
            self.assertEqual(image.read_bytes(), payload)
            self.assertEqual(hard_link.read_bytes(), payload)

    def test_json_report_cannot_overwrite_source_rom(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            image = pathlib.Path(directory) / "wave2.bin"
            payload = bytes([0xA5]) * 0x080000
            image.write_bytes(payload)
            result = self.run_audit(
                image, "--cs1x-chip", "wave2", "--json-report", str(image)
            )
            self.assertEqual(result.returncode, 2)
            self.assertEqual(image.read_bytes(), payload)

    def test_crc32_matches_standard_ieee_known_vector(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            image = pathlib.Path(directory) / "crc32-known-vector.bin"
            image.write_bytes(b"123456789")
            result = self.run_audit(image, "--expect-crc32", "CBF43926")
        self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
        self.assertIn("CRC32 check: PASS (expected CBF43926)", result.stdout)

    def test_generic_mode_keeps_existing_expect_size_and_crc_checks(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            image = pathlib.Path(directory) / "test.bin"
            image.write_bytes(b"CS1x-test-ROM")
            result = self.run_audit(
                image, "--expect-size", str(len(b"CS1x-test-ROM"))
            )
        self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
        self.assertIn("Size check: PASS", result.stdout)
        self.assertIn("SHA256:", result.stdout)


if __name__ == "__main__":
    unittest.main()
