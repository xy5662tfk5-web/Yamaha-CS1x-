import unittest

from decode_syxg50_wave import decode_sxgwave4


class SxgWaveDecoderTests(unittest.TestCase):
    def test_published_transform_zero_bytes_vector(self):
        expected = "8966a946c926e906"
        self.assertEqual(decode_sxgwave4(bytes(8), 8).hex(), expected)
        self.assertEqual(decode_sxgwave4(bytes(8), 16).hex(), expected)

    def test_published_transform_incrementing_vector(self):
        expected = "89768976897689768976897689768976"
        self.assertEqual(decode_sxgwave4(bytes(range(16)), 8).hex(), expected)
        self.assertEqual(decode_sxgwave4(bytes(range(16)), 16).hex(), expected)

    def test_unsigned_key_alternates_5d_a2(self):
        expected = "769956b936d916f9"
        self.assertEqual(decode_sxgwave4(bytes([0xFF] * 8), 8).hex(), expected)
        self.assertEqual(decode_sxgwave4(bytes([0xFF] * 8), 16).hex(), expected)

    def test_8_bit_index_wraps_at_256(self):
        source = bytearray(0x102)
        source[0] = source[0x100] = 0x5D
        source[1] = source[0x101] = 0xA2
        decoded = decode_sxgwave4(bytes(source), 8)
        self.assertEqual(decoded[0], decoded[0x100])
        self.assertEqual(decoded[1], decoded[0x101])

    def test_16_bit_index_does_not_wrap_at_256(self):
        source = bytearray(0x102)
        source[0] = source[0x100] = 0x5D
        source[1] = source[0x101] = 0xA2
        decoded = decode_sxgwave4(bytes(source), 16)
        self.assertNotEqual(decoded[0], decoded[0x100])

    def test_16_bit_index_wraps_at_65536(self):
        decoded = decode_sxgwave4(bytes(0x10002), 16)
        self.assertEqual(decoded[0], decoded[0x10000])
        self.assertEqual(decoded[1], decoded[0x10001])

    def test_rejects_implicit_or_invalid_index_width(self):
        for bits in (None, 7, 32):
            with self.assertRaises(ValueError):
                decode_sxgwave4(bytes(4), bits)

    def test_input_is_immutable(self):
        source = bytes(range(64))
        before = source
        decode_sxgwave4(source, 16)
        self.assertEqual(source, before)


if __name__ == "__main__":
    unittest.main()
