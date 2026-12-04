import unittest

from tools.scan_cs1x_performance_archives import (
    FACTORY_PRESET_NAMES,
    inspect_blob,
    parse_cs1x_bulk_packet,
)


def packet(count, address, payload, checksum_ok=True):
    body = bytes([0xF0, 0x43, 0x00, 0x4B, 0x00, count, *address]) + payload
    checksum = (-sum(body[4:])) & 0x7F
    if not checksum_ok:
        checksum ^= 0x01
    return body + bytes([checksum, 0xF7])


def vlq(value):
    out = [value & 0x7F]
    value >>= 7
    while value:
        out.insert(0, (value & 0x7F) | 0x80)
        value >>= 7
    return bytes(out)


def smf_with_sysex(message):
    event = b"\x00\xF0" + vlq(len(message) - 1) + message[1:]
    track = event + b"\x00\xFF\x2F\x00"
    header = b"MThd" + (6).to_bytes(4, "big") + (0).to_bytes(2, "big")
    header += (1).to_bytes(2, "big") + (480).to_bytes(2, "big")
    return header + b"MTrk" + len(track).to_bytes(4, "big") + track


class Cs1xArchiveScanTests(unittest.TestCase):
    def test_first_ten_factory_names_match_yamaha_data_list(self):
        self.assertEqual(FACTORY_PRESET_NAMES[1], "um Trax1")
        self.assertEqual(FACTORY_PRESET_NAMES[2], "Sin*Arp")
        self.assertEqual(FACTORY_PRESET_NAMES[10], "Fly")

    def test_valid_common_header_detects_verified_name(self):
        message = packet(0x2E, (0x70, 0x00, 0x00), b"um Trax1" + bytes(0x26))
        result = inspect_blob("preset.syx", message, ".syx")
        self.assertIsNotNone(result)
        self.assertEqual(result["common_header_count"], 1)
        self.assertEqual(result["factory_signature_matches"][0]["factory_preset_number"], 1)

    def test_checksum_invalid_name_is_not_a_verified_match(self):
        message = packet(0x2E, (0x70, 0x00, 0x00), b"um Trax1" + bytes(0x26), False)
        result = inspect_blob("bad.syx", message, ".syx")
        self.assertIsNotNone(result)
        self.assertEqual(result["checksum_invalid_cs1x_packet_count"], 1)
        self.assertEqual(result["factory_signature_matches"], [])

    def test_editor_bank_extension_is_scanned_as_raw_sysex(self):
        message = packet(0x2E, (0x70, 0x00, 0x00), b"um Trax1" + bytes(0x26))
        result = inspect_blob("Preset.bank", message, ".bank")
        self.assertIsNotNone(result)
        self.assertEqual(result["common_header_count"], 1)

    def test_plain_text_signature_is_not_accepted_as_sysex_evidence(self):
        result = inspect_blob("random.bin", b"1st Step Pulsar TeknoBox", ".bin")
        self.assertIsNone(result)

    def test_smf_events_are_parsed_by_track_framing(self):
        message = packet(0x2E, (0x70, 0x00, 0x00), b"Sin*Arp " + bytes(0x26))
        result = inspect_blob("preset.mid", smf_with_sysex(message), ".mid")
        self.assertIsNotNone(result)
        self.assertEqual(result["source_kind"], "smf")
        self.assertEqual(result["factory_signature_matches"][0]["factory_preset_number"], 2)

    def test_declared_byte_count_must_match_packet_length(self):
        message = packet(0x2E, (0x70, 0x00, 0x00), b"um Trax1" + bytes(0x26))
        damaged = message[:-2] + bytes([message[-2], 0x00, 0xF7])
        self.assertIsNone(parse_cs1x_bulk_packet(damaged))


if __name__ == "__main__":
    unittest.main()
