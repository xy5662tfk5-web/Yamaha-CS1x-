from __future__ import annotations
import importlib.util
import pathlib
import unittest

SCRIPT = pathlib.Path(__file__).with_name("import_qs300_voice_catalog.py")
SPEC = importlib.util.spec_from_file_location("import_qs300_voice_catalog", SCRIPT)
assert SPEC and SPEC.loader
M = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(M)


def make_message(*, switch=1, wave=37, key=(0, 127), velocity=(1, 127)):
    data = bytearray(M.VOICE_DATA_BYTES)
    data[:8] = b"TestVoic"
    data[11] = switch
    for index in range(4):
        element = bytearray(M.ELEMENT_BYTES)
        if index == 0:
            element[0], element[1] = (wave >> 7) & 0x7F, wave & 0x7F
            element[2:6] = bytes([key[0], key[1], velocity[0], velocity[1]])
            element[15], element[16] = 64, 64
        start = M.VOICE_COMMON_BYTES + index * M.ELEMENT_BYTES
        data[start:start + M.ELEMENT_BYTES] = element
    return bytes([0xF0, 0x43, 0x00, 0x4B, 0x02, 0x7D, 0x11, 0x00, 0x00]) + bytes(data) + bytes([(-sum(bytes([0x02,0x7D,0x11,0,0]) + bytes(data))) & 0x7F, 0xF7])


class Qs300VoiceImportTest(unittest.TestCase):
    def test_parses_element_and_wave_number(self):
        out = M.parse_voice_sysex(make_message(wave=0x123).hex())
        self.assertEqual(out["name"], "TestVoic")
        self.assertEqual(out["active_element_count"], 1)
        self.assertEqual(out["elements"][0]["wave_number"], 0x123)
        self.assertEqual(out["elements"][0]["key_low"], 0)
        self.assertEqual(out["elements"][0]["key_high"], 127)

    def test_uses_active_element_switch(self):
        out = M.parse_voice_sysex(make_message(switch=0x05).hex())
        self.assertEqual([e["element"] for e in out["elements"]], [1, 3])

    def test_rejects_bad_checksum(self):
        msg = bytearray(make_message())
        msg[-2] ^= 1
        with self.assertRaisesRegex(M.VoiceImportError, "checksum"):
            M.parse_voice_sysex(msg.hex())

    def test_rejects_wrong_model(self):
        msg = bytearray(make_message())
        msg[3] = 0x50
        with self.assertRaisesRegex(M.VoiceImportError, "model"):
            M.parse_voice_sysex(msg.hex())

    def test_rejects_invalid_ranges(self):
        msg = make_message(key=(90, 20))
        with self.assertRaisesRegex(M.VoiceImportError, "inverted"):
            M.parse_voice_sysex(msg.hex())


if __name__ == "__main__":
    unittest.main()
