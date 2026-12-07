import unittest
import verify_cs1x_factory_preset_bank as verify

class FactoryPresetBankVerifierTests(unittest.TestCase):
    def test_size_is_128_records(self):
        self.assertEqual(verify.RECORD_SIZE * 128, verify.BANK_SIZE)

    def test_packet_sizes_cover_one_record(self):
        self.assertEqual(sum(verify.PACKET_LENGTHS), verify.RECORD_SIZE)

    def test_packet_count_layout_is_seven_packets(self):
        self.assertEqual(len(verify.PACKET_LENGTHS), 7)
        self.assertEqual(verify.PACKET_COUNTS, (0x2E,0x15,0x09,0x29,0x29,0x29,0x29))

    def test_bad_size_is_rejected(self):
        with self.assertRaises(verify.BankError):
            verify.parse_bank(b"bad")

if __name__ == "__main__":
    unittest.main()
