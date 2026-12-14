#!/usr/bin/env python3
from __future__ import annotations

import pathlib
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import audit_cs1x_main_rom as audit


class MainRomAuditTests(unittest.TestCase):
    def test_word_byte_swap(self) -> None:
        self.assertEqual(
            audit.swap_adjacent_bytes_in_16bit_words(b"\x01\x02\x03\x04"),
            b"\x02\x01\x04\x03",
        )

    def test_word_byte_swap_rejects_odd_length(self) -> None:
        with self.assertRaisesRegex(ValueError, "even-length"):
            audit.swap_adjacent_bytes_in_16bit_words(b"abc")

    def test_reset_vector_big_endian_candidate(self) -> None:
        result = audit.decode_reset_vector(b"\x00\x01\x23\x45" + b"\x00")
        self.assertEqual(result["big_endian_u32_candidate"], "0x00012345")
        self.assertEqual(result["low_20_bit_candidate"], "0x12345")
        self.assertTrue(result["low_24_bit_value_falls_inside_1mib_range"])

    def test_audit_requires_exact_one_mib_size(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            path = pathlib.Path(tmp) / "bad-main.bin"
            path.write_bytes(b"not-a-main-rom")
            with self.assertRaisesRegex(ValueError, "exactly 0x100000"):
                audit.audit_main_rom(path)

    def test_audit_hashes_raw_image_and_reports_reference_word_swap(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            candidate = root / "candidate.bin"
            reference = root / "reference.bin"
            image = bytearray(audit.MAIN_ROM_SIZE)
            image[:4] = b"\x00\x00\x12\x34"
            image[0x100:0x104] = b"\x11\x22\x33\x44"
            candidate.write_bytes(image)
            reference.write_bytes(
                audit.swap_adjacent_bytes_in_16bit_words(bytes(image))
            )

            result = audit.audit_main_rom(candidate, reference)
            self.assertEqual(
                result["actual_untouched_image"]["size_bytes"],
                audit.MAIN_ROM_SIZE,
            )
            self.assertEqual(
                result["actual_untouched_image"]["sha256"],
                audit.digest_bytes(bytes(image))["sha256"],
            )
            self.assertEqual(
                result["identity_status"],
                "matches-local-reference-after-diagnostic-word-byte-swap",
            )
            comparison = result["reference_comparison"]
            self.assertFalse(comparison["raw_byte_identical"])
            self.assertTrue(comparison["diagnostic_word_byte_swap_identical"])
            self.assertEqual(
                result["identity_status"],
                "matches-local-reference-after-diagnostic-word-byte-swap",
            )
            self.assertEqual(candidate.read_bytes(), bytes(image))

    def test_reference_must_also_be_one_mib(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            candidate = root / "candidate.bin"
            reference = root / "reference.bin"
            candidate.write_bytes(bytes(audit.MAIN_ROM_SIZE))
            reference.write_bytes(b"short")
            with self.assertRaisesRegex(ValueError, "Reference Main ROM"):
                audit.audit_main_rom(candidate, reference)


if __name__ == "__main__":
    unittest.main()
