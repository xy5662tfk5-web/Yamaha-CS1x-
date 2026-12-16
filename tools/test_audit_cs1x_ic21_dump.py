from __future__ import annotations

import importlib.util
import pathlib
import sys
import unittest

SCRIPT = pathlib.Path(__file__).with_name("audit_cs1x_ic21_dump.py")
SPEC = importlib.util.spec_from_file_location("audit_cs1x_ic21_dump", SCRIPT)
assert SPEC and SPEC.loader
M = importlib.util.module_from_spec(SPEC)
sys.modules[SPEC.name] = M
SPEC.loader.exec_module(M)


class Cs1xIc21DumpAuditTest(unittest.TestCase):
    def test_valid_candidate_is_fingerprinted_and_bus_window_stays_hypothesis(self):
        data = bytes((i * 73 + 19) & 0xFF for i in range(M.IC21_BYTES))
        report = M.audit_ic21(data, source_name="ic21-readback.bin")
        self.assertEqual(report["chip"]["reference_designator"], "IC21")
        self.assertEqual(report["fingerprint"]["size_bytes"], 0x80000)
        self.assertEqual(report["status"], "candidate_readback_unverified")
        self.assertEqual(
            report["candidate_bus_mapping"]["wave2_contiguous_candidate"]["base"],
            "0x400000",
        )
        self.assertEqual(
            report["candidate_bus_mapping"]["evidence"],
            "hypothesis_only_until IC21 CE/OE/address decode is traced",
        )

    def test_uniform_ff_and_zero_placeholders_are_rejected(self):
        with self.assertRaisesRegex(M.DumpAuditError, "uniform fill 0xFF"):
            M.audit_ic21(b"\xFF" * M.IC21_BYTES)
        with self.assertRaisesRegex(M.DumpAuditError, "uniform fill 0x00"):
            M.audit_ic21(b"\x00" * M.IC21_BYTES)

    def test_wrong_size_is_rejected(self):
        with self.assertRaisesRegex(M.DumpAuditError, "exactly 0x80000"):
            M.audit_ic21(b"\x55" * (M.IC21_BYTES - 1))

    def test_exact_duplicate_of_wave1_subrange_is_reported(self):
        data = bytes((i * 29 + 7) & 0xFF for i in range(M.IC21_BYTES))
        wave1 = b"\xFF" * 0x10000 + data + b"\xA5" * (M.WAVE1_BYTES - 0x10000 - len(data))
        report = M.audit_ic21(data, wave1=wave1)
        comparison = report["wave1_comparison"]
        self.assertTrue(comparison["exact_duplicate_of_wave1_subrange"])
        self.assertEqual(comparison["duplicate_offset"], "0x010000")

    def test_page_crc_count_and_statistics(self):
        data = bytes((i * 11 + (i >> 8)) & 0xFF for i in range(M.IC21_BYTES))
        report = M.audit_ic21(data)
        self.assertEqual(len(report["page_crc32"]), 0x80)
        self.assertEqual(report["content_statistics"]["page_count"], 0x80)
        self.assertGreater(report["content_statistics"]["unique_byte_values"], 200)
        self.assertGreater(report["content_statistics"]["entropy_bits_per_byte"], 6.0)


if __name__ == "__main__":
    unittest.main()
