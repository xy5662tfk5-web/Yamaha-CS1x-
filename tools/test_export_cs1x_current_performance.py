import csv
import hashlib
import pathlib
import tempfile
import unittest
import zlib

from tools.export_cs1x_current_performance import (
    CurrentPerformanceError,
    parse_current_performance,
    write_layers_csv,
)


def make_packet(command, address, data, device_byte=0):
    header = bytes([0xF0, 0x43, device_byte, 0x4B, 0x00,
                    len(data), address[0], address[1], address[2]])
    body = header + bytes(data)
    checksum = (-sum(body[5:])) & 0x7F
    return body + bytes([checksum, 0xF7])


def make_current_dump(order=None, effects_command=0x15):
    common = bytearray([0x40] * 0x2E)
    common[:8] = b"FACTORY "
    common[8] = 0x12
    common[9] = 0x64

    effects = bytearray([0x00] * 0x17)
    effects[0:6] = bytes([1, 0, 0x41, 0, 5, 0])

    controls = bytearray([0x40] * 9)
    controls[7] = 1

    packets = [
        make_packet(0x2E, (0x60, 0x00, 0x00), common),
        make_packet(effects_command, (0x60, 0x00, 0x30), effects),
        make_packet(0x09, (0x60, 0x00, 0x50), controls),
    ]
    for layer in range(1, 5):
        data = bytearray([0x40] * 0x29)
        data[0] = 63 if layer == 1 else 0
        data[1] = layer - 1
        data[2] = 9 + layer
        data[3] = 1
        data[4] = 0x44
        data[7] = 0x60 + layer
        data[10] = 0x40
        data[11] = 24 * layer
        data[12] = min(127, 24 * layer + 30)
        data[22] = 0 if layer == 2 else 1
        data[27] = 1 + layer
        data[28] = 120
        packets.append(make_packet(0x29, (0x60, layer, 0x00), data))
    if order is not None:
        packets = [packets[i] for i in order]
    return b"".join(packets)


