import pathlib
import unittest

import audit_mu50_h8_tables as audit


class Mu50H8TableAuditTests(unittest.TestCase):
    def test_swap_words(self):
        self.assertEqual(
            audit.swap_words(bytes([0x12, 0x34, 0x56, 0x78])),
            bytes([0x34, 0x12, 0x78, 0x56]),
        )

    def test_u16be_table_decode(self):
        spec = audit.TableSpec("test", 2, 2, 2, "u16be", "test", "fixture")
        self.assertEqual(
            audit.decode_values(bytes([0, 0, 0x08, 0x00, 0x04, 0x00]), spec),
            [0x0800, 0x0400],
        )

    def test_pitch_zero_and_octave_boundaries(self):
        table = [0x0800 - (i * 0x400 // 1200) for i in range(1201)]
        self.assertEqual(audit.pitch_word(0, 0, table)["pitch_word"], "0x1400")
        self.assertEqual(audit.pitch_word(1200, 0, table)["pitch_word"], "0x2400")
        self.assertEqual(audit.pitch_word(-1200, 0, table)["pitch_word"], "0xF800")

    def test_pitch_positive_and_negative_use_opposite_table_sides(self):
        table = [0x0800 - (i * 0x400 // 1200) for i in range(1201)]
        positive = audit.pitch_word(100, 0, table)
        negative = audit.pitch_word(-100, 0, table)
        self.assertEqual(positive["table_index"], 1100)
        self.assertEqual(negative["table_index"], 100)

    def test_pitch_type_cap_and_negative_normalization(self):
        table = [0x0800] * 1201
        self.assertEqual(audit.pitch_word(4800, 0xC0, table)["octave_exponent"], 3)
        self.assertEqual(audit.pitch_word(9600, 0x00, table)["octave_exponent"], 7)
        normalized = audit.pitch_word(-10800, 0x00, table)
        self.assertEqual(normalized["octave_exponent"], -8)
        self.assertEqual(normalized["mantissa_q11"], 0x0400)

    def test_pitch_word_matches_swp00_streaming_increment(self):
        self.assertEqual(audit.swp00_pitch_step(0x1400), 32768)
        self.assertEqual(audit.swp00_pitch_step(0x2400), 65536)
        self.assertEqual(audit.swp00_pitch_step(0xF800), 16384)

    def test_filter_key_scale_uses_complementary_branch_and_returns_magnitude(self):
        self.assertEqual(audit.filter_key_scale_correction(0x50, 0x20), 108)
        self.assertEqual(audit.filter_key_scale_correction(0x30, 0x20), 36)

    def test_global_level_and_effect_table_extents_are_evidence_gated(self):
        specs = {item.name: item for item in audit.TABLES}
        self.assertEqual(
            (specs["global_level_curve_0c67"].offset,
             specs["global_level_curve_0c67"].count), (0x0C67, 129)
        )
        self.assertEqual(
            (specs["control_curve_0ce8"].offset,
             specs["control_curve_0ce8"].count), (0x0CE8, 128)
        )
        self.assertEqual(
            (specs["effect_curve_0d68"].offset,
             specs["effect_curve_0d68"].count), (0x0D68, 256)
        )
        self.assertEqual(
            (specs["effect_curve_active_0e68"].offset,
             specs["effect_curve_active_0e68"].count), (0x0E68, 32)
        )

    def test_global_level_table_zero_is_separate_from_lookup_curve(self):
        # The table starts with 0x00, then the first nonzero input maps to 0x70.
        # 0x04B264 explicitly bypasses the table for input index zero.
        self.assertEqual(audit.TABLES[1].name, "global_level_curve_0c67")
        self.assertEqual(audit.TABLES[1].count, 129)

    def test_invalid_firmware_fingerprint_is_rejected(self):
        with self.assertRaises(audit.AuditError):
            audit.validate_firmware(bytes(audit.ROM_SIZE))

    def test_table_bounds_are_checked(self):
        spec = audit.TableSpec("outside", 7, 2, 2, "u16be", "test", "fixture")
        with self.assertRaises(audit.AuditError):
            audit.decode_values(bytes(10), spec)


if __name__ == "__main__":
    unittest.main()
