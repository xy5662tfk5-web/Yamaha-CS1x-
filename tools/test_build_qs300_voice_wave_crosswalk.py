from __future__ import annotations
import importlib.util
import pathlib
import unittest

SCRIPT = pathlib.Path(__file__).with_name("build_qs300_voice_wave_crosswalk.py")
SPEC = importlib.util.spec_from_file_location("build_qs300_voice_wave_crosswalk", SCRIPT)
assert SPEC and SPEC.loader
M = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(M)


class Qs300VoiceWaveCrosswalkTest(unittest.TestCase):
    def fixture(self):
        catalog = {
            "schema": "qs300_voice_catalog_v1",
            "voices": [{"name": "GrandTest", "original_bank": "test", "default_program": 1,
                "elements": [{"element": 1, "wave_number": 37, "key_low": 0, "key_high": 127,
                    "velocity_low": 1, "velocity_high": 127, "note_shift_raw": 64,
                    "detune_raw": 64, "address_offset_raw": 0}]}]
        }
        directory = {
            "status": "QS300 SubCPU AWM2 directory extracted",
            "wave_groups": [{"wave_number": 37, "first_descriptor": 100, "descriptor_count": 2,
                "descriptors": [
                    {"descriptor_index": 100, "key_low": 0, "key_high": 63,
                     "sample_control_byte": 0x40, "terminal_range_flag": False},
                    {"descriptor_index": 101, "key_low": 64, "key_high": 127,
                     "sample_control_byte": 0x80, "terminal_range_flag": True},
                ]}]
        }
        return catalog, directory

    def test_joins_element_to_two_descriptor_zones(self):
        catalog, directory = self.fixture()
        out = M.build_crosswalk(catalog, directory)
        self.assertEqual(out["summary"]["active_elements"], 1)
        self.assertEqual(out["summary"]["intersecting_element_descriptor_pairs"], 2)
        self.assertEqual([x["key_low"] for x in out["elements"][0]["descriptor_overlaps"]], [0, 64])

    def test_missing_wave_group_is_rejected(self):
        catalog, directory = self.fixture()
        catalog["voices"][0]["elements"][0]["wave_number"] = 200
        with self.assertRaisesRegex(M.CrosswalkError, "missing groups"):
            M.build_crosswalk(catalog, directory)

    def test_no_key_zone_overlap_is_rejected(self):
        catalog, directory = self.fixture()
        catalog["voices"][0]["elements"][0]["key_low"] = 120
        directory["wave_groups"][0]["descriptors"][1]["key_high"] = 119
        with self.assertRaisesRegex(M.CrosswalkError, "without any descriptor zone"):
            M.build_crosswalk(catalog, directory)


if __name__ == "__main__":
    unittest.main()
