#!/usr/bin/env python3
from __future__ import annotations

import io
import pathlib
import sys
import tempfile
import unittest
import zipfile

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



class Mu10ZipReferenceTests(unittest.TestCase):
    @staticmethod
    def write_archive(path: pathlib.Path, payload: bytes, member: str = "xr709a0.ic11") -> None:
        with zipfile.ZipFile(path, "w", compression=zipfile.ZIP_STORED) as archive:
            archive.writestr(member, payload)

    def test_reference_audit_reads_named_member_from_zip(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            archive = pathlib.Path(tmp) / "mu10.zip"
            self.write_archive(archive, bytes(compare.WAVE1_SIZE), "roms/xr709a0.ic11")
            report = compare.audit_reference_file(archive)
            self.assertEqual(report["archive_member"], "roms/xr709a0.ic11")
            self.assertEqual(report["digest"]["size_bytes"], compare.WAVE1_SIZE)
            self.assertFalse(report["matches_known_mu10_reference_hashes"])

    def test_wave1_can_compare_directly_to_zip_member(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            base = pathlib.Path(tmp)
            wave1 = base / "cs1x-wave1.bin"
            archive = base / "mu10.zip"
            payload = bytearray(compare.WAVE1_SIZE)
            payload[0x12345] = 0xA7
            wave1.write_bytes(payload)
            self.write_archive(archive, bytes(payload))
            report = compare.audit_wave1(wave1, archive)
            self.assertTrue(report["byte_comparison"]["byte_identical"])
            self.assertEqual(
                report["provided_reference"]["archive_member"],
                "xr709a0.ic11",
            )

    def test_wave2_subimage_search_reads_zip_member(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            base = pathlib.Path(tmp)
            wave2 = base / "cs1x-wave2.bin"
            archive = base / "mu10.zip"
            wave2_data = bytearray(compare.WAVE2_SIZE)
            wave2_data[0x1A2B] = 0x5A
            reference_data = bytearray(compare.WAVE1_SIZE)
            offset = 0x23457
            reference_data[offset:offset + len(wave2_data)] = wave2_data
            wave2.write_bytes(wave2_data)
            self.write_archive(archive, bytes(reference_data))
            report = compare.audit_wave2(wave2, archive)
            search = report["mu10_reference_search"]
            self.assertTrue(search["exact_subimage_found"])
            self.assertEqual(search["matching_offsets"], [f"0x{offset:06X}"])

    def test_zip_without_expected_mu10_member_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            archive = pathlib.Path(tmp) / "wrong.zip"
            self.write_archive(archive, bytes(compare.WAVE1_SIZE), "not-the-wave-rom.bin")
            with self.assertRaisesRegex(ValueError, "does not contain"):
                compare.audit_reference_file(archive)

    def test_zip_member_with_wrong_size_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            archive = pathlib.Path(tmp) / "short.zip"
            self.write_archive(archive, b"short image")
            with self.assertRaisesRegex(ValueError, "must be exactly 0x400000"):
                compare.audit_reference_file(archive)

if __name__ == "__main__":
    unittest.main()
