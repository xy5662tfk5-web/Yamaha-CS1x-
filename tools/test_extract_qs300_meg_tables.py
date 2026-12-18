from __future__ import annotations
import importlib.util
import pathlib
import unittest

SCRIPT = pathlib.Path(__file__).with_name("extract_qs300_meg_tables.py")
SPEC = importlib.util.spec_from_file_location("extract_qs300_meg_tables", SCRIPT)
assert SPEC and SPEC.loader
M = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(M)

class Qs300MegTablesTest(unittest.TestCase):
    def test_profile_counts_and_ranges(self):
        image = bytearray(M.ROM_SIZE)
        for spec in M.TABLES.values():
            if spec["offset"]:
                o,n=spec["offset"]; image[o:o+n]=bytes(range(n))
            o,n=spec["constants"]; image[o:o+n]=bytes(range(n))
        d=M.extract(bytes(image))
        self.assertEqual(len(d["profiles"]["variant_0"]["offset_registers"]), 0x1B)
        self.assertEqual(len(d["profiles"]["variant_0"]["constant_registers"]), 0x2D)
        self.assertEqual(len(d["profiles"]["variant_1"]["offset_registers"]), 0x0A)
        self.assertEqual(len(d["profiles"]["variant_2"]["constant_registers"]), 0x4F)
        self.assertTrue(d["profiles"]["variant_2"]["writes_global_meg_control_register_0x04"])
        self.assertFalse(d["runtime_values_extracted"])

    def test_register_address_math(self):
        self.assertEqual([x["swp00_offset"] for x in M._rows([0,9,0x3F],0x180)],
                         [0x180,0x192,0x1FE])
        self.assertEqual([x["swp00_offset"] for x in M._rows([0,0x6D,0xBB],0x200)],
                         [0x200,0x2DA,0x376])

    def test_duplicate_and_out_of_range_indices_rejected(self):
        with self.assertRaisesRegex(ValueError,"duplicate"):
            M._rows([1,1],0x180)
        with self.assertRaisesRegex(ValueError,"outside"):
            M._rows([0x40],0x180)

if __name__ == "__main__":
    unittest.main()
