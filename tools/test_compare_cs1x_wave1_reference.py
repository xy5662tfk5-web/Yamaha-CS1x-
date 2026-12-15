#!/usr/bin/env python3
from __future__ import annotations

import io
import pathlib
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import compare_cs1x_wave1_reference as compare


class CompareStreamsTests(unittest.TestCase):
    def test_identical_streams(self) -> None:
        result = compare.compare_streams(io.BytesIO(b"abcdef"), io.BytesIO(b"abcdef"), chunk_size=2)
        self.assertTrue(result["byte_identical"])
        self.assertEqual(result["difference_count"], 0)
        self.assertEqual(result["reported_ranges"], [])

    def test_contiguous_difference_ranges(self) -> None:
        result = compare.compare_streams(
            io.BytesIO(b"abXXefYY"), io.BytesIO(b"abcdefZZ"), chunk_size=3
        )
        self.assertFalse(result["byte_identical"])
        self.assertEqual(result["difference_count"], 4)
        self.assertEqual(
            result["reported_ranges"],
            [{"start": 2, "end_exclusive": 4}, {"start": 6, "end_exclusive": 8}],
        )

    def test_length_mismatch(self) -> None:
        result = compare.compare_streams(io.BytesIO(b"abc"), io.BytesIO(b"ab"), chunk_size=2)
        self.assertTrue(result["length_mismatch"])
        self.assertEqual(result["difference_count"], 1)
        self.assertFalse(result["byte_identical"])

    def test_long_length_mismatch_drains_full_tail(self) -> None:
        result = compare.compare_streams(
            io.BytesIO(b"abcdefghi"), io.BytesIO(b"ab"), chunk_size=2
        )
        self.assertTrue(result["length_mismatch"])
        self.assertEqual(result["difference_count"], 7)
        self.assertEqual(
            result["reported_ranges"],
            [{"start": 2, "end_exclusive": 9}],
        )

    def test_reverse_long_length_mismatch_drains_full_tail(self) -> None:
        result = compare.compare_streams(
            io.BytesIO(b"ab"), io.BytesIO(b"abcdefghi"), chunk_size=2
        )
        self.assertTrue(result["length_mismatch"])
        self.assertEqual(result["difference_count"], 7)
        self.assertEqual(
            result["reported_ranges"],
            [{"start": 2, "end_exclusive": 9}],
        )


