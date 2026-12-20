from __future__ import annotations
import importlib.util
import math
import pathlib
import unittest

SCRIPT = pathlib.Path(__file__).with_name("extract_qs300_awm2_tables.py")
SPEC = importlib.util.spec_from_file_location("extract_qs300_awm2_tables", SCRIPT)
assert SPEC and SPEC.loader
M = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(M)


class Qs300Awm2DirectoryTest(unittest.TestCase):
    def make_image(self):
        image = bytearray(M.ROM_SIZE)
        for index in range(M.POINTER_COUNT):
            value = (index * M.DESCRIPTOR_BYTES) // M.WAVE_GROUP_COUNT
            value = (value // 16) * 16
            if index == M.POINTER_COUNT - 1:
                value = M.DESCRIPTOR_BYTES
            offset = M.WAVE_NUMBER_TABLE + index * 2
            image[offset:offset + 2] = value.to_bytes(2, "big")
        for index in range(M.DESCRIPTOR_COUNT):
            row = bytearray(16)
            row[12], row[14], row[15] = 0x40, 0, 0xFF
            start = M.DESCRIPTOR_BASE + index * 16
            image[start:start + 16] = row
        for index in range(M.PITCH_CURVE_ENTRIES):
            word = int(round(2048.0 * math.pow(2.0, -index / 1200.0)))
            start = M.PITCH_CURVE_BASE + index * 2
            image[start:start + 2] = word.to_bytes(2, "big")
        return image

    def test_directory_counts_and_record_fields(self):
        report = M.extract_directory(bytes(self.make_image()))
        self.assertEqual(report["rom_addresses"]["wave_group_count"], 246)
        self.assertEqual(report["rom_addresses"]["descriptor_count"], 1141)
        self.assertEqual(len(report["wave_groups"]), 246)
        self.assertEqual(sum(g["descriptor_count"] for g in report["wave_groups"]), 1141)
        first = report["wave_groups"][0]["descriptors"][0]
        self.assertEqual(first["sample_control_byte"], 0x40)
        self.assertEqual(first["key_low"], 0)
        self.assertEqual(first["key_high"], 0x7F)
        self.assertTrue(first["terminal_range_flag"])

    def test_pitch_curve_matches_rom_fingerprint_and_formula(self):
        report = M.extract_directory(bytes(self.make_image()))
        pitch = report["pitch_curve"]
        self.assertEqual(pitch["status"], "verified QS300 cents-to-mantissa pitch curve")
        self.assertEqual(pitch["normalized_rom_address"], "0x2D99A")
        self.assertEqual(pitch["entry_count"], 1201)
        self.assertEqual(pitch["first_word"], "0x0800")
        self.assertEqual(pitch["last_word"], "0x0400")
        self.assertEqual(pitch["unique_word_count"], 999)
        self.assertEqual(pitch["sha256"], M.PITCH_CURVE_SHA256)
        self.assertTrue(pitch["verified_all_entries"])

    def test_corrupt_pitch_curve_is_rejected(self):
        image = self.make_image()
        image[M.PITCH_CURVE_BASE + 50] ^= 1
        with self.assertRaisesRegex(M.DirectoryError, "pitch curve table SHA-256 mismatch"):
            M.extract_directory(bytes(image))

    def test_bad_terminal_pointer_is_rejected(self):
        image = self.make_image()
        offset = M.WAVE_NUMBER_TABLE + (M.POINTER_COUNT - 1) * 2
        image[offset:offset + 2] = (0x4740).to_bytes(2, "big")
        with self.assertRaisesRegex(M.DirectoryError, "terminal pointer"):
            M.extract_directory(bytes(image))

    def test_bad_alignment_is_rejected(self):
        image = self.make_image()
        offset = M.WAVE_NUMBER_TABLE + 10 * 2
        image[offset:offset + 2] = (0x123).to_bytes(2, "big")
        with self.assertRaisesRegex(M.DirectoryError, "aligned"):
            M.extract_directory(bytes(image))

    def test_qs300_mu50_table_comparison(self):
        qs = self.make_image()
        mu = bytearray(M.ROM_SIZE)
        desc = qs[M.DESCRIPTOR_BASE:M.DESCRIPTOR_BASE + M.DESCRIPTOR_BYTES]
        ptr = qs[M.WAVE_NUMBER_TABLE:M.WAVE_NUMBER_TABLE + M.POINTER_COUNT * 2]
        mu[M.MU50_DESCRIPTOR_BASE:M.MU50_DESCRIPTOR_BASE + M.DESCRIPTOR_BYTES] = desc
        mu[M.MU50_POINTER_TABLE:M.MU50_POINTER_TABLE + M.POINTER_COUNT * 2] = ptr
        self.assertTrue(M.compare_mu50(bytes(qs), bytes(mu))["both_tables_byte_identical"])
        mu[M.MU50_DESCRIPTOR_BASE + 3] ^= 1
        result = M.compare_mu50(bytes(qs), bytes(mu))
        self.assertFalse(result["descriptor_table_byte_identical"])
        self.assertTrue(result["wave_number_pointer_table_byte_identical"])

    def test_word_swap(self):
        self.assertEqual(M.word_swap_16(bytes.fromhex("00112233")), bytes.fromhex("11003322"))


if __name__ == "__main__":
    unittest.main()
