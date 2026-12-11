import unittest

try:
    from tools.audit_cs1x_pre_layer_payloads import AuditError, analyze, selector
except ModuleNotFoundError:
    from audit_cs1x_pre_layer_payloads import AuditError, analyze, selector


def payload(msb, lsb, program, marker=0, enabled=True):
    raw = bytearray([0x40] * 41)
    raw[:3] = bytes((msb, lsb, program))
    raw[22] = int(enabled)
    raw[31] = marker
    return bytes(raw)


def catalog_for(rows):
    snapshots = []
    for i, (digest, name, layer_rows) in enumerate(rows):
        layers = []
        for layer_no, (raw, enabled) in enumerate(layer_rows):
            if len(raw) != 41:
                raise ValueError("bad test fixture")
            layers.append({
                "layer": layer_no + 1,
                "raw_payload_hex": raw.hex(),
                "voice_bank_msb": raw[0],
                "voice_bank_lsb": raw[1],
                "program_number_data_list_1_based": raw[2] + 1,
                "enabled": enabled,
            })
        while len(layers) < 4:
            raw = bytes(41)
            layers.append({
                "layer": len(layers) + 1,
                "raw_payload_hex": raw.hex(),
                "voice_bank_msb": 0,
                "voice_bank_lsb": 0,
                "program_number_data_list_1_based": 1,
                "enabled": False,
            })
        snapshots.append({
            "source": {"sha256": digest, "file": f"capture-{i}.syx"},
            "capture": {"decoded_name": name},
            "layers": layers,
        })
    return {"format": "CS1X_CURRENT_PERFORMANCE_COLLECTION_V1",
            "strict_valid_performances": snapshots}


def factory_row(raw, slot=8, layer=1):
    return {
        "slot": slot, "name": "Factory",
        "layer": layer, "payload": raw,
        "sha256": "test-factory-hash",
    }


class PreLayerPayloadAuditTests(unittest.TestCase):
    def test_exact_match_and_offset_variation(self):
        base = payload(0x3F, 0, 7, 0x22)
        edited = bytearray(base)
        edited[31] = 0x33
        catalog = catalog_for([
            ("a" * 64, "One", [(base, True)]),
            ("b" * 64, "Two", [(bytes(edited), True)]),
        ])
        report = analyze(catalog, {(0x3F, 0, 8): factory_row(base)})
        summary = report["comparison_summary"]
        self.assertEqual(summary["factory_selectors_with_archive_examples"], 1)
        self.assertEqual(summary["exact_factory_payload_match_rows"], 1)
        offset = next(x for x in report["selectors"][0]["byte_offset_evidence"]
                      if x["offset"] == "0x1F")
        self.assertEqual(offset["unique_values"], 2)
        self.assertEqual(offset["matching_rows"], 1)

    def test_duplicate_sha256_snapshots_are_counted_once(self):
        raw = payload(0x3F, 1, 9)
        catalog = catalog_for([
            ("c" * 64, "One", [(raw, True)]),
            ("c" * 64, "Duplicate", [(raw, True)]),
        ])
        report = analyze(catalog, {(0x3F, 1, 10): factory_row(raw)})
        self.assertEqual(report["archive_summary"]["unique_source_hashes"], 1)
        self.assertEqual(report["archive_summary"]["duplicate_snapshot_occurrences_removed"], 1)
        self.assertEqual(report["comparison_summary"]["archive_rows_for_overlapping_factory_selectors"], 1)

    def test_raw_selector_must_match_parsed_metadata(self):
        catalog = catalog_for([("d" * 64, "Bad", [(payload(0x3F, 0, 3), True)])])
        catalog["strict_valid_performances"][0]["layers"][0]["voice_bank_msb"] = 0
        with self.assertRaises(AuditError):
            analyze(catalog, {})

    def test_unobserved_selector_is_reported_as_coverage_gap(self):
        catalog = catalog_for([("e" * 64, "One", [(payload(0x3F, 2, 8), True)])])
        report = analyze(catalog, {(0x3F, 2, 13): factory_row(payload(0x3F, 2, 12), slot=13)})
        self.assertEqual(report["comparison_summary"]["factory_selectors_with_archive_examples"], 0)
        self.assertEqual(report["comparison_summary"]["factory_selectors_without_archive_examples"], 1)
        self.assertFalse(report["selectors"][0]["observed"])

    def test_disabled_performance_layers_are_not_archive_voice_evidence(self):
        active=payload(0x3F,0,1,enabled=True)
        disabled=payload(0x3F,1,2,enabled=False)
        catalog=catalog_for([("f"*64,"Mixed",[(active,True),(disabled,False)])])
        factory={
            (0x3F,0,1):factory_row(active,slot=1),
            (0x3F,1,2):factory_row(payload(0x3F,1,2,enabled=True),slot=2),
        }
        report=analyze(catalog,factory)
        self.assertEqual(report["archive_summary"]["unique_snapshot_pre_layer_rows"],1)
        self.assertEqual(report["archive_summary"]["unique_snapshot_enabled_pre_layer_rows"],1)
        self.assertEqual(report["comparison_summary"]["factory_selectors_with_archive_examples"],1)

    def test_selector_rejects_wrong_payload_length(self):
        with self.assertRaises(AuditError):
            selector(b"\x00\x01")


if __name__ == "__main__":
    unittest.main()