class WordByteOrderDiagnosticTests(unittest.TestCase):
    def test_swap_adjacent_bytes_in_16bit_words(self) -> None:
        self.assertEqual(
            compare.swap_adjacent_bytes_in_16bit_words(b"\x01\x02\x03\x04"),
            b"\x02\x01\x04\x03",
        )

    def test_word_byte_swap_requires_even_length(self) -> None:
        with self.assertRaisesRegex(ValueError, "even-length"):
            compare.swap_adjacent_bytes_in_16bit_words(b"abc")

    def test_wave1_reports_word_byte_swapped_reference_match(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            base = pathlib.Path(tmp)
            candidate = base / "candidate-wave1.bin"
            reference = base / "mu10.bin"
            source = bytearray(compare.WAVE1_SIZE)
            source[0x1234:0x1238] = b"\x11\x22\x33\x44"
            candidate.write_bytes(source)
            reference.write_bytes(
                compare.swap_adjacent_bytes_in_16bit_words(bytes(source))
            )

            report = compare.audit_wave1(candidate, reference)
            self.assertFalse(report["matches_known_mu10_reference_hashes"])
            self.assertTrue(
                report["diagnostic_16bit_word_byte_swap"]
                     ["provided_reference_byte_identical"]
            )
            self.assertTrue(
                report["diagnostic_16bit_word_byte_swap_comparison"]["byte_identical"]
            )
            self.assertFalse(report["byte_comparison"]["byte_identical"])


class WaveRomAuditTests(unittest.TestCase):
    def test_wave1_requires_exact_size(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            path = pathlib.Path(tmp) / "bad-wave1.bin"
            path.write_bytes(b"not-a-rom")
            with self.assertRaisesRegex(ValueError, "exactly 0x400000"):
                compare.audit_wave1(path)

    def test_wave2_requires_exact_size(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            path = pathlib.Path(tmp) / "bad-wave2.bin"
            path.write_bytes(b"not-a-rom")
            with self.assertRaisesRegex(ValueError, "exactly 0x80000"):
                compare.audit_wave2(path)

    def test_exact_subimage_search_reports_unaligned_matches(self) -> None:
        needle = b"wave-rom2-content"
        haystack = b"prefix" + needle + b"middle" + needle + b"suffix"
        self.assertEqual(
            compare.find_exact_subimage_offsets(needle, haystack),
            [6, 29],
        )

    def test_wave2_flags_all_ff_uniform_placeholder(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            path = pathlib.Path(tmp) / "wave2-placeholder.bin"
            path.write_bytes(bytes([0xFF]) * compare.WAVE2_SIZE)
            report = compare.audit_wave2(path)
            self.assertEqual(
                report["identity_status"],
                "uniform-fill-pattern-placeholder-suspected",
            )
            profile = report["content_profile"]
            self.assertEqual(profile["distinct_byte_values"], 1)
            self.assertEqual(profile["uniform_fill_byte"], "0xFF")
            self.assertEqual(profile["ff_byte_count"], compare.WAVE2_SIZE)
            self.assertEqual(profile["shannon_entropy_bits_per_byte"], 0.0)

    def test_wave2_nonuniform_image_is_not_flagged_as_fill_placeholder(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            path = pathlib.Path(tmp) / "wave2-pattern.bin"
            image = bytes(range(256)) * (compare.WAVE2_SIZE // 256)
            self.assertEqual(len(image), compare.WAVE2_SIZE)
            path.write_bytes(image)
            report = compare.audit_wave2(path)
            self.assertEqual(
                report["identity_status"],
                "size-valid-content-not-yet-catalogued",
            )
            profile = report["content_profile"]
            self.assertEqual(profile["distinct_byte_values"], 256)
            self.assertEqual(profile["shannon_entropy_bits_per_byte"], 8.0)
            self.assertIsNone(profile["uniform_fill_byte"])

    def test_wave2_searches_inside_mu10_reference(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            base = pathlib.Path(tmp)
            wave2 = base / "wave2.bin"
            reference = base / "mu10.bin"
            payload = bytearray(compare.WAVE2_SIZE)
            payload[0x1a2b] = 0x5A
            reference_data = bytearray(compare.WAVE1_SIZE)
            offset = 0x12345  # deliberately not aligned to a ROM block boundary
            reference_data[offset:offset + len(payload)] = payload
            wave2.write_bytes(payload)
            reference.write_bytes(reference_data)

            report = compare.audit_wave2(wave2, reference)
            search = report["mu10_reference_search"]
            self.assertTrue(search["exact_subimage_found"])
            self.assertEqual(search["matching_offsets"], [f"0x{offset:06X}"])
            self.assertFalse(search["reference"]["matches_known_mu10_reference_hashes"])

    def test_wave2_reports_no_exact_reference_subimage(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            base = pathlib.Path(tmp)
            wave2 = base / "wave2.bin"
            reference = base / "mu10.bin"
            wave2.write_bytes(bytes([0xA5]) * compare.WAVE2_SIZE)
            reference.write_bytes(bytes([0x5A]) * compare.WAVE1_SIZE)

            report = compare.audit_wave2(wave2, reference)
            search = report["mu10_reference_search"]
            self.assertFalse(search["exact_subimage_found"])
            self.assertEqual(search["matching_offsets"], [])

    def test_wave1_reference_byte_comparison(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            base = pathlib.Path(tmp)
            left = base / "wave1.bin"
            right = base / "mu10.bin"
            payload = bytearray(compare.WAVE1_SIZE)
            payload[0x1234] = 0x55
            left.write_bytes(payload)
            right.write_bytes(payload)
            report = compare.audit_wave1(left, right)
            comparison = report["byte_comparison"]
            self.assertTrue(comparison["byte_identical"])
            self.assertEqual(comparison["difference_count"], 0)
            self.assertFalse(report["provided_reference"]["matches_known_mu10_reference_hashes"])

            payload[0x1234] ^= 0xFF
            right.write_bytes(payload)
            report = compare.audit_wave1(left, right)
            comparison = report["byte_comparison"]
            self.assertFalse(comparison["byte_identical"])
            self.assertEqual(comparison["difference_count"], 1)
            self.assertEqual(
                comparison["reported_ranges"],
                [{"start": 0x1234, "end_exclusive": 0x1235}],
            )


if __name__ == "__main__":
    unittest.main()
