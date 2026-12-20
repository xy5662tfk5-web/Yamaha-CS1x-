import pathlib
import tempfile
import unittest

from extract_mu50_tables import (
    ROM_SIZE, O, N, ExtractionError, audit_wave1, parse_decoded,
    parse_sample_sets, parse_samples, read_rom, swap_words,
)


def fixture():
    b = bytearray(ROM_SIZE)
    voice_offsets = []
    p = O["voices"]
    for i in range(N["voices"]):
        voice_offsets.append(p - O["voices"])
        b[p] = 70
        b[p + 1] = 1
        b[p + 2:p + 10] = ("V%07d" % i).encode("ascii")
        e = p + 10
        b[e + 1] = 37
        b[e + 2:e + 6] = bytes((0, 127, 1, 127))
        p += 90
    for bank in range(N["program_banks"]):
        base = O["program_banks"] + bank * 256
        for pc in range(128):
            rel = voice_offsets[(bank + pc) % len(voice_offsets)]
            b[base + pc * 2:base + pc * 2 + 2] = (rel // 2).to_bytes(2, "big")
    xg = O["bank_lists"] + 128
    b[xg:xg + 128] = bytes([255] * 128)
    b[xg] = 0
    b[xg + 1] = 1
    for wave in range(N["sample_sets"]):
        p = O["sample_sets"] + wave * 2
        b[p:p + 2] = (32).to_bytes(2, "big")
    b[O["sample_sets"]:O["sample_sets"] + 2] = (0).to_bytes(2, "big")
    p = O["sample_sets"] + 37 * 2
    b[p:p + 2] = (16).to_bytes(2, "big")
    for i in range(N["samples"]):
        p = O["samples"] + i * 16
        b[p + 1] = 60
        b[p + 4:p + 6] = (10).to_bytes(2, "big")
        b[p + 7:p + 9] = (20).to_bytes(2, "big")
        b[p + 9:p + 12] = (1000 + i * 100).to_bytes(3, "big")
        b[p + 12] = 0xC0
        b[p + 14:p + 16] = bytes((0, 127))
    return bytes(b)


class Mu50TableExtractorTests(unittest.TestCase):
    def test_word_order_pair_swap(self):
        self.assertEqual(swap_words(bytes.fromhex("12345678")), bytes.fromhex("34127856"))

    def test_full_table_counts_and_cross_references(self):
        r = parse_decoded(fixture())
        s = r["summary"]
        self.assertEqual(s["normal_voice_records"], 743)
        self.assertEqual(s["normal_voice_elements"], 743)
        self.assertEqual(s["program_banks"], 71)
        self.assertEqual(s["sample_descriptors"], 1141)
        self.assertEqual(r["normal_voices"][0]["name"], "V0000000")
        self.assertEqual(r["normal_voices"][0]["elements"][0]["wave_id"], 37)
        self.assertEqual(r["sample_sets"][37]["descriptor_indices"], [1])
        self.assertEqual(r["program_maps"]["xg_bank_selectors"][1]["program_bank_index"], 1)
        self.assertIsNone(r["program_maps"]["xg_bank_selectors"][2]["program_bank_index"])
        self.assertEqual(r["program_maps"]["program_banks"][0]["programs"][0]["voice_index"], 0)
        self.assertEqual(r["program_maps"]["program_banks"][1]["programs"][0]["voice_index"], 1)

    def test_preserves_source_u24_fields_and_native_swp00_u16_counters(self):
        b = bytearray(fixture())
        p = O["samples"]
        b[p + 3:p + 6] = bytes((0x01, 0x02, 0x03))
        b[p + 6:p + 9] = bytes((0x04, 0x05, 0x06))
        sample = parse_samples(bytes(b))[0]
        self.assertEqual(sample["source_field_3_5_u24"], 0x010203)
        self.assertEqual(sample["source_field_6_8_u24"], 0x040506)
        self.assertEqual(sample["swp00_start_register_samples"], 0x0203)
        self.assertEqual(sample["swp00_loop_register_samples"], 0x0506)
        # Legacy names remain aliases for the native 16-bit register counts.
        self.assertEqual(sample["attack_samples"], 0x0203)
        self.assertEqual(sample["loop_samples"], 0x0506)

    def test_referenced_sample_format_counts_follow_voice_wave_ids(self):
        b = bytearray(fixture())
        # Wave ID 37 is the only sample set referenced by the voice fixture;
        # it resolves to descriptor index 1. Mark that descriptor as PCM8.
        p = O["samples"] + 16
        b[p + 12] = 0x80
        report = parse_decoded(bytes(b))
        summary = report["summary"]
        self.assertEqual(summary["sample_descriptors_referenced_by_voices"], 1)
        self.assertEqual(summary["referenced_sample_format_counts"], {
            "pcm12": 0, "pcm8": 1, "dpcm8": 0, "reserved": 0
        })
        self.assertEqual(summary["sample_format_counts"]["pcm8"], 1)
        self.assertEqual(summary["sample_format_counts"]["dpcm8"], 1140)

    def test_unaligned_sample_pointer_is_rejected(self):
        b = bytearray(fixture())
        p = O["sample_sets"] + 37 * 2
        b[p:p + 2] = (17).to_bytes(2, "big")
        with self.assertRaises(ExtractionError):
            parse_sample_sets(bytes(b))

    def test_unsupported_voice_element_flag_is_rejected(self):
        b = bytearray(fixture())
        b[O["voices"] + 1] = 2
        with self.assertRaises(ExtractionError):
            parse_decoded(bytes(b))

    def test_wave_rom_range_audit(self):
        r = parse_decoded(fixture())
        with tempfile.TemporaryDirectory() as d:
            path = pathlib.Path(d) / "wave1.bin"
            path.write_bytes(bytes(0x400000))
            self.assertTrue(audit_wave1(r, path)["all_ranges_in_bounds"])
            path.write_bytes(bytes(32))
            with self.assertRaises(ExtractionError):
                audit_wave1(r, path)

    def test_unrecognised_rom_fingerprint_is_rejected(self):
        with tempfile.TemporaryDirectory() as d:
            path = pathlib.Path(d) / "wrong.bin"
            path.write_bytes(bytes(ROM_SIZE))
            with self.assertRaises(ExtractionError):
                read_rom(path)


if __name__ == "__main__":
    unittest.main()
