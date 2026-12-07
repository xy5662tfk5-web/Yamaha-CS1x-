import importlib.util
import unittest
from pathlib import Path

SCRIPT = Path(__file__).with_name("build_mu50_xg_bank0_reference_bundle.py")
spec = importlib.util.spec_from_file_location("mu50_xg_builder", SCRIPT)
builder = importlib.util.module_from_spec(spec)
import sys
sys.modules[spec.name] = builder
spec.loader.exec_module(builder)

class Mu50XgBank0BuilderTests(unittest.TestCase):
    def test_sample_window_keeps_interpolation_guard(self):
        self.assertEqual(builder.sample_window(10, 20, 0x00), (-20, 44))
        self.assertEqual(builder.sample_window(10, 20, 0x80), (-10, 21))
        self.assertEqual(builder.sample_window(10, 20, 0xC3), (-9, 21))

    def test_packet_checksum_and_packet_size(self):
        packet = builder.packet([0x01,0x02,0x03], 0x70, 0x2a, 0x00)
        self.assertEqual(len(packet), 3 + 4 + 3 + 1 + 1 + 1)
        self.assertEqual(packet[0], 0xF0)
        self.assertEqual(packet[-1], 0xF7)
        self.assertEqual(sum(packet[5:-1]) & 0x7f, 0)

    def test_bank_contains_128_complete_slots_and_896_valid_packets(self):
        voices=[{"name":f"V{i:03d}","elements":[]} for i in range(128)]
        data=builder.performance_bank(voices,list(range(128)))
        self.assertEqual(len(data),128*317)
        cursor=0
        lengths=[57,32,20,52,52,52,52]
        for slot in range(128):
            for length in lengths:
                packet=data[cursor:cursor+length]
                self.assertEqual(packet[0],0xF0)
                self.assertEqual(packet[-1],0xF7)
                self.assertEqual((sum(packet[5:-1])&0x7f),0)
                self.assertEqual(packet[7],slot)
                cursor+=length
        self.assertEqual(cursor,len(data))

    def test_invalid_firmware_fingerprint_is_refused(self):
        with self.assertRaises(builder.BundleError):
            builder.normalize_rom(bytes(builder.ROM_SIZE))

if __name__=="__main__":
    unittest.main()
