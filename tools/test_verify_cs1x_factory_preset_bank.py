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

    def test_layer_voice_selector_parser_reads_preset_bank_tuple(self):
        def packet(bank_msb, bank_lsb, program, enabled):
            data = bytearray(52)
            payload = bytearray(41)
            payload[0:3] = bytes((bank_msb, bank_lsb, program))
            payload[22] = 1 if enabled else 0
            data[9:-2] = payload
            return bytes(data)

        packets = [b""] * 3 + [
            packet(0x3F, 0, 1, True),
            packet(0x3F, 1, 1, True),
            packet(0x3F, 2, 1, False),
            packet(0x3F, 3, 1, False),
        ]
        selectors = verify.parse_layer_voice_selectors(packets)
        self.assertEqual(len(selectors), 4)
        self.assertEqual(selectors[0], {
            "layer_index":0,"enabled":True,"bank_msb":0x3F,
            "bank_lsb":0,"program_change":1,"program_number":2
        })
        self.assertEqual(selectors[1]["bank_lsb"], 1)
        self.assertFalse(selectors[2]["enabled"])

    def test_factory_preset_layer_map_shape_is_summarized(self):
        selectors = []
        for index in range(4):
            selectors.append({
                "layer_index":index,"enabled":index < 2,
                "bank_msb":0x3F,"bank_lsb":index,
                "program_change":1,"program_number":2
            })
        entries=[{
            "slot":2,"performance_name":"Sin*Arp","active_layers":2,
            "layer_voice_selectors":selectors
        }]
        summary=verify.layer_voice_map_summary(entries)
        self.assertEqual(summary["active_layer_references"],2)
        self.assertEqual(summary["active_preset_bank_lsb_counts"],{"0":1,"1":1})
        self.assertTrue(summary["all_active_layers_use_msb_0x3f"])
        self.assertTrue(summary["all_active_lsb_matches_layer_index"])
        self.assertTrue(summary["all_active_program_change_matches_zero_based_slot"])
        self.assertTrue(summary["active_layers_form_prefix_per_performance"])

if __name__ == "__main__":
    unittest.main()
