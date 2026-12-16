from __future__ import annotations
import importlib.util
import pathlib
import tempfile
import unittest
import hashlib
import zlib
import zipfile
from unittest.mock import patch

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
    def _mame_fixture(self):
        first = b"A" * 16
        second = b"B" * 16
        combined = first + second
        patches = (
            patch.object(M, "WAVE_CHIP_SIZE", 16),
            patch.object(M, "WAVE_SIZE", 32),
            patch.object(M, "WAVE_CHIP_CRC32", (
                zlib.crc32(first) & 0xFFFFFFFF,
                zlib.crc32(second) & 0xFFFFFFFF,
            )),
            patch.object(M, "WAVE_CHIP_SHA1", (
                hashlib.sha1(first).hexdigest(),
                hashlib.sha1(second).hexdigest(),
            )),
            patch.object(M, "WAVE_CRC32", zlib.crc32(combined) & 0xFFFFFFFF),
            patch.object(M, "WAVE_SHA1", hashlib.sha1(combined).hexdigest()),
        )
        return first, second, combined, patches

    def test_all_mame_pair_variants_load_sequentially(self):
        for layout in M.MAME_PAIR_LAYOUTS:
            first, second, combined, patches = self._mame_fixture()
            with self.subTest(layout=layout["layout_id"]), tempfile.TemporaryDirectory() as temp:
                archive_path = pathlib.Path(temp) / "mame-romset.zip"
                with zipfile.ZipFile(archive_path, "w") as archive:
                    archive.writestr(layout["members"][0], first)
                    archive.writestr(layout["members"][1], second)
                with patches[0], patches[1], patches[2], patches[3], patches[4], patches[5]:
                    wave, metadata = M.load_wave_rom_pair(archive_path)
                self.assertEqual(wave, combined)
                self.assertEqual(metadata["layout_id"], layout["layout_id"])
                self.assertEqual(metadata["region_declaration"], layout["region_declaration"])
                self.assertEqual(metadata["assembly"],
                                 "two 2-MiB ROM_LOAD files, sequential; no byte interleave")

    def test_mu10_single_combined_rom_variant(self):
        _, _, combined, patches = self._mame_fixture()
        with tempfile.TemporaryDirectory() as temp:
            archive_path = pathlib.Path(temp) / "mu10.zip"
            with zipfile.ZipFile(archive_path, "w") as archive:
                archive.writestr("xr709a0.ic11", combined)
            with patches[0], patches[1], patches[2], patches[3], patches[4], patches[5]:
                wave, metadata = M.load_wave_rom_pair(archive_path)
            self.assertEqual(wave, combined)
            self.assertEqual(metadata["layout_id"], "mu10")
            self.assertEqual(metadata["assembly"], "single 4-MiB ROM_LOAD image")

    def test_raw_combined_mame_region_is_accepted(self):
        _, _, combined, patches = self._mame_fixture()
        with tempfile.TemporaryDirectory() as temp:
            image = pathlib.Path(temp) / "swp00.bin"
            image.write_bytes(combined)
            with patches[0], patches[1], patches[2], patches[3], patches[4], patches[5]:
                wave, metadata = M.load_wave_rom_pair(image)
            self.assertEqual(wave, combined)
            self.assertEqual(metadata["layout_id"], "raw_swp00_region")

    def test_partial_pair_and_wrong_fingerprint_are_rejected(self):
        first, second, combined, patches = self._mame_fixture()
        layout = M.MAME_PAIR_LAYOUTS[0]
        with tempfile.TemporaryDirectory() as temp:
            archive_path = pathlib.Path(temp) / "partial.zip"
            with zipfile.ZipFile(archive_path, "w") as archive:
                archive.writestr(layout["members"][0], first)
            with patches[0], patches[1], patches[2], patches[3], patches[4], patches[5]:
                with self.assertRaisesRegex(M.SampleBuildError, "complete MAME SWP00"):
                    M.load_wave_rom_pair(archive_path)

            first2, second2, _, patches2 = self._mame_fixture()
            wrong_path = pathlib.Path(temp) / "wrong.zip"
            with zipfile.ZipFile(wrong_path, "w") as archive:
                archive.writestr(layout["members"][0], first2)
                archive.writestr(layout["members"][1], b"C" * len(second2))
            with patches2[0], patches2[1], patches2[2], patches2[3], patches2[4], patches2[5]:
                with self.assertRaisesRegex(M.SampleBuildError, "fingerprint mismatch"):
                    M.load_wave_rom_pair(wrong_path)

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
