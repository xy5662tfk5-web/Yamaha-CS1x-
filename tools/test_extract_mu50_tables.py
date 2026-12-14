import pathlib
import tempfile
import unittest

from extract_mu50_tables import (
    ROM_SIZE, O, N, ExtractionError, audit_wave1, parse_decoded,
    parse_sample_descriptor, parse_sample_sets, read_rom, swap_words,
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

    def test_mu50_sample_format_codes_and_encoded_spans(self):
        # These are MU50 firmware descriptor codes, not S-YXG50 TBL or SWP00
        # format flags. The sample body includes SWP00-style interpolation
        # guard bytes as documented by the MU50 table reverse-engineering.
        common = bytearray(16)
        common[1] = 60
        common[2] = 0xFE
        common[9:12] = (0x200).to_bytes(3, "big")
        common[14:16] = bytes((0, 127))

        pcm12 = bytearray(common)
        pcm12[4:6] = (10).to_bytes(2, "big")
        pcm12[7:9] = (14).to_bytes(2, "big")
        pcm12[12] = 0x40 | 0x15
        r = parse_sample_descriptor(bytes(pcm12), 0, O["samples"])
        self.assertEqual(r["format"], "pcm12")
        self.assertEqual(r["loop_fraction_code"], 0x15)
        self.assertIsNone(r["dpcm_scale_exponent"])
        self.assertEqual(r["data_start"], 0x200 - 15)
        self.assertFalse(r["pcm12_nibble_phase_required"])
        self.assertEqual(r["encoded_bytes_with_guard"], 42)

        # Odd pre-loop counts need a nibble-phase check against an actual
        # descriptor/render; preserve that uncertainty explicitly.
        pcm12[4:6] = (9).to_bytes(2, "big")
        odd = parse_sample_descriptor(bytes(pcm12), 4, O["samples"] + 64)
        self.assertTrue(odd["pcm12_nibble_phase_required"])

        pcm8 = bytearray(common)
        pcm8[4:6] = (9).to_bytes(2, "big")
        pcm8[7:9] = (15).to_bytes(2, "big")
        pcm8[12] = 0x80 | 0x02
        r = parse_sample_descriptor(bytes(pcm8), 1, O["samples"] + 16)
        self.assertEqual(r["format"], "pcm8")
        self.assertEqual(r["loop_fraction_code"], 0x02)
        self.assertEqual(r["data_start"], 0x200 - 9)
        self.assertEqual(r["encoded_bytes_with_guard"], 27)

        dpcm = bytearray(common)
        dpcm[4:6] = (11).to_bytes(2, "big")
        dpcm[7:9] = (17).to_bytes(2, "big")
        dpcm[12] = 0xC0 | 0x1A
        r = parse_sample_descriptor(bytes(dpcm), 2, O["samples"] + 32)
        self.assertEqual(r["format"], "dpcm8")
        self.assertIsNone(r["loop_fraction_code"])
        self.assertEqual(r["dpcm_scale_exponent"], 6)
        self.assertEqual(r["dpcm_offset_code"], 2)
        self.assertEqual(r["dpcm_initial_offset"], -4)
        self.assertEqual(r["data_start"], 0x200 - 11)
        self.assertEqual(r["encoded_bytes_with_guard"], 31)

        reserved = bytearray(common)
        reserved[4:6] = (11).to_bytes(2, "big")
        reserved[7:9] = (17).to_bytes(2, "big")
        reserved[12] = 0x00
        r = parse_sample_descriptor(bytes(reserved), 3, O["samples"] + 48)
        self.assertEqual(r["format"], "reserved")
        self.assertIsNone(r["loop_fraction_code"])
        self.assertEqual(r["format_code"], 0)

    def test_sample_descriptor_rejects_wrong_record_size(self):
        with self.assertRaises(ExtractionError):
            parse_sample_descriptor(bytes(15), 0, O["samples"])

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

    def test_wave_rom_audit_reports_odd_pcm12_nibble_phase(self):
        b = bytearray(fixture())
        p = O["samples"]
        b[p + 4:p + 6] = (9).to_bytes(2, "big")
        b[p + 7:p + 9] = (20).to_bytes(2, "big")
        b[p + 12] = 0x40  # MU50 12-bit PCM with an odd pre-loop count.
        r = parse_decoded(bytes(b))
        with tempfile.TemporaryDirectory() as d:
            path = pathlib.Path(d) / "wave1.bin"
            path.write_bytes(bytes(0x400000))
            audit = audit_wave1(r, path)
            self.assertIn(0, audit["pcm12_odd_attack_nibble_review"])
            self.assertTrue(audit["all_ranges_in_bounds"])

    def test_unrecognised_rom_fingerprint_is_rejected(self):
        with tempfile.TemporaryDirectory() as d:
            path = pathlib.Path(d) / "wrong.bin"
            path.write_bytes(bytes(ROM_SIZE))
            with self.assertRaises(ExtractionError):
                read_rom(path)


if __name__ == "__main__":
    unittest.main()
