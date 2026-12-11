import hashlib
import pathlib
import tempfile
import unittest

import compare_cs1x_performance_dumps as diff


def make_packet(count, payload, slot=0, address=0x70, low=0):
    packet = bytearray([0xF0, 0x43, 0x00, 0x4B, 0x00, count,
                        address, slot, low])
    packet.extend(payload)
    packet.extend((0, 0xF7))
    packet[-2] = (-sum(packet[5:-2])) & 0x7F
    return bytes(packet)


def make_performance(name="TEST", layer_edits=None, count2=0x15):
    layer_edits = layer_edits or {}
    counts = (0x2E, count2, 0x09, 0x29, 0x29, 0x29, 0x29)
    packets = []
    for index, count in enumerate(counts):
        payload = bytearray(count)
        if index == 0:
            payload[:8] = name.encode("ascii").ljust(8, b" ")
        if index >= 3:
            layer = index - 3
            payload[0:3] = bytes((0x3F, layer, 7))
            payload[22] = 1 if layer < 2 else 0
            for offset, value in layer_edits.get(layer, {}).items():
                payload[offset] = value
        packets.append(make_packet(count, payload, slot=3, low=0x30 if index == 1 else 0))
    return b"".join(packets)


def snapshot(data, name):
    return diff._record_from_bytes(data, name, len(data), hashlib.sha256(data).hexdigest(), None)


class PerformanceDumpDiffTests(unittest.TestCase):
    def test_reports_single_raw_parameter_byte_change(self):
        before = snapshot(make_performance(), "before.syx")
        after = snapshot(make_performance(layer_edits={0:{31:0x55}}), "after.syx")
        report = diff.compare_snapshots(before, after)
        self.assertEqual(report["changed_payload_byte_count"], 1)
        change = report["changed_bytes"][0]
        self.assertEqual(change["packet_name"], "layer-1")
        self.assertEqual(change["payload_offset"], 31)
        self.assertEqual((change["before"], change["after"]), ("0x00", "0x55"))

    def test_reports_layer_selector_and_receive_enable_changes(self):
        before = snapshot(make_performance(), "before")
        after = snapshot(make_performance(layer_edits={1:{1:2,2:0x11,22:0}}), "after")
        report = diff.compare_snapshots(before, after)
        changes = report["layer_selector_changes"]
        self.assertEqual(len(changes), 1)
        self.assertEqual(changes[0]["layer"], 2)
        self.assertEqual(set(changes[0]["changed_fields"]),
                         {"bank_lsb", "program_change", "receive_note_enabled"})

    def test_accepts_bank_record_and_edit_buffer_signatures(self):
        for count2, expected in ((0x15, "preset-bank-record"),
                                 (0x17, "edit-buffer-snapshot")):
            snap = snapshot(make_performance(count2=count2), "test")
            self.assertEqual(snap.framing, expected)

    def test_rejects_invalid_checksum(self):
        data = bytearray(make_performance())
        data[20] ^= 0x01
        with self.assertRaises(diff.SnapshotError):
            snapshot(bytes(data), "bad")

    def test_extracts_one_slot_from_full_128_record_bank(self):
        record = make_performance()
        bank = record * 128
        with tempfile.TemporaryDirectory() as temp:
            path = pathlib.Path(temp) / "factory.bank"
            path.write_bytes(bank)
            snap = diff.load_snapshot(path, slot=7)
        self.assertEqual(snap.selected_bank_slot, 7)
        self.assertEqual(snap.performance_name, "TEST")
        self.assertEqual(snap.record_size, 317)

    def test_requires_slot_for_full_bank(self):
        with tempfile.TemporaryDirectory() as temp:
            path = pathlib.Path(temp) / "factory.bank"
            path.write_bytes(make_performance() * 128)
            with self.assertRaises(diff.SnapshotError):
                diff.load_snapshot(path)

    def test_raw_dump_rejects_bank_slot_argument(self):
        with tempfile.TemporaryDirectory() as temp:
            path = pathlib.Path(temp) / "one.syx"
            path.write_bytes(make_performance())
            with self.assertRaises(diff.SnapshotError):
                diff.load_snapshot(path, slot=1)

    def test_stream_rejects_non_sysex_bytes_between_packets(self):
        data = make_performance()
        broken = data[:57] + b"\x00" + data[57:]
        with self.assertRaises(diff.SnapshotError):
            snapshot(broken, "bad")


if __name__ == "__main__":
    unittest.main()
