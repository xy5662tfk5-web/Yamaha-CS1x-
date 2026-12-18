import pathlib
import struct
import tempfile
import unittest

from cs1x_performance_bank_audit import (
    AuditError, PFB_HEADER, audit_file, checksum_valid, decode_performance,
    parse_midi_sysex, parse_sysex_stream, repair_checksum, repair_stream_file,
)

def packet(count,page,middle,low,payload,bad_checksum=False):
    body=bytearray([0x43,0x10,0x4b,0,count,page,middle,low])
    body.extend(payload)
    check=(-sum(body[4:])) & 0x7f
    if bad_checksum: check=(check+1)&0x7f
    return bytes([0xf0])+body+bytes([check,0xf7])

def make_performance(slot=0,name=b"TESTPERF",bad_checksum=False):
    common=bytearray(0x2e)
    common[:8]=name[:8].ljust(8,b" ")
    common[8]=3; common[9]=100
    common[41]=0; common[42]=120
    common[43]=9; common[44]=7; common[45]=1
    effects=bytearray(0x15); controls=bytearray(9)
    result=[packet(0x2e,0x70,slot,0,common,bad_checksum),
            packet(0x15,0x70,slot,0x30,effects),
            packet(9,0x70,slot,0x50,controls)]
    for i in range(4):
        layer=bytearray(0x29); layer[2]=i; layer[7]=96
        layer[22]=1 if i<2 else 0; layer[24]=0x40
        result.append(packet(0x29,0x71+i,slot,0,layer))
    return result

def vlq(value):
    out=[value&0x7f]; value >>= 7
    while value:
        out.insert(0,(value&0x7f)|0x80); value >>= 7
    return bytes(out)

def midi_file(messages):
    track=bytearray()
    for i,msg in enumerate(messages):
        track.extend(vlq(0 if i==0 else 12)); track.append(0xf0)
        payload=msg[1:]; track.extend(vlq(len(payload))); track.extend(payload)
    track.extend(b"\x00\xff\x2f\x00")
    return b"MThd"+struct.pack(">IHHH",6,0,1,96)+b"MTrk"+struct.pack(">I",len(track))+track

class PerformanceBankAuditTests(unittest.TestCase):
    def test_decode_performance(self):
        row=decode_performance(make_performance())
        self.assertEqual(row["name"],"TESTPERF")
        self.assertEqual(row["slot_zero_based"],0)
        self.assertEqual(row["tempo_bpm"],120)
        self.assertEqual(row["arpeggiator_type_name"],"UpDwBOct1")
        self.assertEqual(row["subdivide_note"],"1/16")
        self.assertEqual(row["active_layer_count"],2)

    def test_raw_syx_grouping(self):
        messages=make_performance(0)+make_performance(1,b"SECOND")
        with tempfile.TemporaryDirectory() as d:
            f=pathlib.Path(d)/"bank.syx"; f.write_bytes(b"".join(messages))
            report=audit_file(f)
        self.assertEqual(report["performance_count"],2)
        self.assertEqual(report["valid_cs1x_bulk_checksums"],14)

    def test_pfb_container(self):
        with tempfile.TemporaryDirectory() as d:
            f=pathlib.Path(d)/"bank.pfb"; f.write_bytes(PFB_HEADER+b"".join(make_performance()))
            self.assertEqual(audit_file(f)["format"],"pfb")

    def test_midi_sysex(self):
        msgs=make_performance(); midi=midi_file(msgs)
        self.assertEqual(parse_midi_sysex(midi),msgs)
        with tempfile.TemporaryDirectory() as d:
            f=pathlib.Path(d)/"bank.mid"; f.write_bytes(midi)
            self.assertEqual(audit_file(f)["performance_count"],1)

    def test_repair_changes_only_checksum_byte(self):
        original=make_performance(bad_checksum=True)[0]
        fixed=repair_checksum(original)
        self.assertFalse(checksum_valid(original)); self.assertTrue(checksum_valid(fixed))
        self.assertEqual(fixed[:-2],original[:-2]); self.assertEqual(fixed[-1],original[-1])

    def test_repair_never_overwrites_source(self):
        msgs=make_performance(bad_checksum=True)
        with tempfile.TemporaryDirectory() as d:
            src=pathlib.Path(d)/"bad.syx"; dst=pathlib.Path(d)/"fixed.syx"
            original=b"".join(msgs); src.write_bytes(original)
            result=repair_stream_file(src,dst)
            self.assertEqual(result["checksum_bytes_changed"],1)
            self.assertEqual(src.read_bytes(),original)
            self.assertTrue(all(checksum_valid(m) for m in parse_sysex_stream(dst.read_bytes())))
            with self.assertRaises(AuditError): repair_stream_file(src,src)

    def test_bad_checksum_rejected_unless_override(self):
        msgs=make_performance(bad_checksum=True)
        with tempfile.TemporaryDirectory() as d:
            f=pathlib.Path(d)/"bad.syx"; f.write_bytes(b"".join(msgs))
            with self.assertRaises(AuditError): audit_file(f)
            report=audit_file(f,require_checksums=False)
        self.assertEqual(report["invalid_cs1x_bulk_checksums"],1)

    def test_missing_layer_rejected(self):
        with self.assertRaises(AuditError): decode_performance(make_performance()[:-1])

    def test_invalid_stream_rejected(self):
        with self.assertRaises(AuditError): parse_sysex_stream(b"not sysex")

if __name__=="__main__":
    unittest.main()
