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
        with self.assertRaisesRegex(ValueError, "outside"):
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

    def test_wrong_rom_size_or_scalar_slot_is_rejected(self):
        with self.assertRaisesRegex(ValueError, "normalized QS300 ROM"):
            M.extract(b"\x00" * 16)
        image = bytearray(self.make_image())
        image[M.SCALAR_REGISTER_INDEX_ADDRESS] = 0x76
        with self.assertRaisesRegex(ValueError, "unexpected scalar"):
            M.extract(bytes(image))


if __name__ == "__main__":
    unittest.main()
