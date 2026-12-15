from __future__ import annotations
import importlib.util
import pathlib
import unittest

SCRIPT = pathlib.Path(__file__).with_name("build_qs300_sample_map.py")
SPEC = importlib.util.spec_from_file_location("build_qs300_sample_map", SCRIPT)
assert SPEC and SPEC.loader
M = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(M)


def descriptor(*, format_code=2, control_low=0, attack=10, loop=20,
               anchor=1000, low=0, high=127):
    raw = bytearray(16)
    raw[0:3] = bytes([0, 60, 0])
    raw[4:6] = attack.to_bytes(2, "big")
    raw[7:9] = loop.to_bytes(2, "big")
    raw[9:12] = anchor.to_bytes(3, "big")
    raw[12] = (format_code << 6) | control_low
    raw[14] = low
    raw[15] = high | 0x80
    return bytes(raw)


class Qs300SampleMapTest(unittest.TestCase):
    def test_all_four_format_footprints(self):
        expected = {0: (980, 62), 1: (984, 48), 2: (990, 31), 3: (991, 30)}
        for code, (start, length) in expected.items():
            decoded = M.decode_descriptor(descriptor(format_code=code))
            window = M.calculate_sample_window(decoded)
            self.assertEqual(window["data_address"], start)
            self.assertEqual(window["encoded_byte_length"], length)

    def test_pcm12_fraction_and_terminal_key(self):
        raw = descriptor(format_code=1, control_low=0x20, attack=3, loop=11, low=24, high=100)
        decoded = M.decode_descriptor(raw)
        window = M.calculate_sample_window(decoded)
        self.assertGreater(window["encoded_byte_length"], 0)
        self.assertEqual(decoded["key_low"], 24)
        self.assertEqual(decoded["key_high"], 100)
        self.assertTrue(decoded["terminal_range_flag"])

    def test_window_rejects_negative_start(self):
        raw = bytearray(descriptor(format_code=2, attack=10, anchor=5))
        decoded = M.decode_descriptor(bytes(raw))
        with self.assertRaisesRegex(M.SampleBuildError, "negative"):
            M.calculate_sample_window(decoded)

    def test_build_sample_map_emits_runtime_psv_and_counts(self):
        directory = {
            "status": "QS300 SubCPU AWM2 directory extracted",
            "rom_addresses": {"descriptor_count": 1},
            "wave_groups": [{
                "wave_number": 37,
                "descriptors": [{"descriptor_index": 0,
                    "raw_hex": descriptor().hex()}]
            }]
        }
        psv, report = M.build_sample_map(directory, bytes(0x400000))
        self.assertIn("qs300-sample-0000|", psv)
        self.assertEqual(report["summary"]["descriptor_count"], 1)
        self.assertEqual(report["summary"]["invalid_span_count"], 0)

    def test_out_of_rom_span_fails_closed(self):
        directory = {
            "status": "QS300 SubCPU AWM2 directory extracted",
            "rom_addresses": {"descriptor_count": 1},
            "wave_groups": [{
                "wave_number": 1,
                "descriptors": [{"descriptor_index": 0,
                    "raw_hex": descriptor(format_code=0, attack=4, loop=8,
                        anchor=0x3FFFFC).hex()}]
            }]
        }
        with self.assertRaisesRegex(M.SampleBuildError, "exceed"):
            M.build_sample_map(directory, bytes(0x400000))


if __name__ == "__main__":
    unittest.main()
