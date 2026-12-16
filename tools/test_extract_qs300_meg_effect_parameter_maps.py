from __future__ import annotations

import importlib.util
import pathlib
import unittest

SCRIPT = pathlib.Path(__file__).with_name("extract_qs300_meg_effect_parameter_maps.py")
SPEC = importlib.util.spec_from_file_location("extract_qs300_meg_effect_parameter_maps", SCRIPT)
assert SPEC and SPEC.loader
M = importlib.util.module_from_spec(SPEC)
import sys
sys.modules[SPEC.name] = M
SPEC.loader.exec_module(M)


class Qs300MegEffectParameterMapsTest(unittest.TestCase):
    def make_image(self):
        image = bytearray(M.ROM_SIZE)
        image[M.SCALAR_REGISTER_INDEX_ADDRESS] = 0x77
        values = [i * 2 for i in range(M.SCALAR_LUT_COUNT)]
        for index, value in enumerate(values):
            pos = M.SCALAR_LUT_ADDRESS + index * 2
            image[pos:pos + 2] = value.to_bytes(2, "big")
        for name, address in M.EFFECT_GROUPS.items():
            start = list(M.EFFECT_GROUPS).index(name) * 4
            image[address:address + 4] = bytes([0x72 + start, 0x71 + start,
                                                 0x6F + start, 0x73 + start])
        return bytes(image)

    def test_scalar_lut_has_128_words_and_index_0x77(self):
        data = M.extract(self.make_image())
        lut = data["scalar_parameter_lut"]
        self.assertEqual(lut["entry_count"], 128)
        self.assertEqual(len(lut["values"]), 128)
        self.assertEqual(lut["destination_ram_index"], 0x77)
        self.assertEqual(lut["swp00_constant_address"], "0x2EE")
        self.assertEqual(lut["min"], 0)
        self.assertEqual(lut["max"], 254)

    def test_effect_E_and_F_group_selection(self):
        data = M.extract(self.make_image())
        e = data["effect_handlers"]["E"]
        f = data["effect_handlers"]["F"]
        self.assertEqual(e["selector_byte"], 0x45)
        self.assertEqual(f["selector_byte"], 0x46)
        self.assertEqual(e["effect_name"], "Rotary Speaker")
        self.assertEqual(f["effect_name"], "Tremolo")
        self.assertEqual(e["variation_type_msb"], 0x45)
        self.assertEqual(f["variation_type_msb"], 0x46)
        self.assertEqual(len(e["register_groups"]), 4)
        self.assertEqual(len(f["register_groups"]), 2)
        self.assertEqual(e["handler"], 0x028AEE)
        self.assertEqual(f["handler"], 0x028B34)

    def test_register_group_validation(self):
        image = bytearray(self.make_image())
        image[M.EFFECT_GROUPS["group_1"]:M.EFFECT_GROUPS["group_1"] + 4] = b"\x72\x72\x6f\x73"
        with self.assertRaisesRegex(ValueError, "duplicate"):
            M.extract(bytes(image))

        image = bytearray(self.make_image())
        image[M.EFFECT_GROUPS["group_2"]] = 0xC0
        with self.assertRaisesRegex(ValueError, "exceeds"):
            M.extract(bytes(image))

    def test_scalar_lut_must_be_monotonic_and_10_bit(self):
        image = bytearray(self.make_image())
        pos = M.SCALAR_LUT_ADDRESS + 10 * 2
        image[pos:pos + 2] = (1).to_bytes(2, "big")
        with self.assertRaisesRegex(ValueError, "monotonically"):
            M.extract(bytes(image))

        image = bytearray(self.make_image())
        pos = M.SCALAR_LUT_ADDRESS + 127 * 2
        image[pos:pos + 2] = (0x0400).to_bytes(2, "big")
        with self.assertRaisesRegex(ValueError, "10-bit"):
            M.extract(bytes(image))

    def test_calculate_effect_E_and_F_partial_words(self):
        lut = [0] * 128
        lut[127] = 0x0376
        result = M.calculate_coefficient_groups(lut, 127)

        self.assertEqual(result["base_coefficient"], 0x0376)
        self.assertEqual(
            result["effect_E"]["generic_group_words"],
            [0x033B, 0x033B, 0x0100, 0x03C0],
        )
        self.assertEqual(
            result["effect_E"]["special_group_4_words"],
            [0x0376, 0x037F, 0x0100, 0x03C0],
        )
        self.assertEqual(
            result["effect_F"]["normal_group_words"],
            [0x0376, 0x0376, 0x00FF, 0x03C0],
        )
        self.assertFalse(result["complete_meg_image"])

    def test_extract_can_attach_partial_coefficient_words_to_rom_groups(self):
        data = M.extract(self.make_image(), parameter_value=0)
        calculated = data["calculated_partial_coefficients"]
        e_group1 = calculated["effect_E"]["groups"]["group_1"]
        e_group4 = calculated["effect_E"]["groups"]["group_4"]
        f_group2 = calculated["effect_F"]["groups"]["group_2"]

        self.assertEqual([x["coefficient_word"] for x in e_group1],
                         ["0x0000", "0x0000", "0x0100", "0x03C0"])
        self.assertEqual([x["coefficient_word"] for x in e_group4],
                         ["0x0000", "0x0080", "0x0100", "0x03C0"])
        self.assertEqual([x["coefficient_word"] for x in f_group2],
                         ["0x0000", "0x0000", "0x00F5", "0x03C0"])

    def test_partial_calculator_rejects_out_of_range_input(self):
        with self.assertRaisesRegex(ValueError, "0..127"):
            M.calculate_coefficient_groups([0] * 128, 128)

    def test_wrong_rom_size_or_scalar_slot_is_rejected(self):
        with self.assertRaisesRegex(ValueError, "normalized QS300 ROM"):
            M.extract(b"\x00" * 16)
        image = bytearray(self.make_image())
        image[M.SCALAR_REGISTER_INDEX_ADDRESS] = 0x76
        with self.assertRaisesRegex(ValueError, "unexpected scalar"):
            M.extract(bytes(image))


if __name__ == "__main__":
    unittest.main()
