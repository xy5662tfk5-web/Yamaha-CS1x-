from __future__ import annotations
import importlib.util
import pathlib
import tempfile
import unittest

SCRIPT = pathlib.Path(__file__).with_name("build_qs300_reference_bundle.py")
SPEC = importlib.util.spec_from_file_location("build_qs300_reference_bundle", SCRIPT)
assert SPEC and SPEC.loader
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


def minimal_catalog():
    return {
        "schema": "qs300_voice_catalog_v1",
        "summary": {"active_element_count": 1, "wave_number_count": 1},
        "voices": [{
            "name": "GrandTest", "elements": [{
                "element": 1, "wave_number": 37,
                "key_low": 0, "key_high": 127,
                "velocity_low": 1, "velocity_high": 127,
                "note_shift_raw": 64, "detune_raw": 64
            }]
        }]
    }


def minimal_sample_report():
    return {
        "summary": {"descriptor_count": 1},
        "descriptors": [{
            "descriptor_index": 0, "wave_number": 37,
            "data_address": 100, "encoded_byte_length": 32,
            "loop_anchor_address": 110, "pre_loop_samples": 10,
            "loop_samples": 20, "format_name": "pcm8",
            "format_control": 0x80, "root_key": 60,
            "fine_tune_cents": 0, "key_low": 0, "key_high": 127,
            "sample_id": "qs300-sample-0000"
        }]
    }


def minimal_directory():
    return {
        "wave_groups": [{
            "wave_number": 37,
            "descriptors": [{
                "descriptor_index": 0, "key_low": 0, "key_high": 127,
                "raw_hex": "003c0000000a00001400006e800000ff"
            }]
        }]
    }


class Qs300ReferenceBundleTest(unittest.TestCase):
    def test_transport_performance_record_is_317_bytes(self):
        record = MODULE.make_performance_record("GrandTest", 0, 0)
        self.assertEqual(len(record), 317)
        self.assertEqual(record[0], 0xF0)
        self.assertEqual(record[-1], 0xF7)

    def test_bank_lsb_is_encoded_into_layer_selector(self):
        record = MODULE.make_performance_record("GrandTest", 3, 4)
        # Seventh packet is the first layer packet; its address precedes data.
        self.assertEqual(record[57 + 32 + 20 + 5 + 2], 3)

    def test_voice_map_uses_nine_column_model_transport_fields_and_marks_hypothesis(self):
        catalog = minimal_catalog()
        report = minimal_sample_report()
        report["wave_groups_by_number"] = {"37": [0]}
        text, summary = MODULE.build_voice_map(catalog, report)
        self.assertEqual(summary["zone_count"], 1)
        row = next(line for line in text.splitlines() if line and not line.startswith("#"))
        fields = row.split("|")
        self.assertEqual(len(fields), 33)
        self.assertEqual(fields[2:4], ["0", "1"])
        self.assertEqual(fields[10], "0x0800")
        self.assertEqual(fields[12], "hypothesis")
        self.assertEqual(fields[-1], "0")

    def test_bundle_build_requires_full_source_rom_pair(self):
        with tempfile.TemporaryDirectory() as temp:
            output = pathlib.Path(temp) / "out"
            with self.assertRaises(Exception):
                MODULE.build_bundle(minimal_catalog(), minimal_directory(),
                                    pathlib.Path(temp) / "missing.zip", output)


if __name__ == "__main__":
    unittest.main()
