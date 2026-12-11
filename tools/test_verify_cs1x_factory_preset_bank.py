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

    def test_pre_voice_catalog_resolves_every_active_factory_selector(self):
        source = '''
constexpr std::array<VoiceName, 2> kPre00Names{{
    {"First A", "Dr"},
    {"Second A", "Sc"},
}};
constexpr std::string_view kPreBankVoiceRows = R"PREBANK(
1|2|Sc|Second B
2|2|Sc|Second C
)PREBANK";
constexpr std::array<VoiceName, 6> kPre12DrumNames{{
    {"Dr", "TechKt A"}, {"Dr", "ElctrKtA"}, {"Dr", "JnglKt A"},
    {"Dr", "HpHpKt A"}, {"Dr", "8o8Kit A"}, {"Dr", "9o9Kit A"},
}};
constexpr std::string_view kPreBankNoSoundRows = R"PRENOSOUND(
1|1
)PRENOSOUND";
'''
        selectors = [
            {"layer_index":0,"enabled":True,"bank_msb":0x3F,
             "bank_lsb":0,"program_change":1,"program_number":2},
            {"layer_index":1,"enabled":True,"bank_msb":0x3F,
             "bank_lsb":1,"program_change":1,"program_number":2},
            {"layer_index":2,"enabled":False,"bank_msb":0x3F,
             "bank_lsb":2,"program_change":1,"program_number":2},
            {"layer_index":3,"enabled":False,"bank_msb":0x3F,
             "bank_lsb":3,"program_change":1,"program_number":2},
        ]
        entries = [{
            "slot":2,"performance_name":"Sin*Arp","active_layers":2,
            "layer_voice_selectors":selectors
        }]
        coverage=verify.validate_active_voice_catalog(entries,source)
        self.assertEqual(coverage["pre00_name_count"],2)
        self.assertEqual(coverage["pre01_to_pre11_catalog_entries"],2)
        self.assertEqual(coverage["active_layer_references"],2)
        self.assertEqual(coverage["resolved_active_layer_references"],2)

    def test_pre_voice_catalog_rejects_missing_active_selector(self):
        source = '''
constexpr std::array<VoiceName, 1> kPre00Names{{
    {"First A", "Dr"},
}};
constexpr std::string_view kPreBankVoiceRows = R"PREBANK(
1|2|Sc|Second B
)PREBANK";
'''
        entry = {
            "slot":2,"performance_name":"Test","active_layers":2,
            "layer_voice_selectors":[
                {"layer_index":0,"enabled":True,"bank_msb":0x3F,
                 "bank_lsb":0,"program_change":1,"program_number":2},
                {"layer_index":1,"enabled":True,"bank_msb":0x3F,
                 "bank_lsb":2,"program_change":1,"program_number":2},
            ]
        }
        with self.assertRaises(verify.BankError):
            verify.validate_active_voice_catalog([entry],source)

    def test_voice_catalog_parser_reads_pre12_and_no_sound_rows(self):
        source = r'''
constexpr std::array<VoiceName, 2> kPre00Names{{
    {"First A", "Dr"},
    {"Second A", "Sc"},
}};
constexpr std::array<VoiceName, 6> kPre12DrumNames{{
    {"Dr", "TechKt A"}, {"Dr", "ElctrKtA"}, {"Dr", "JnglKt A"},
    {"Dr", "HpHpKt A"}, {"Dr", "8o8Kit A"}, {"Dr", "9o9Kit A"},
}};
constexpr std::string_view kPreBankVoiceRows = R"PREBANK(
1|3|Sq|Kirmes B
4|21|Fx|SwepnRn A
5|21|Fx|SwepnRn B
)PREBANK";
constexpr std::string_view kPreBankNoSoundRows = R"PRENOSOUND(
1|1
2|65
)PRENOSOUND";
'''
        pre00, named, pre12, silent = verify.parse_pre_voice_catalog(source)
        self.assertEqual(pre00, 2)
        self.assertEqual(named, {(1,3),(4,21),(5,21)})
        self.assertEqual(pre12, 6)
        self.assertEqual(silent, {(1,1),(2,65)})

    def test_factory_validator_accepts_documented_no_sound_selector(self):
        source = r'''
constexpr std::array<VoiceName, 1> kPre00Names{{ {"First A", "Dr"} }};
constexpr std::array<VoiceName, 6> kPre12DrumNames{{
    {"Dr", "TechKt A"}, {"Dr", "ElctrKtA"}, {"Dr", "JnglKt A"},
    {"Dr", "HpHpKt A"}, {"Dr", "8o8Kit A"}, {"Dr", "9o9Kit A"},
}};
constexpr std::string_view kPreBankVoiceRows = R"PREBANK(
1|3|Sq|Kirmes B
)PREBANK";
constexpr std::string_view kPreBankNoSoundRows = R"PRENOSOUND(
1|1
)PRENOSOUND";
'''
        entry = {
            "slot":1,"performance_name":"Test","active_layers":1,
            "layer_voice_selectors":[
                {"layer_index":0,"enabled":True,"bank_msb":0x3F,
                 "bank_lsb":1,"program_change":0,"program_number":1},
                {"layer_index":1,"enabled":False,"bank_msb":0x3F,
                 "bank_lsb":1,"program_change":0,"program_number":1},
                {"layer_index":2,"enabled":False,"bank_msb":0x3F,
                 "bank_lsb":2,"program_change":0,"program_number":1},
                {"layer_index":3,"enabled":False,"bank_msb":0x3F,
                 "bank_lsb":3,"program_change":0,"program_number":1},
            ]
        }
        result = verify.validate_active_voice_catalog([entry], source)
        self.assertEqual(result["resolved_active_layer_references"], 0)
        self.assertEqual(result["known_no_sound_active_layer_references"], 1)
        self.assertEqual(result["unresolved_active_layer_references"], [])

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
