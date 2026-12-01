#!/usr/bin/env python3
from __future__ import annotations

import pathlib
import sys
import tempfile
import unittest
from unittest.mock import patch
from subprocess import CompletedProcess

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import inspect_performance_collection as batch


class BatchPerformanceInspectionTests(unittest.TestCase):
    def test_accepts_individual_performance_and_complete_bank(self) -> None:
        self.assertTrue(batch.is_successful_inspection(0, "parameter_decode=valid"))
        self.assertTrue(batch.is_successful_inspection(0, "bank_records=128 complete=yes"))
        self.assertFalse(batch.is_successful_inspection(0, "bank_records=128 complete=no"))
        self.assertFalse(batch.is_successful_inspection(1, "parameter_decode=valid"))
        self.assertFalse(batch.is_successful_inspection(0, "No complete Performance"))

    def test_inspects_files_and_writes_successful_reports(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            inspector = root / "cs1x_inspect"
            inspector.write_text("stub")
            input_root = root / "input"
            (input_root / "sub").mkdir(parents=True)
            (input_root / "sub" / "One.syx").write_bytes(b"F0-test")
            (input_root / "Bank.SYX").write_bytes(b"F0-bank")
            (input_root / "ignored.mid").write_bytes(b"MThd")
            output_root = root / "out"

            def fake_run(args, **kwargs):
                source = pathlib.Path(args[1]).name
                if source == "One.syx":
                    return CompletedProcess(args, 0, "name=One parameter_decode=valid\n", "")
                return CompletedProcess(args, 0, "bank_records=128 complete=yes\n", "")

            with patch.object(batch.subprocess, "run", side_effect=fake_run):
                report = batch.inspect_collection(inspector, input_root, output_root)

            self.assertEqual(report["candidate_files"], 2)
            self.assertEqual(report["valid_performance_files"], 1)
            self.assertEqual(report["valid_bank_files"], 1)
            self.assertEqual(report["invalid_files"], 0)
            self.assertTrue((output_root / "verified" / "sub" / "One.txt").is_file())
            self.assertTrue((output_root / "verified" / "Bank.txt").is_file())

    def test_invalid_files_are_recorded_not_fatal(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            inspector = root / "cs1x_inspect"
            inspector.write_text("stub")
            input_root = root / "input"
            input_root.mkdir()
            (input_root / "bad.syx").write_bytes(b"bad")
            output_root = root / "out"

            with patch.object(
                batch.subprocess,
                "run",
                return_value=CompletedProcess([], 1, "", "invalid checksum"),
            ):
                report = batch.inspect_collection(inspector, input_root, output_root)

            self.assertEqual(report["invalid_files"], 1)
            self.assertEqual(report["valid_files"], 0)
            self.assertIn("invalid checksum", report["results"][0]["reason"])

    def test_checksum_invalid_but_structurally_decoded_files_are_separated(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            inspector = root / "cs1x_inspect"
            inspector.write_text("stub")
            input_root = root / "input"
            input_root.mkdir()
            (input_root / "legacy.syx").write_bytes(b"F0-legacy")
            output_root = root / "out"
            calls = 0

            def fake_run(args, **kwargs):
                nonlocal calls
                calls += 1
                if "--allow-invalid-checksums" not in args:
                    return CompletedProcess(args, 1, "checksum=INVALID\\n", "invalid checksum")
                return CompletedProcess(
                    args, 1,
                    "checksum=INVALID parameter_decode=valid layer=1 raw_layer=" + "40" * 41 + "\\n",
                    "checksum mismatch",
                )

            with patch.object(batch.subprocess, "run", side_effect=fake_run):
                report = batch.inspect_collection(inspector, input_root, output_root)

            self.assertEqual(calls, 2)
            self.assertEqual(report["valid_files"], 0)
            self.assertEqual(report["unverified_files"], 1)
            self.assertEqual(report["unverified_performance_files"], 1)
            self.assertEqual(report["invalid_files"], 0)
            self.assertTrue((output_root / "unverified" / "legacy.txt").is_file())

    def test_large_files_are_skipped(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            inspector = root / "cs1x_inspect"
            inspector.write_text("stub")
            input_root = root / "input"
            input_root.mkdir()
            (input_root / "huge.syx").write_bytes(b"x" * (batch.MAX_FILE_BYTES + 1))
            report = batch.inspect_collection(inspector, input_root, root / "out")
            self.assertEqual(report["skipped_large_files"], 1)
            self.assertEqual(report["valid_files"], 0)


if __name__ == "__main__":
    unittest.main()
