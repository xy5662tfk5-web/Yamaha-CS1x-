import unittest

from tools.extract_cs1x_sysex_from_smf import (
    SMFFormatError,
    cs1x_checksum_valid,
    inspect_seven_packet_groups,
    parse_smf_sysex,
    repair_cs1x_checksum,
)


def vlq(value):
    out = [value & 0x7F]
    value >>= 7
    while value:
        out.insert(0, (value & 0x7F) | 0x80)
        value >>= 7
    return bytes(out)


def packet(command, address, payload):
    header = bytes([0xF0, 0x43, 0x00, 0x4B, 0x00, len(payload), *address])
    body = header + bytes(payload)
    checksum = (-sum(body[5:])) & 0x7F
    return body + bytes([checksum, 0xF7])


def build_smf(events, midi_format=0, tracks=1, division=480):
    header = b"MThd" + (6).to_bytes(4, "big")
    header += midi_format.to_bytes(2, "big") + tracks.to_bytes(2, "big")
    header += division.to_bytes(2, "big")
    chunks = []
    for event_bytes in events:
        track = event_bytes + b"\x00\xFF\x2F\x00"
        chunks.append(b"MTrk" + len(track).to_bytes(4, "big") + track)
    return header + b"".join(chunks)


def sysex_event(message, delta=0):
    return vlq(delta) + b"\xF0" + vlq(len(message) - 1) + message[1:]


class SMFSysExExtractionTests(unittest.TestCase):
    def test_extracts_f0_messages_and_retains_tick_and_track(self):
        msg = packet(0x2E, (0x60, 0, 0), bytes(range(0x2E)))
        raw = build_smf([sysex_event(msg, 120)])
        parsed = parse_smf_sysex(raw)
        self.assertEqual(parsed["format"], 0)
        self.assertEqual(parsed["division"], 480)
        self.assertEqual(len(parsed["messages"]), 1)
        self.assertEqual(parsed["messages"][0]["raw"], msg)
        self.assertEqual(parsed["messages"][0]["tick"], 120)
        self.assertEqual(parsed["messages"][0]["track"], 0)

    def test_handles_f7_continuation_and_running_status_channel_events(self):
        msg = packet(0x29, (0x60, 1, 0), bytes([0x40] * 0x29))
        split = len(msg) // 2
        first = msg[1:split]
        second = msg[split:]
        events = (
            b"\x00\x90\x3C\x64"          # note-on
            + b"\x05\x3D\x64"            # running-status note-on
            + b"\x00\xF0" + vlq(len(first)) + first
            + b"\x02\xF7" + vlq(len(second)) + second
        )
        parsed = parse_smf_sysex(build_smf([events]))
        self.assertEqual(len(parsed["messages"]), 1)
        self.assertEqual(parsed["messages"][0]["raw"], msg)
        self.assertEqual(parsed["messages"][0]["tick"], 5)  # tick of the F0 start event

    def test_seven_packet_group_classifier_marks_duplicate_09_anomaly(self):
        header = packet(0x2E, (0x70, 3, 0), b"TestName" + bytes([0x40] * 0x26))
        common09 = packet(0x09, (0x70, 3, 0x50), bytes([0x40] * 9))
        layers = [packet(0x29, (0x71 + i, 3, 0), bytes([0x40] * 0x29)) for i in range(4)]
        result = inspect_seven_packet_groups([header, common09, common09, *layers])[0]
        self.assertFalse(result["standard_packet_shape"])
        self.assertTrue(result["duplicate_09_identical"])
        self.assertTrue(result["all_checksums_valid"])

    def test_standard_group_is_identified_and_checksums_are_independent(self):
        header = packet(0x2E, (0x70, 0, 0), b"Preset  " + bytes([0x40] * 0x26))
        common17 = packet(0x17, (0x70, 0, 0x30), bytes([0x40] * 0x17))
        common09 = packet(0x09, (0x70, 0, 0x50), bytes([0x40] * 9))
        layers = [packet(0x29, (0x71 + i, 0, 0), bytes([0x40] * 0x29)) for i in range(4)]
        group = [header, common17, common09, *layers]
        result = inspect_seven_packet_groups(group)[0]
        self.assertTrue(result["standard_packet_shape"])
        self.assertTrue(result["all_checksums_valid"])
        damaged = bytearray(group[0])
        damaged[-2] ^= 1
        self.assertFalse(cs1x_checksum_valid(bytes(damaged)))
        repaired = repair_cs1x_checksum(bytes(damaged))
        self.assertTrue(cs1x_checksum_valid(repaired))
        self.assertEqual(repaired[:-2], bytes(damaged)[:-2])

    def test_rejects_truncated_chunks_and_unterminated_sysex(self):
        with self.assertRaises(SMFFormatError):
            parse_smf_sysex(b"MThd" + b"\x00" * 8)
        incomplete = b"\x00\xF0\x02\x43\x00"  # no F7 terminator
        with self.assertRaises(SMFFormatError):
            parse_smf_sysex(build_smf([incomplete]))


if __name__ == "__main__":
    unittest.main()
