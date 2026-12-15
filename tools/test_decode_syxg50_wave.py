import unittest

from decode_syxg50_wave import decode_sxgwave4


class SxgWaveDecoderTests(unittest.TestCase):
    def test_published_transform_zero_bytes_vector(self):
        self.assertEqual(
            decode_sxgwave4(bytes(8)).hex(),
            "8966a946c926e906",
        )

    def test_published_transform_incrementing_vector(self):
        self.assertEqual(
            decode_sxgwave4(bytes(range(16))).hex(),
            "89768976897689768976897689768976",
        )

    def test_unsigned_key_alternates_5d_a2(self):
        self.assertEqual(
            decode_sxgwave4(bytes([0xFF] * 8)).hex(),
            "769956b936d916f9",
        )

    def test_index_wraps_at_16_bits_but_key_does_not_reset(self):
        source = bytes(0x10002)
        decoded = decode_sxgwave4(source)
        self.assertEqual(decoded[0], decoded[0x10000])
        self.assertEqual(decoded[1], decoded[0x10001])

    def test_input_is_immutable(self):
        source = bytes(range(64))
        before = source
        decode_sxgwave4(source)
        self.assertEqual(source, before)


if __name__ == "__main__":
    unittest.main()
