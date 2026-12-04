import csv
import pathlib
import tempfile
import unittest

from tools.build_cs1x_current_performance_catalog import (
    build_catalog,
    write_layers_csv,
    write_selectors_csv,
)


def make_packet(command, address, data):
    header = bytes([0xF0, 0x43, 0x00, 0x4B, 0x00,
                    len(data), address[0], address[1], address[2]])
    body = header + bytes(data)
    return body + bytes([(-sum(body[5:])) & 0x7F, 0xF7])


def make_current_dump(name=b"CATALOG", repeat_selector=False):
    common = bytearray([0x40] * 0x2E)
    common[:8] = name.ljust(8, b" ")[:8]
    effects = bytearray([0x00] * 0x17)
    controls = bytearray([0x40] * 9)
    messages = [
        make_packet(0x2E, (0x60, 0x00, 0x00), common),
        make_packet(0x17, (0x60, 0x00, 0x30), effects),
        make_packet(0x09, (0x60, 0x00, 0x50), controls),
    ]
    for layer in range(1, 5):
        data = bytearray([0x40] * 0x29)
        data[0] = 63
        data[1] = 1 if repeat_selector else layer
        data[2] = 11 if repeat_selector else 10 + layer
        data[11] = 12 * layer
        data[12] = min(127, 12 * layer + 20)
        data[22] = 1
        data[27] = 1
        data[28] = 127
        messages.append(make_packet(0x29, (0x60, layer, 0), data))
    return b"".join(messages)


def make_bad_checksum(raw):
    data = bytearray(raw)
    data[20] ^= 1
    return bytes(data)


def make_page70_user_dump():
    # A page-0x70 User Performance must not be mixed into Current snapshots.
    common = bytearray([0x40] * 0x2E)
    messages = [
        make_packet(0x2E, (0x70, 0x01, 0x00), common),
        make_packet(0x17, (0x70, 0x01, 0x30), bytes([0x00] * 0x17)),
        make_packet(0x09, (0x70, 0x01, 0x50), bytes([0x40] * 9)),
    ]
    for layer in range(4):
        messages.append(
            make_packet(0x29, (0x71 + layer, 0x01, 0), bytes([0x40] * 0x29))
        )
    return b"".join(messages)


class Cs1xCurrentPerformanceCatalogTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self.temp.name)
        self.inputs = self.root / "inputs"
        self.inputs.mkdir()

    def tearDown(self):
        self.temp.cleanup()

    def test_catalog_separates_valid_current_performances_and_skips_user_bank_page(self):
        raw = make_current_dump()
        (self.inputs / "one.syx").write_bytes(raw)
        (self.inputs / "duplicate.sx").write_bytes(raw)
        (self.inputs / "broken.syx").write_bytes(make_bad_checksum(raw))
        (self.inputs / "page70.syx").write_bytes(make_page70_user_dump())
        (self.inputs / "partial.syx").write_bytes(raw[:120])

        report = build_catalog(self.inputs)
        self.assertEqual(report["source"]["files_scanned"], 5)
        self.assertEqual(report["source"]["current_page_candidates"], 4)
        self.assertEqual(report["source"]["strict_valid_performances"], 2)
        self.assertEqual(report["source"]["rejected_candidates"], 2)
        self.assertEqual(report["source"]["rejection_counts"]["checksum_invalid"], 1)
        self.assertEqual(report["source"]["rejection_counts"]["structure_invalid"], 1)
        self.assertEqual(report["strict_valid_summary"]["layer_rows"], 8)
        self.assertEqual(report["strict_valid_summary"]["unique_layer_payloads_41_bytes"], 4)
        self.assertEqual(report["strict_valid_summary"]["unique_bank_program_selectors"], 4)
        self.assertEqual(report["source"]["duplicate_strict_dump_groups"], 1)
        self.assertEqual(len(report["duplicate_sources"][0]["files"]), 2)

    def test_invalid_checksum_capture_is_separate_when_explicitly_included(self):
        raw = make_current_dump()
        (self.inputs / "valid.syx").write_bytes(raw)
        (self.inputs / "bad.syx").write_bytes(make_bad_checksum(raw))
        report = build_catalog(self.inputs, include_invalid_checksums=True)
        self.assertEqual(report["source"]["strict_valid_performances"], 1)
        self.assertEqual(report["source"]["included_checksum_unverified_performances"], 1)
        self.assertEqual(len(report["strict_valid_performances"]), 1)
        self.assertEqual(len(report["unverified_performances"]), 1)
        self.assertFalse(
            report["unverified_performances"][0]["capture"]["all_checksums_valid"]
        )
        self.assertEqual(report["unverified_summary"]["layer_rows"], 4)

    def test_csv_contains_source_hash_selector_and_all_four_raw_layers(self):
        raw = make_current_dump()
        (self.inputs / "catalog.syx").write_bytes(raw)
        report = build_catalog(self.inputs)
        csv_path = self.root / "layers.csv"
        row_count = write_layers_csv(csv_path, report["strict_valid_performances"])
        with csv_path.open(newline="", encoding="utf-8") as source:
            rows = list(csv.DictReader(source))
        self.assertEqual(row_count, 4)
        self.assertEqual(len(rows), 4)
        self.assertEqual(rows[0]["performance_name"], "CATALOG")
        self.assertEqual(rows[0]["program_number_data_list_1_based"], "12")
        self.assertEqual(len(rows[0]["raw_payload_hex"]), 82)

    def test_selector_csv_aggregates_appearances_ranges_and_provenance(self):
        raw = make_current_dump(repeat_selector=True)
        first = self.inputs / "one.syx"
        duplicate = self.inputs / "duplicate.sx"
        first.write_bytes(raw)
        duplicate.write_bytes(raw)

        report = build_catalog(self.inputs)
        selector = report["strict_valid_summary"]["selectors"][0]
        self.assertEqual(report["strict_valid_summary"]["unique_bank_program_selectors"], 1)
        self.assertEqual(selector["appearances"], 8)
        self.assertEqual(selector["enabled_appearances"], 8)
        self.assertEqual(selector["disabled_appearances"], 0)
        self.assertEqual(selector["unique_source_file_count"], 2)
        self.assertEqual(selector["unique_source_sha256_count"], 1)
        self.assertEqual(selector["key_ranges"], ["12-32", "24-44", "36-56", "48-68"])
        self.assertEqual(selector["velocity_ranges"], ["1-127"])
        self.assertEqual(selector["note_shift_semitones"], [0])

        path = self.root / "selectors.csv"
        count = write_selectors_csv(path, report["strict_valid_performances"])
        with path.open(newline="", encoding="utf-8") as source:
            rows = list(csv.DictReader(source))
        self.assertEqual(count, 1)
        self.assertEqual(len(rows), 1)
        self.assertEqual(rows[0]["bank_msb"], "63")
        self.assertEqual(rows[0]["bank_lsb"], "1")
        self.assertEqual(rows[0]["program_number_data_list_1_based"], "12")
        self.assertEqual(rows[0]["layer_occurrences"], "8")
        self.assertEqual(rows[0]["unique_source_file_count"], "2")
        self.assertEqual(rows[0]["unique_source_sha256_count"], "1")
        self.assertEqual(len(rows[0]["source_sha256"]), 64)

    def test_input_files_are_not_modified(self):
        raw = make_current_dump()
        path = self.inputs / "untouched.syx"
        path.write_bytes(raw)
        before = path.read_bytes()
        build_catalog(self.inputs)
        self.assertEqual(path.read_bytes(), before)


if __name__ == "__main__":
    unittest.main()
