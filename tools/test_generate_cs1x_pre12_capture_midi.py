from __future__ import annotations

import importlib.util
import pathlib
import sys
import unittest

SCRIPT = pathlib.Path(__file__).with_name("generate_cs1x_pre12_capture_midi.py")
SPEC = importlib.util.spec_from_file_location("generate_cs1x_pre12_capture_midi", SCRIPT)
assert SPEC and SPEC.loader
M = importlib.util.module_from_spec(SPEC)
sys.modules[SPEC.name] = M
SPEC.loader.exec_module(M)


class Pre12CaptureMidiTest(unittest.TestCase):
    def test_standard_midi_header_and_program_bank_events(self):
        data = M.build_midi()
        self.assertEqual(data[:4], b"MThd")
        self.assertEqual(int.from_bytes(data[4:8], "big"), 6)
        self.assertEqual(int.from_bytes(data[8:10], "big"), 0)
        self.assertEqual(int.from_bytes(data[10:12], "big"), 1)
        self.assertEqual(data[14:18], b"MTrk")
        track_length = int.from_bytes(data[18:22], "big")
        self.assertEqual(track_length, len(data) - 22)
        self.assertEqual(data.count(bytes((0xB0, 0x00, 0x3F))), 6)
        self.assertEqual(data.count(bytes((0xB0, 0x20, 0x0C))), 6)
        for program in range(6):
            self.assertIn(bytes((0xC0, program)), data)

    def test_has_504_note_on_and_note_off_events(self):
        data = M.build_midi()
        track = data[22:]
        self.assertEqual(track.count(bytes((0x90, 13, 100))), 6)
        note_on_count = sum(
            track.count(bytes((0x90, note, 100)))
            for note in range(M.NOTE_LOW, M.NOTE_HIGH + 1)
        )
        note_off_count = sum(
            track.count(bytes((0x80, note, 0)))
            for note in range(M.NOTE_LOW, M.NOTE_HIGH + 1)
        )
        self.assertEqual(note_on_count, 504)
        self.assertEqual(note_off_count, 504)

    def test_invalid_velocity_is_rejected(self):
        with self.assertRaisesRegex(ValueError, "velocity"):
            M.build_midi(velocity=0)


if __name__ == "__main__":
    unittest.main()