class Cs1xCurrentPerformanceExportTests(unittest.TestCase):
    def test_decodes_seven_packet_current_edit_buffer_and_layer_selectors(self):
        raw = make_current_dump()
        report = parse_current_performance(raw, source_file="factory.syx", label="PRE demo")
        self.assertEqual(report["format"], "CS1X_CURRENT_PERFORMANCE_CAPTURE_V1")
        self.assertEqual(report["source"]["byte_size"], 319)
        self.assertEqual(report["source"]["crc32"], f"{zlib.crc32(raw) & 0xffffffff:08X}")
        self.assertEqual(report["source"]["sha1"], hashlib.sha1(raw).hexdigest().upper())
        self.assertEqual(report["source"]["sha256"], hashlib.sha256(raw).hexdigest().upper())
        self.assertEqual(report["source"]["label"], "PRE demo")
        self.assertEqual(report["capture"]["decoded_name"], "FACTORY")
        self.assertEqual(report["capture"]["packet_count"], 7)
        self.assertTrue(report["capture"]["all_checksums_valid"])
        self.assertEqual(len(report["layers"]), 4)
        self.assertEqual(report["packets"][0]["stream_offset"], 0)
        self.assertEqual(report["packets"][1]["stream_offset"], 57)

        layer1 = report["layers"][0]
        self.assertTrue(layer1["enabled"])
        self.assertEqual(layer1["voice_bank_msb"], 63)
        self.assertEqual(layer1["voice_bank_lsb"], 0)
        self.assertEqual(layer1["program_change_zero_based"], 10)
        self.assertEqual(layer1["program_number_data_list_1_based"], 11)
        self.assertEqual(layer1["key_low"], 24)
        self.assertEqual(layer1["key_high"], 54)
        self.assertEqual(layer1["velocity_low"], 2)
        self.assertEqual(layer1["velocity_high"], 120)
        self.assertEqual(layer1["note_shift_semitones"], 4)
        self.assertEqual(len(layer1["raw_payload_hex"]), 82)
        self.assertEqual(layer1["packet_stream_offset"], 111)
        self.assertFalse(report["layers"][1]["enabled"])

    def test_packet_order_is_not_assumed(self):
        raw = make_current_dump(order=[6, 2, 4, 0, 5, 1, 3])
        report = parse_current_performance(raw, source_file="reordered.syx")
        self.assertEqual([x["layer"] for x in report["layers"]], [1, 2, 3, 4])
        self.assertEqual(report["capture"]["decoded_name"], "FACTORY")

    def test_current_effects_command_0x17_is_also_accepted(self):
        report = parse_current_performance(
            make_current_dump(effects_command=0x17), source_file="current.syx"
        )
        self.assertTrue(report["capture"]["all_checksums_valid"])
        self.assertEqual(report["packets"][1]["command"], 0x17)

    def test_layer_csv_contains_the_raw_payload_and_selector(self):
        report = parse_current_performance(make_current_dump(), source_file="factory.syx")
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory) / "layers.csv"
            write_layers_csv(path, report["layers"])
            with path.open(newline="", encoding="utf-8") as source:
                rows = list(csv.DictReader(source))
        self.assertEqual(len(rows), 4)
        self.assertEqual(rows[0]["voice_bank_msb"], "63")
        self.assertEqual(rows[0]["program_number_data_list_1_based"], "11")
        self.assertEqual(len(rows[0]["raw_payload_hex"]), 82)

    def test_checksum_failure_is_rejected_by_default(self):
        raw = bytearray(make_current_dump())
        raw[20] ^= 0x01
        with self.assertRaisesRegex(CurrentPerformanceError, "invalid CS1x checksum"):
            parse_current_performance(bytes(raw), source_file="bad.syx")

    def test_invalid_checksum_can_be_exported_for_diagnostics(self):
        raw = bytearray(make_current_dump())
        raw[20] ^= 0x01
        report = parse_current_performance(
            bytes(raw), source_file="bad.syx", require_valid_checksums=False
        )
        self.assertFalse(report["capture"]["all_checksums_valid"])

    def test_rejects_missing_layer(self):
        messages = make_current_dump()
        packets = split_packets(messages)
        with self.assertRaisesRegex(CurrentPerformanceError, "exactly 7"):
            parse_current_performance(b"".join(packets[:-1]), source_file="missing.syx")

    def test_rejects_foreign_current_page_address(self):
        packets = split_packets(make_current_dump())
        first = bytearray(packets[0])
        first[6] = 0x70
        packets[0] = repair_checksum(bytes(first))
        with self.assertRaisesRegex(CurrentPerformanceError, "unexpected CS1x"):
            parse_current_performance(b"".join(packets), source_file="wrong-address.syx")

    def test_reports_invalid_key_and_velocity_intervals_without_fabricating_ranges(self):
        packets = split_packets(make_current_dump())
        layer_packet = bytearray(packets[3])
        layer_packet[9 + 11] = 100
        layer_packet[9 + 12] = 20
        layer_packet[9 + 27] = 110
        layer_packet[9 + 28] = 10
        packets[3] = repair_checksum(bytes(layer_packet))
        report = parse_current_performance(b"".join(packets), source_file="ranges.syx")
        self.assertFalse(report["layers"][0]["key_range_valid"])
        self.assertFalse(report["layers"][0]["velocity_range_valid"])
        self.assertEqual(
            report["layers"][0]["warnings"],
            ["key_low_exceeds_key_high", "velocity_low_exceeds_velocity_high"],
        )

    def test_rejects_non_7bit_payload(self):
        packets = split_packets(make_current_dump())
        layer_packet = bytearray(packets[3])
        layer_packet[9 + 0] = 0x80
        packets[3] = repair_checksum(bytes(layer_packet))
        with self.assertRaisesRegex(CurrentPerformanceError, "non-7-bit data"):
            parse_current_performance(b"".join(packets), source_file="non7bit.syx")

    def test_counts_bytes_outside_sysex_and_preserves_original_hash(self):
        payload = b"\x01\x02" + make_current_dump() + b"\xF8"
        report = parse_current_performance(payload, source_file="mixed.syx")
        self.assertEqual(report["source"]["outside_sysex_bytes_ignored"], 3)
        self.assertEqual(report["source"]["sha256"], hashlib.sha256(payload).hexdigest().upper())
        self.assertFalse(report["evidence_boundary"]["raw_source_modified"])
        self.assertTrue(report["evidence_boundary"]["raw_packets_embedded_in_report"])


def split_packets(raw):
    packets = []
    position = 0
    while position < len(raw):
        end = raw.index(0xF7, position) + 1
        packets.append(raw[position:end])
        position = end
    return packets


def repair_checksum(packet):
    data = bytearray(packet)
    data[-2] = (-sum(data[5:-2])) & 0x7F
    return bytes(data)


if __name__ == "__main__":
    unittest.main()
