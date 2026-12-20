import importlib.util
import json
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
        self.assertEqual(builder.sample_window(10, 20, 0x00), (-20, 42))
        self.assertEqual(builder.sample_window(10, 20, 0x80), (-10, 21))
        self.assertEqual(builder.sample_window(10, 20, 0xC3), (-9, 21))

    def test_compressed8_span_keeps_loop_anchor_guard_byte(self):
        data_address, encoded_length, anchor, read_start, read_end = builder.sample_data_span(0x001000, 0, 2705, 0xDF)
        self.assertEqual(data_address, anchor)
        self.assertEqual(read_start, anchor + 1)
        self.assertEqual(data_address + encoded_length, read_end)
        self.assertEqual(encoded_length, 2706)

    def test_compressed8_read_footprint_edges_and_anchor_guard(self):
        # DPCM's low six control bits are predictor smoothing, not the PCM
        # fractional-loop adjustment. These cases mirror the SWP00 read
        # footprint for attack+loop, one-shot, and empty pre-loop streams.
        cases = [
            # attack, loop, control, expected relative read start/end
            (5, 4, 0xC0, -4, 5),
            (5, 4, 0xDF, -4, 5),
            (4, 0, 0xC0, -3, 1),
            (0, 1, 0xC1, 1, 2),
            (0, 0, 0xFF, 1, 2),
        ]
        anchor = 0x002000
        for attack, loop, control, expected_start, expected_end in cases:
            data_address, encoded_length, actual_anchor, read_start, read_end = (
                builder.sample_data_span(anchor, attack, loop, control)
            )
            self.assertEqual(actual_anchor, anchor)
            self.assertEqual(read_start, anchor + expected_start)
            self.assertEqual(read_end, anchor + expected_end)
            self.assertLessEqual(data_address, anchor)
            self.assertEqual(data_address + encoded_length, read_end)
            self.assertGreaterEqual(data_address, 0)

        # The anchor byte must remain inside the encoded metadata span even
        # when the first DPCM decode read starts at anchor + 1.
        data_address, encoded_length, actual_anchor, read_start, read_end = (
            builder.sample_data_span(anchor, 0, 1, 0xC1)
        )
        self.assertEqual(data_address, anchor)
        self.assertEqual(read_start, anchor + 1)
        self.assertLess(actual_anchor, data_address + encoded_length)

    def test_compressed8_preloop_underflow_is_rejected(self):
        with self.assertRaises(builder.BundleError):
            builder.sample_data_span(3, 5, 4, 0xC0)

    def test_packet_checksum_and_packet_size(self):
        packet = builder.packet([0x01,0x02,0x03], 0x70, 0x2a, 0x00)
        self.assertEqual(len(packet), 5 + 4 + 3 + 1 + 1)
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

    def test_all_bank0_performances_accept_full_note_and_velocity_range(self):
        voices=[{"name":f"V{i:03d}","elements":[]} for i in range(128)]
        data=builder.performance_bank(voices,list(range(128)))
        packet_lengths=[57,32,20,52,52,52,52]
        for slot in range(128):
            offset=slot*317
            # Skip common, effects and control packets: layer packet 0 starts at 109.
            layer_offset=offset+sum(packet_lengths[:3])
            for layer in range(4):
                packet=data[layer_offset:layer_offset+52]
                self.assertEqual(len(packet),52)
                self.assertEqual(packet[0],0xF0)
                self.assertEqual(packet[-1],0xF7)
                payload=packet[9:-2]
                self.assertEqual(len(payload),0x29)
                self.assertEqual(payload[11],0,
                    f"slot {slot+1} layer {layer+1} lower note limit")
                self.assertEqual(payload[12],127,
                    f"slot {slot+1} layer {layer+1} upper note limit")
                self.assertEqual(payload[27],1,
                    f"slot {slot+1} layer {layer+1} velocity low")
                self.assertEqual(payload[28],127,
                    f"slot {slot+1} layer {layer+1} velocity high")
                self.assertEqual(payload[22],1 if layer==0 else 0)
                layer_offset+=52

    def test_generated_bundle_text_files_use_real_line_endings(self):
        import tempfile
        import zipfile
        from unittest.mock import patch

        wave = b"MU50 test wave"
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            input_zip = root / "reference.zip"
            output = root / "bundle"
            with zipfile.ZipFile(input_zip, "w") as archive:
                archive.writestr("xr174c0.ic7", b"firmware-fixture")
                archive.writestr("xq057c0.ic18", wave[:7])
                archive.writestr("xq058c0.ic19", wave[7:])

            fake_voices = [
                {"name":f"VOICE {index:03d}", "elements":[]}
                for index in range(128)
            ]
            fake_performance = bytes(128 * 317)
            with (
                patch.object(builder, "WAVE_SIZE", len(wave)),
                patch.object(builder, "WAVE_CRC", builder.crc32(wave)),
                patch.object(builder, "WAVE_SHA1", builder.sha1(wave)),
                patch.object(builder, "normalize_rom", return_value=b"normalized firmware"),
                patch.object(builder, "parse_voice_tables", return_value=(fake_voices, list(range(128)))),
                patch.object(builder, "parse_samples", return_value=([], [])),
                patch.object(builder, "performance_bank", return_value=fake_performance),
            ):
                builder.build(input_zip, output)

            runtime = (output / "runtime.ini").read_text(encoding="utf-8")
            windows = (output / "wave_windows.psv").read_text(encoding="utf-8")
            samples = (output / "samples.psv").read_text(encoding="utf-8")
            voices = (output / "voices.psv").read_text(encoding="utf-8")
            manifest_text = (output / "bundle-manifest.json").read_text(encoding="utf-8")
            readme = (output / "README.txt").read_text(encoding="utf-8")

            self.assertIn("\n", runtime)
            self.assertIn("format=CS1X_RUNTIME_BUNDLE_V3\n", runtime)
            self.assertIn("wave_rom_2=NO_DUMP\n", runtime)
            self.assertIn("wave_rom_2_crc32=NO_DUMP\n", runtime)
            self.assertFalse((output / "wave2-not-dumped-placeholder.bin").exists())
            self.assertTrue((output / "Install-MU50-Wave-ROM1-Reference.command").read_text(encoding="utf-8").startswith("#!/bin/bash\n"))
            self.assertTrue((output / "Install-MU50-Wave-ROM1-Reference.command").stat().st_mode & 0o100)
            self.assertNotIn("dsp_preview=", runtime)
            self.assertIn("wave_windows=wave_windows.psv\n", runtime)
            self.assertNotIn("\\n", runtime)
            self.assertIn("\n", windows)
            self.assertNotIn("\\n", windows)
            self.assertIn("\n", samples)
            self.assertIn("\n", voices)
            self.assertNotIn("\\n", samples)
            self.assertNotIn("\\n", voices)
            manifest = json.loads(manifest_text)
            self.assertEqual(manifest["programs"], 128)
            self.assertEqual(len(manifest["bank0_programs"]), 128)
            self.assertEqual(manifest["wave2"]["status"], "NO_DUMP")
            self.assertEqual(manifest["wave2"]["capacity_bytes"], 0x80000)
            self.assertIn("IC21", readme)
            self.assertIn("NO_DUMP", readme)
            self.assertEqual(manifest["firmware_sha1"], builder.sha1(b"firmware-fixture"))
            self.assertIn("\n", readme)
            self.assertNotIn("\\n", readme)

    def test_dsp_preview_is_opt_in_and_manifested(self):
        import tempfile
        import zipfile
        from unittest.mock import patch
        wave = b"MU50 test wave"
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            input_zip = root / "reference.zip"
            output = root / "bundle"
            with zipfile.ZipFile(input_zip, "w") as archive:
                archive.writestr("xr174c0.ic7", b"firmware-fixture")
                archive.writestr("xq057c0.ic18", wave[:7])
                archive.writestr("xq058c0.ic19", wave[7:])
            fake_voices = [{"name": f"VOICE {i:03d}", "elements": []}
                           for i in range(128)]
            with (
                patch.object(builder, "WAVE_SIZE", len(wave)),
                patch.object(builder, "WAVE_CRC", builder.crc32(wave)),
                patch.object(builder, "WAVE_SHA1", builder.sha1(wave)),
                patch.object(builder, "normalize_rom", return_value=b"normalized firmware"),
                patch.object(builder, "parse_voice_tables", return_value=(fake_voices, list(range(128)))),
                patch.object(builder, "parse_samples", return_value=([], [])),
                patch.object(builder, "performance_bank", return_value=bytes(128 * 317)),
            ):
                manifest = builder.build(input_zip, output, dsp_preview="hall_chorus", dsp_preview_mix=24)
            runtime = (output / "runtime.ini").read_text(encoding="utf-8")
            bundle = json.loads((output / "bundle-manifest.json").read_text(encoding="utf-8"))
            self.assertIn("dsp_preview=hall_chorus\n", runtime)
            self.assertIn("dsp_preview_mix=24\n", runtime)
            self.assertIn("dsp_preview_provenance=software_preview_post_swp00_not_native_meg\n", runtime)
            self.assertEqual(bundle["dsp_preview"]["preset"], "hall_chorus")
            self.assertEqual(bundle["dsp_preview"]["wet_percent"], 24)
            self.assertEqual(manifest["dsp_preview"]["preset"], "hall_chorus")

    def test_invalid_firmware_fingerprint_is_refused(self):
        with self.assertRaises(builder.BundleError):
            builder.normalize_rom(bytes(builder.ROM_SIZE))

if __name__=="__main__":
    unittest.main()
