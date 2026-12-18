import unittest

try:
    from tools.audit_cs1x_pre_layer_parameter_variation import (
        VariationAuditError, analyze_parameter_variation,
    )
except ModuleNotFoundError:
    from audit_cs1x_pre_layer_parameter_variation import (
        VariationAuditError, analyze_parameter_variation,
    )


def payload(bank_lsb=0, program=1, *, volume=0x7F, reverb=0x20, receive=1):
    raw = bytearray(41)
    raw[0:3] = bytes((0x3F, bank_lsb, program - 1))
    raw[7] = volume
    raw[14] = reverb
    raw[22] = receive
    return bytes(raw)


def factory_entry(raw):
    return {
        "payload":raw,
        "slot":1,
        "performance_name":"Factory",
        "layer":1,
    }


class PreLayerParameterVariationTests(unittest.TestCase):
    def test_detects_parameter_variation_for_same_selector(self):
        key=(0x3F,0,1)
        base=payload(volume=0x7F,reverb=0x20)
        louder=payload(volume=0x60,reverb=0x20)
        wetter=payload(volume=0x7F,reverb=0x40)
        rows={key:[
            {"payload":base,"source_kind":"performance_bank","bank_file":"A.bank"},
            {"payload":louder,"source_kind":"performance_bank","bank_file":"B.bank"},
            {"payload":wetter,"source_kind":"current_capture","source_file":"C.syx"},
        ]}
        report=analyze_parameter_variation({key:factory_entry(base)},rows)
        summary=report["summary"]
        self.assertEqual(summary["factory_selectors_with_archive_examples"],1)
        self.assertEqual(summary["archive_active_layer_rows_for_factory_selectors"],3)
        self.assertEqual(summary["unique_41_byte_payloads_for_factory_selectors"],3)
        self.assertEqual(summary["selectors_with_multiple_payload_variants"],1)
        self.assertEqual(summary["exact_factory_payload_match_rows"],1)
        varying={x["parameter"]:x["factory_selector_groups_where_varied"]
                 for x in summary["parameter_offsets_varying_within_same_selector"]}
        self.assertEqual(varying["volume"],1)
        self.assertEqual(varying["reverbSend"],1)
        self.assertNotIn("receiveNoteMuteRaw",varying)

    def test_unobserved_factory_selector_is_kept_in_report(self):
        key=(0x3F,2,9)
        raw=payload(2,9)
        report=analyze_parameter_variation({key:factory_entry(raw)}, {})
        self.assertEqual(report["summary"]["factory_pre_selectors"],1)
        self.assertEqual(report["summary"]["factory_selectors_with_archive_examples"],0)
        self.assertEqual(report["factory_selectors"][0]["archive_layer_rows"],0)

    def test_rejects_payload_whose_selector_does_not_match_group(self):
        key=(0x3F,0,1)
        raw=payload(0,2)
        with self.assertRaises(VariationAuditError):
            analyze_parameter_variation(
                {key:factory_entry(payload())},
                {key:[{"payload":raw,"source_kind":"current_capture"}]},
            )

    def test_rejects_inactive_layer_payload(self):
        key=(0x3F,0,1)
        raw=payload(receive=0)
        with self.assertRaises(VariationAuditError):
            analyze_parameter_variation(
                {key:factory_entry(payload())},
                {key:[{"payload":raw,"source_kind":"current_capture"}]},
            )


if __name__ == "__main__":
    unittest.main()
