import pathlib
import struct
import unittest

from tools.generate_cs1x_reference_midi import build_reference_midi


def read_tracks(data: bytes) -> tuple[int, int, list[bytes]]:
    if data[:4] != b"MThd":
        raise AssertionError("missing MIDI header")
    header_length, midi_format, track_count, ppqn = struct.unpack(">IHHH", data[4:14])
    if header_length != 6:
        raise AssertionError("unexpected MIDI header length")
    tracks = []
    offset = 14
    for _ in range(track_count):
        if data[offset:offset + 4] != b"MTrk":
            raise AssertionError("missing MIDI track marker")
        length = struct.unpack(">I", data[offset + 4:offset + 8])[0]
        start = offset + 8
        tracks.append(data[start:start + length])
        offset = start + length
    if offset != len(data):
        raise AssertionError("trailing bytes after MIDI tracks")
    return midi_format, ppqn, tracks


class Cs1xReferenceMidiTests(unittest.TestCase):
    def test_default_file_has_tempo_and_two_tracks(self):
        data = build_reference_midi()
        midi_format, ppqn, tracks = read_tracks(data)
        self.assertEqual(midi_format, 1)
        self.assertEqual(ppqn, 480)
        self.assertEqual(len(tracks), 2)
        self.assertIn(b"\xFF\x51\x03\x07\xA1\x20", tracks[0])  # 120 BPM
        self.assertTrue(tracks[0].endswith(b"\x00\xFF\x2F\x00"))
        self.assertTrue(tracks[1].endswith(b"\x00\xFF\x2F\x00"))

    def test_default_setup_uses_xg_bank_zero_program_one_and_dry_sends(self):
        _, _, tracks = read_tracks(build_reference_midi())
        notes = tracks[1]
        self.assertIn(b"\xB0\x78\x00", notes)  # CC120 clear
        self.assertIn(b"\xB0\x00\x00", notes)  # Bank MSB
        self.assertIn(b"\xB0\x20\x00", notes)  # Bank LSB
        self.assertIn(b"\xC0\x00", notes)      # Program 1 -> MIDI zero-based 0
        self.assertIn(b"\xB0\x5B\x00", notes)  # Reverb send
        self.assertIn(b"\xB0\x5D\x00", notes)  # Chorus send
        self.assertIn(b"\xB0\x5E\x00", notes)  # Variation send

    def test_velocity_and_key_sweeps_are_present(self):
        _, _, tracks = read_tracks(build_reference_midi())
        notes = tracks[1]
        for velocity in (1, 32, 64, 96, 100, 127):
            self.assertIn(bytes([0x90, 60, velocity]), notes)
        for key in (48, 54, 60, 66, 72):
            self.assertIn(bytes([0x90, key, 100]), notes)
        self.assertIn(b"\xB0\x7B\x00", notes)  # All Notes Off at end

    def test_selector_and_channel_are_configurable(self):
        _, _, tracks = read_tracks(build_reference_midi(
            bank_msb=63, bank_lsb=7, program=128, channel=4, tempo_bpm=100
        ))
        notes = tracks[1]
        self.assertIn(b"\xB3\x00\x3F", notes)
        self.assertIn(b"\xB3\x20\x07", notes)
        self.assertIn(b"\xC3\x7F", notes)
        self.assertIn(b"\xB3\x5B\x00", notes)

    def test_rejects_invalid_midi_parameter_ranges(self):
        invalid = (
            {"bank_msb": 128}, {"bank_lsb": -1}, {"program": 0},
            {"program": 129}, {"channel": 0}, {"channel": 17},
            {"tempo_bpm": 0}, {"tempo_bpm": 301},
        )
        for arguments in invalid:
            with self.subTest(arguments=arguments):
                with self.assertRaises(ValueError):
                    build_reference_midi(**arguments)


if __name__ == "__main__":
    unittest.main()
