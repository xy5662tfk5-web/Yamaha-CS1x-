#!/usr/bin/env python3
from __future__ import annotations

import hashlib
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
            self.assertEqual(report["invalid_classifications"], {"no-complete-sysex-framing": 1})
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

    def test_diagnoses_missing_start_byte_and_slot_mismatches(self) -> None:
        # Build seven packets with an intentionally mismatched user-slot index.
        def packet(count, high, middle, low, fill=0x40):
            data = bytes([fill] * count)
            raw = bytearray([0xF0, 0x43, 0x00, 0x4B, 0x00, count, high, middle, low])
            raw.extend(data)
            checksum = (-sum(raw[5:])) & 0x7F
            raw.extend([checksum, 0xF7])
            return bytes(raw)

        messages = [
            packet(0x2E, 0x70, 0x7F, 0x00),
            packet(0x15, 0x70, 0x7B, 0x30),
            packet(0x09, 0x70, 0x7B, 0x50),
        ]
        messages.extend(packet(0x29, 0x71 + i, 0x7B, 0x00) for i in range(4))
        report = batch.diagnose_syx_bytes(b"".join(messages))
        self.assertEqual(report["classification"], "performance-slot-address-mismatch")
        self.assertEqual(len(report["slot_mismatches"]), 6)

        missing_f0 = bytearray(messages[0] + b"".join(messages[1:]))
        missing_f0[0] = 0x64
        framing = batch.diagnose_syx_bytes(bytes(missing_f0))
        self.assertEqual(framing["classification"], "non-sysex-prefix-or-interleaved-bytes")
        self.assertGreater(framing["non_sysex_byte_count"], 0)

    def test_crlf_normalization_candidate_preserves_checksum_and_packet_lengths(self) -> None:
        def packet(count, high, middle, low, payload=None):
            if payload is None:
                payload = bytes([0x40] * count)
            self.assertEqual(len(payload), count)
            raw = bytearray([0xF0, 0x43, 0x00, 0x4B, 0x00, count, high, middle, low])
            raw.extend(payload)
            checksum = (-sum(raw[5:])) & 0x7F
            raw.extend([checksum, 0xF7])
            return bytes(raw)

        messages = [
            packet(0x2E, 0x60, 0x00, 0x00),
            packet(0x17, 0x60, 0x00, 0x30),
            packet(0x09, 0x60, 0x00, 0x50),
        ]
        for i in range(4):
            data = bytearray([0x40] * 0x29)
            if i == 0:
                data[10] = 0x0D
                data[11] = 0x40
            messages.append(packet(0x29, 0x60, i + 1, 0x00, bytes(data)))
        original = bytearray(b"".join(messages))
        # Insert LF after a CR in a layer payload, as a text-mode CRLF expansion.
        index = original.find(bytes([0x0D, 0x40]))
        self.assertGreater(index, 0)
        original.insert(index + 1, 0x0A)

        candidate = batch.normalize_crlf_expansion_candidate(bytes(original))
        self.assertIsNotNone(candidate)
        candidate_bytes, removed = candidate
        self.assertEqual(len(removed), 1)
        self.assertEqual(candidate_bytes, b"".join(messages))
        checksum_report = batch.checksum_diagnostics(candidate_bytes)
        self.assertTrue(checksum_report["all_checksums_valid"])
        self.assertEqual(checksum_report["checksum_invalid_packets"], [])
        # The synthetic candidate passes checksum math; real source candidates
        # still require the strict C++ inspector and provenance review.
        diag = batch.diagnose_syx_bytes(bytes(original))
        self.assertEqual(diag["classification"], "crlf-expanded-packet-length")
        self.assertTrue(diag["crlf_expansion_candidate"])

    def make_crlf_expanded_performance(self, corrupt_checksum_packet=None):
        def packet(count, high, middle, low, payload=None):
            if payload is None:
                payload = bytes([0x40] * count)
            self.assertEqual(len(payload), count)
            raw = bytearray([0xF0, 0x43, 0x00, 0x4B, 0x00, count, high, middle, low])
            raw.extend(payload)
            checksum = (-sum(raw[5:])) & 0x7F
            raw.extend([checksum, 0xF7])
            return bytes(raw)

        messages = [
            packet(0x2E, 0x60, 0x00, 0x00),
            packet(0x17, 0x60, 0x00, 0x30),
            packet(0x09, 0x60, 0x00, 0x50),
        ]
        for i in range(4):
            payload = bytearray([0x40] * 0x29)
            if i == 0:
                payload[10] = 0x0D
                payload[11] = 0x40
            messages.append(packet(0x29, 0x60, i + 1, 0x00, bytes(payload)))
        if corrupt_checksum_packet is not None:
            damaged = bytearray(messages[corrupt_checksum_packet])
            damaged[-2] = (damaged[-2] + 1) & 0x7F
            messages[corrupt_checksum_packet] = bytes(damaged)

        unexpanded = b"".join(messages)
        index = unexpanded.find(bytes([0x0D, 0x40]))
        self.assertGreater(index, 0)
        original = unexpanded[:index + 1] + b"\x0A" + unexpanded[index + 1:]
        candidate = batch.normalize_crlf_expansion_candidate(original)
        self.assertIsNotNone(candidate)
        return original, candidate[0]

    def test_crlf_candidate_that_passes_strict_validation_is_separated(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            inspector = root / "cs1x_inspect"
            inspector.write_text("stub")
            input_root = root / "input"
            input_root.mkdir()
            original, expected_candidate = self.make_crlf_expanded_performance()
            source = input_root / "Recovered.syx"
            source.write_bytes(original)
            output_root = root / "out"
            calls = 0

            def fake_run(args, **kwargs):
                nonlocal calls
                calls += 1
                candidate_path = pathlib.Path(args[1])
                if candidate_path == source:
                    return CompletedProcess(args, 1, "checksum=INVALID\\n", "invalid packet length")
                return CompletedProcess(args, 0, "name=Recovered parameter_decode=valid\\n", "")

            with patch.object(batch.subprocess, "run", side_effect=fake_run):
                report = batch.inspect_collection(inspector, input_root, output_root)

            self.assertEqual(calls, 3)
            self.assertEqual(report["crlf_recovery_candidates"], 1)
            self.assertEqual(report["crlf_checksum_valid_recoveries"], 1)
            self.assertEqual(report["valid_files"], 0)
            self.assertEqual(report["invalid_files"], 1)
            self.assertEqual(source.read_bytes(), original)
            info = report["results"][0]["crlf_recovery"]
            self.assertEqual(info["status"], "derived-crlf-checksum-valid")
            self.assertTrue(info["checksum_diagnostics"]["all_checksums_valid"])
            self.assertEqual(info["source_sha256"], hashlib.sha256(original).hexdigest())
            self.assertEqual(info["candidate_sha256"], hashlib.sha256(expected_candidate).hexdigest())
            self.assertEqual(report["results"][0]["source_sha256"], hashlib.sha256(original).hexdigest())
            recovered = output_root / "crlf_recovery_checksum_valid" / "Recovered.syx"
            self.assertEqual(recovered.read_bytes(), expected_candidate)
            self.assertTrue(recovered.with_suffix(".txt").is_file())

    def test_crlf_candidate_with_remaining_bad_checksum_stays_unverified(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            inspector = root / "cs1x_inspect"
            inspector.write_text("stub")
            input_root = root / "input"
            input_root.mkdir()
            original, expected_candidate = self.make_crlf_expanded_performance(
                corrupt_checksum_packet=1
            )
            source = input_root / "Damaged.syx"
            source.write_bytes(original)
            output_root = root / "out"
            calls = 0

            def fake_run(args, **kwargs):
                nonlocal calls
                calls += 1
                candidate_path = pathlib.Path(args[1])
                if candidate_path == source:
                    return CompletedProcess(args, 1, "checksum=INVALID\\n", "invalid packet length")
                if "--allow-invalid-checksums" in args:
                    return CompletedProcess(
                        args, 1,
                        "checksum=INVALID parameter_decode=valid\\n",
                        "checksum mismatch",
                    )
                return CompletedProcess(args, 1, "checksum=INVALID\\n", "checksum mismatch")

            with patch.object(batch.subprocess, "run", side_effect=fake_run):
                report = batch.inspect_collection(inspector, input_root, output_root)

            self.assertEqual(calls, 4)
            self.assertEqual(report["crlf_recovery_candidates"], 1)
            self.assertEqual(report["crlf_checksum_valid_recoveries"], 0)
            info = report["results"][0]["crlf_recovery"]
            self.assertEqual(info["status"], "candidate-semantic-decoded-checksum-unverified")
            self.assertEqual(info["checksum_diagnostics"]["checksum_invalid_packets"], [1])
            self.assertEqual(info["source_sha256"], hashlib.sha256(original).hexdigest())
            self.assertEqual(info["candidate_sha256"], hashlib.sha256(expected_candidate).hexdigest())
            candidate_file = output_root / "crlf_recovery_candidates" / "Damaged.syx"
            self.assertEqual(candidate_file.read_bytes(), expected_candidate)
            self.assertEqual(source.read_bytes(), original)

    def make_alternate_framing_performance(self, corrupt_checksum_packet=None, trailing_nul=False):
        def packet(count, high, middle, low, payload=None):
            if payload is None:
                payload = bytes([0x40] * count)
            self.assertEqual(len(payload), count)
            raw = bytearray([0xF0, 0x43, 0x00, 0x4B, 0x00, count, high, middle, low])
            raw.extend(payload)
            checksum = (-sum(raw[5:])) & 0x7F
            raw.extend([checksum, 0xF7])
            return bytes(raw)

        messages = [
            packet(0x2E, 0x60, 0x00, 0x00),
            packet(0x17, 0x60, 0x00, 0x30),
            packet(0x09, 0x60, 0x00, 0x50),
        ]
        messages.extend(packet(0x29, 0x60, i + 1, 0x00) for i in range(4))
        if corrupt_checksum_packet is not None:
            damaged = bytearray(messages[corrupt_checksum_packet])
            damaged[-2] = (damaged[-2] + 1) & 0x7F
            messages[corrupt_checksum_packet] = bytes(damaged)

        standard = b"".join(messages)
        encoded = bytearray()
        offset = 0
        for message in messages:
            encoded.extend([0x64])
            encoded.extend(message[1:-1])
            encoded.extend([0x2F])
            offset += len(message)
        if trailing_nul:
            encoded.append(0x00)
        return bytes(encoded), standard

    def test_alternate_framing_markers_restore_all_seven_valid_packets(self) -> None:
        original, expected = self.make_alternate_framing_performance()
        candidate = batch.normalize_cs1x_alternate_framing_candidate(original)
        self.assertIsNotNone(candidate)
        candidate_bytes, transform = candidate
        self.assertEqual(candidate_bytes, expected)
        self.assertEqual(len(transform["marker_replacements"]), 7)
        self.assertEqual(transform["removed_terminal_nul_bytes"], 0)
        self.assertTrue(batch.checksum_diagnostics(candidate_bytes)["all_checksums_valid"])
        diag = batch.diagnose_syx_bytes(original)
        self.assertEqual(diag["classification"], "alternate-framing-marker-pair")
        self.assertEqual(diag["alternate_framing_marker_replacements"], 7)

    def test_alternate_framing_candidate_with_trailing_nul_is_unverified(self) -> None:
        original, expected = self.make_alternate_framing_performance(
            corrupt_checksum_packet=4, trailing_nul=True
        )
        candidate = batch.normalize_cs1x_alternate_framing_candidate(original)
        self.assertIsNotNone(candidate)
        candidate_bytes, transform = candidate
        self.assertEqual(candidate_bytes, expected)
        self.assertEqual(transform["removed_terminal_nul_bytes"], 1)
        checksums = batch.checksum_diagnostics(candidate_bytes)
        self.assertEqual(checksums["checksum_invalid_packets"], [4])

    def test_alternate_framing_strict_candidate_is_saved_separately(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            inspector = root / "cs1x_inspect"
            inspector.write_text("stub")
            input_root = root / "input"
            input_root.mkdir()
            original, expected = self.make_alternate_framing_performance()
            source = input_root / "Alternate.syx"
            source.write_bytes(original)
            output_root = root / "out"
            calls = 0

            def fake_run(args, **kwargs):
                nonlocal calls
                calls += 1
                candidate_path = pathlib.Path(args[1])
                if candidate_path == source:
                    return CompletedProcess(args, 1, "no complete SysEx framing\\n", "bad markers")
                return CompletedProcess(args, 0, "name=Alternate parameter_decode=valid\\n", "")

            with patch.object(batch.subprocess, "run", side_effect=fake_run):
                report = batch.inspect_collection(inspector, input_root, output_root)

            self.assertEqual(calls, 3)
            self.assertEqual(report["alternate_framing_candidates"], 1)
            self.assertEqual(report["alternate_framing_checksum_valid_recoveries"], 1)
            info = report["results"][0]["alternate_framing_recovery"]
            self.assertEqual(info["status"], "derived-alternate-framing-checksum-valid")
            self.assertTrue(info["checksum_diagnostics"]["all_checksums_valid"])
            self.assertEqual(info["source_sha256"], hashlib.sha256(original).hexdigest())
            self.assertEqual(info["candidate_sha256"], hashlib.sha256(expected).hexdigest())
            recovered = output_root / "alternate_framing_checksum_valid" / "Alternate.syx"
            self.assertEqual(recovered.read_bytes(), expected)
            self.assertEqual(source.read_bytes(), original)

    def test_alternate_framing_bad_checksums_remain_separate(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            inspector = root / "cs1x_inspect"
            inspector.write_text("stub")
            input_root = root / "input"
            input_root.mkdir()
            original, expected = self.make_alternate_framing_performance(
                corrupt_checksum_packet=4, trailing_nul=True
            )
            source = input_root / "CryBass.syx"
            source.write_bytes(original)
            output_root = root / "out"
            calls = 0

            def fake_run(args, **kwargs):
                nonlocal calls
                calls += 1
                candidate_path = pathlib.Path(args[1])
                if candidate_path == source:
                    return CompletedProcess(args, 1, "no complete SysEx framing\\n", "bad markers")
                if "--allow-invalid-checksums" in args:
                    return CompletedProcess(
                        args, 1,
                        "checksum=INVALID parameter_decode=valid\\n",
                        "checksum mismatch",
                    )
                return CompletedProcess(args, 1, "checksum=INVALID\\n", "checksum mismatch")

            with patch.object(batch.subprocess, "run", side_effect=fake_run):
                report = batch.inspect_collection(inspector, input_root, output_root)

            self.assertEqual(calls, 4)
            self.assertEqual(report["alternate_framing_candidates"], 1)
            self.assertEqual(report["alternate_framing_checksum_valid_recoveries"], 0)
            info = report["results"][0]["alternate_framing_recovery"]
            self.assertEqual(
                info["status"],
                "candidate-alternate-framing-semantic-decoded-checksum-unverified",
            )
            self.assertEqual(info["removed_terminal_nul_bytes"], 1)
            self.assertEqual(info["checksum_diagnostics"]["checksum_invalid_packets"], [4])
            candidate_file = output_root / "alternate_framing_candidates" / "CryBass.syx"
            self.assertEqual(candidate_file.read_bytes(), expected)
            self.assertEqual(source.read_bytes(), original)

    def test_crlf_normalizer_rejects_wrong_prefix_and_unexpanded_packets(self) -> None:
        self.assertIsNone(batch.normalize_crlf_expansion_candidate(b"not-sysex"))
        self.assertIsNone(batch.normalize_crlf_expansion_candidate(bytes([0xF0, 0x43, 0xF7])))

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
