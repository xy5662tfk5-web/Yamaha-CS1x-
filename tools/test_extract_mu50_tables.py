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


def descriptor_for_test(attack, loop, anchor, format_byte):
    d = bytearray(16)
    d[1] = 60
    d[2] = 0xFE
    d[4:6] = attack.to_bytes(2, "big")
    d[7:9] = loop.to_bytes(2, "big")
    d[9:12] = anchor.to_bytes(3, "big")
    d[12] = format_byte
    d[14:16] = bytes((0, 127))
    return bytes(d)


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

    def test_mu50_sample_format_codes_and_exact_swp00_spans(self):
        # These are MU50 firmware descriptor codes, not S-YXG50 TBL or
        # SWP00 register values. Byte spans mirror the actual SWP00 reader:
        # PCM8 reads m_pos and m_pos+1; DPCM consumes m_pos+1; PCM12 selects
        # packed word accesses by m_pos&3.
        def descriptor(attack, loop, anchor, format_byte):
            d = bytearray(16)
            d[1] = 60
            d[2] = 0xFE
            d[4:6] = attack.to_bytes(2, "big")
            d[7:9] = loop.to_bytes(2, "big")
            d[9:12] = anchor.to_bytes(3, "big")
            d[12] = format_byte
            d[14:16] = bytes((0, 127))
            return bytes(d)

        pcm12 = parse_sample_descriptor(
            descriptor(10, 14, 0x200, 0x40 | 0x15), 0, O["samples"])
        self.assertEqual(pcm12["format"], "pcm12")
        self.assertEqual(pcm12["loop_phase_adjust_code"], 0x15)
        self.assertIsNone(pcm12["dpcm_scale_exponent"])
        self.assertEqual(pcm12["data_start"], 0x200 - 16)
        self.assertEqual(pcm12["data_end_exclusive"], 0x200 + 24)
        self.assertEqual(pcm12["nominal_read_span_bytes"], 40)
        self.assertEqual(pcm12["loop_wrap_guard_samples"], 1)

        pcm8 = parse_sample_descriptor(
            descriptor(9, 15, 0x200, 0x80 | 0x02), 1, O["samples"] + 16)
        self.assertEqual(pcm8["format"], "pcm8")
        self.assertEqual(pcm8["loop_phase_adjust_code"], 0x02)
        self.assertEqual(pcm8["data_start"], 0x200 - 9)
        self.assertEqual(pcm8["data_end_exclusive"], 0x200 + 17)
        self.assertEqual(pcm8["nominal_read_span_bytes"], 26)
        self.assertEqual(pcm8["loop_wrap_guard_samples"], 1)

        dpcm = parse_sample_descriptor(
            descriptor(11, 17, 0x200, 0xC0 | 0x1A), 2, O["samples"] + 32)
        self.assertEqual(dpcm["format"], "dpcm8")
        self.assertIsNone(dpcm["loop_phase_adjust_code"])
        self.assertEqual(dpcm["dpcm_scale_exponent"], 6)
        self.assertEqual(dpcm["dpcm_offset_code"], 2)
        self.assertEqual(dpcm["dpcm_initial_offset"], -4)
        self.assertEqual(dpcm["data_start"], 0x200 - 10)
        self.assertEqual(dpcm["data_end_exclusive"], 0x200 + 18)
        self.assertEqual(dpcm["nominal_read_span_bytes"], 28)
        self.assertEqual(dpcm["loop_wrap_guard_samples"], 0)

    def test_pcm_loop_phase_adjust_adds_one_wrap_guard_sample(self):
        # Saved exact audit vector: descriptor 39, PCM12, loop-adjust=2.
        # The MAME PCM reader applies the fractional loop adjustment at wrap;
        # the source window needs one additional loop sample for this record.
        row = parse_sample_descriptor(
            descriptor_for_test(18781, 11076, 188658, 0x42),
            39, O["samples"] + 39 * 16)
        self.assertEqual(row["format"], "pcm12")
        self.assertEqual(row["loop_phase_adjust_code"], 2)
        self.assertEqual(row["loop_wrap_guard_samples"], 1)
        self.assertEqual(row["data_start"], 160486)
        self.assertEqual(row["data_end_exclusive"], 205276)
        self.assertEqual(row["nominal_read_span_bytes"], 44790)

    def test_swp00_read_footprints_match_saved_mu50_audit_vectors(self):
        # Reference vectors read from the saved MU50 v1.05 exact SWP00
        # source-position audit. No proprietary ROM bytes are embedded.
        cases = [
            # index, attack, loop, anchor, format byte, read start, read end
            (179, 16328, 16182, 0x242786, 0xCE, 0x23E7BF, 0x2466BD),
            (180, 32808, 21038, 0x086FCC, 0xD2, 0x07EFA5, 0x08C1FB),
            (191, 11023, 1805, 0x28ACEC, 0x40, 0x286C54, 0x28B782),
            (192, 0, 441, 0x07ED0A, 0x40, 0x07ED0A, 0x07EFA2),
        ]
        for index, attack, loop, anchor, fmt, start, end in cases:
            row = parse_sample_descriptor(
                descriptor_for_test(attack, loop, anchor, fmt),
                index, O["samples"] + index * 16)
            self.assertEqual(row["data_start"], start)
            self.assertEqual(row["data_end_exclusive"], end)
            self.assertEqual(row["nominal_read_span_bytes"], end - start)

    def test_reserved_mu50_sample_format_has_no_invented_read_span(self):
        d = bytearray(16)
        d[4:6] = (11).to_bytes(2, "big")
        d[7:9] = (17).to_bytes(2, "big")
        d[9:12] = (0x200).to_bytes(3, "big")
        d[12] = 0x00
        r = parse_sample_descriptor(bytes(d), 3, O["samples"] + 48)
        self.assertEqual(r["format"], "reserved")
        self.assertIsNone(r["loop_phase_adjust_code"])
        self.assertEqual(r["format_code"], 0)
        self.assertIsNone(r["data_start"])
        self.assertIsNone(r["nominal_read_span_bytes"])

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

    def test_wave_rom_audit_marks_reserved_formats_unsupported(self):
        b = bytearray(fixture())
        b[O["samples"] + 12] = 0x00
        r = parse_decoded(bytes(b))
        with tempfile.TemporaryDirectory() as d:
            path = pathlib.Path(d) / "wave1.bin"
            path.write_bytes(bytes(0x400000))
            audit = audit_wave1(r, path)
            self.assertIn(0, audit["unsupported_format_descriptors"])
            self.assertFalse(audit["all_ranges_in_bounds"])

    def test_unrecognised_rom_fingerprint_is_rejected(self):
        with tempfile.TemporaryDirectory() as d:
            path = pathlib.Path(d) / "wrong.bin"
            path.write_bytes(bytes(ROM_SIZE))
            with self.assertRaises(ExtractionError):
                read_rom(path)


if __name__ == "__main__":
    unittest.main()
