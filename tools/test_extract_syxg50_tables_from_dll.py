#!/usr/bin/env python3
import struct
import unittest

from extract_syxg50_tables_from_dll import (
    PeResource,
    find_resource_pair,
    parse_table_header,
)


def make_table(wave_name="SXGWAVE4.TBL", lengths=None, decoded=1):
    lengths = [1] * 17 if lengths is None else lengths
    data = bytearray(0x64 + sum(lengths))
    data[:16] = b"MU50 4MB V2.0\0\0\0"
    encoded_name = wave_name.encode("ascii")
    data[0x10:0x20] = encoded_name[:16].ljust(16, b"\0")
    data[0x1F] = decoded
    struct.pack_into("<17I", data, 0x20, *lengths)
    return bytes(data)


class Sxg50ResourceExtractorTests(unittest.TestCase):
    def test_parse_valid_17_segment_header(self):
        raw = make_table(decoded=1)
        header = parse_table_header(raw)
        self.assertEqual(header.header_text, "MU50 4MB V2.0")
        self.assertEqual(header.wave_filename, "SXGWAVE4.TBL")
        self.assertEqual(header.decoded_flag, 1)
        self.assertEqual(header.segment_lengths, (1,) * 17)

    def test_reject_inconsistent_segment_lengths(self):
        raw = bytearray(make_table())
        raw.extend(b"extra")
        with self.assertRaisesRegex(ValueError, "imply"):
            parse_table_header(bytes(raw))

    def test_find_matching_wave_resource_by_header_name(self):
        table = PeResource("SXGBIN41.TBL", make_table())
        wave = PeResource("SXGWAVE4.TBL", b"test-wave-payload")
        result_table, result_wave, header = find_resource_pair([table, wave])
        self.assertIs(result_table, table)
        self.assertIs(result_wave, wave)
        self.assertEqual(header.wave_filename, wave.name)

    def test_refuse_to_guess_between_two_distinct_pairs(self):
        table_a = PeResource("SXGBIN41-A.TBL", make_table())
        wave_a = PeResource("SXGWAVE4.TBL", b"wave-a")
        table_b = PeResource("SXGBIN41-B.TBL", make_table(decoded=0))
        wave_b = PeResource("SXGWAVE4.TBL", b"wave-b")
        with self.assertRaisesRegex(ValueError, "multiple"):
            find_resource_pair([table_a, table_b, wave_a, wave_b])

    def test_unpaired_table_is_not_accepted(self):
        table = PeResource("SXGBIN41.TBL", make_table())
        with self.assertRaisesRegex(ValueError, "no TBL"):
            find_resource_pair([table])


if __name__ == "__main__":
    unittest.main()
