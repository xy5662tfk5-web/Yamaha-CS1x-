import tempfile
import unittest
from pathlib import Path
from tools import recover_cs1x_crlf_duplicates as r

def pkt(page, mid, low, data):
    h = bytes([0xF0, 0x43, 0, 0x4B, 0, len(data), page, mid, low])
    return h + data + bytes([(-sum(h[5:] + data)) & 0x7F, 0xF7])

def fixture():
    common = bytearray([0x20] * 46); common[11] = 10
    effects = bytes([0x20] * 23)
    control = bytearray([0x20] * 9); control[1] = 10
    layers = [bytearray([0x20] * 41) for _ in range(4)]
    layers[0][6] = 10; layers[3][9] = 10
    return b"".join([
        pkt(0x60, 0, 0, bytes(common)), pkt(0x60, 0, 0x30, effects),
        pkt(0x60, 0, 0x50, bytes(control)),
        pkt(0x60, 1, 0, bytes(layers[0])), pkt(0x60, 2, 0, bytes(layers[1])),
        pkt(0x60, 3, 0, bytes(layers[2])), pkt(0x60, 4, 0, bytes(layers[3])),
    ])

class RecoveryTests(unittest.TestCase):
    def test_exact_repair_single_and_multiple_bytes(self):
        ref = fixture(); packets = r.split_packets(ref)
        damaged = [bytearray(x) for x in packets]
        damaged[3][15] = 13; damaged[0][20] = 13; damaged[6][18] = 13
        found = r.exact_repair(b"".join(map(bytes, damaged)), [("ref.syx", ref)])
        self.assertIsNotNone(found)
        self.assertEqual(found[0], ref)
        self.assertEqual(len(found[2]), 3)
        self.assertTrue(r.valid_edit_buffer(found[0]))

    def test_no_checksum_only_guess_and_reject_other_changes(self):
        ref = fixture(); packets = r.split_packets(ref)
        damaged = bytearray(packets[3]); damaged[15] = 13; damaged[16] ^= 1
        candidate = b"".join(packets[:3]) + bytes(damaged) + b"".join(packets[4:])
        self.assertIsNone(r.exact_repair(candidate, [("ref.syx", ref)]))
        self.assertIsNone(r.exact_repair(candidate, [("bad.syx", candidate)]))
        self.assertIsNone(r.exact_repair(candidate, []))

    def test_folder_recovery_preserves_source(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp); c = root / "candidate"; refs = root / "refs"; out = root / "out"
            c.mkdir(); (refs / "dup").mkdir(parents=True)
            ref = fixture(); parts = r.split_packets(ref)
            bad = bytearray(parts[2]); bad[10] = 13
            candidate = b"".join(parts[:2]) + bytes(bad) + b"".join(parts[3:])
            (c / "demo.syx").write_bytes(candidate)
            (refs / "dup" / "DEMO.SYX").write_bytes(ref)
            report = r.recover(c, refs, out)
            self.assertEqual(report["recovered_exact_duplicates"], 1)
            self.assertEqual((out / "demo.syx").read_bytes(), ref)
            self.assertEqual((c / "demo.syx").read_bytes(), candidate)

if __name__ == "__main__":
    unittest.main()
