from __future__ import annotations
import importlib.util
import json
import pathlib
import tempfile
import unittest

SCRIPT = pathlib.Path(__file__).with_name("build_qs300_reference_bundle.py")
SPEC = importlib.util.spec_from_file_location("build_qs300_reference_bundle", SCRIPT)
assert SPEC and SPEC.loader
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


def element(*, wave=37, address_offset=4, key=(0, 127), velocity=(1, 127)):
    return {
        "element": 1, "wave_number": wave,
        "key_low": key[0], "key_high": key[1],
        "velocity_low": velocity[0], "velocity_high": velocity[1],
        "note_shift_raw": 64, "detune_raw": 64,
        "address_offset_raw": address_offset,
    }


def minimal_catalog():
    return {
        "schema": "qs300_voice_catalog_v1",
        "summary": {"active_element_count": 1, "wave_number_count": 1},
        "voices": [{"name": "GrandTest", "elements": [element()]}],
    }


def minimal_sample_report():
    return {
        "summary": {"descriptor_count": 1, "invalid_span_count": 0},
        "descriptors": [{
            "descriptor_index": 0, "wave_number": 37,
            "data_address": 100, "encoded_byte_length": 32,
            "loop_anchor_address": 110, "pre_loop_samples": 10,
            "loop_samples": 20, "format_name": "pcm8",
            "format_code": 2, "attack_samples": 10,
            "format_control": 0x80, "root_key": 60,
            "fine_tune_cents": 0, "key_low": 0, "key_high": 127,
            "sample_id": "qs300-sample-0000",
        }],
        "wave_groups_by_number": {"37": [0]},
    }


class Qs300ReferenceBundleTest(unittest.TestCase):
    def test_program_selection_audition_midi_contains_bank_pc_and_note_events(self):
        midi = MODULE.build_program_selection_audition_midi()
        self.assertEqual(midi[:4], b"MThd")
        self.assertEqual(int.from_bytes(midi[4:8], "big"), 6)
        self.assertEqual(int.from_bytes(midi[8:10], "big"), 0)
        self.assertEqual(int.from_bytes(midi[10:12], "big"), 1)
        self.assertEqual(int.from_bytes(midi[12:14], "big"), 480)
        track_length = int.from_bytes(midi[18:22], "big")
        self.assertEqual(len(midi), 22 + track_length)
        track = midi[22:]
        self.assertEqual(track[:3], b"\\x00\\xFF\\x51")
        self.assertTrue(track.endswith(b"\\xFF\\x2F\\x00"))
        self.assertEqual(track.count(b"\\xB0\\x00"), 5)
        self.assertEqual(track.count(b"\\xC0"), 5)
        self.assertEqual(track.count(b"\\x90"), 15)
        self.assertEqual(track.count(b"\\x80"), 15)

    def test_transport_performance_record_is_317_bytes(self):
        record = MODULE.make_performance_record("GrandTest", 0, 0)
        self.assertEqual(len(record), 317)
        self.assertEqual(record[0], 0xF0)
        self.assertEqual(record[-1], 0xF7)
        self.assertEqual(record[9:17], b"GrandTes")

    def test_bank_and_program_selectors_use_private_experimental_namespace(self):
        record = MODULE.make_performance_record("GrandTest", 3, 4)
        first_layer_start = 57 + 32 + 20
        self.assertEqual(record[first_layer_start + 9 + 0], 127)  # Private MSB
        self.assertEqual(record[first_layer_start + 9 + 1], 3)    # RuntimeBundle bank LSB
        self.assertEqual(record[first_layer_start + 9 + 2], 4)    # Program slot
        self.assertEqual(record[first_layer_start + 9 + 22], 1)   # Receives notes

    def test_all_generated_qs300_layers_cover_full_midi_note_range(self):
        # Check every bank number and MIDI program position because the old
        # 0x40 default accidentally made the audition bank respond only to 64.
        for bank_lsb in range(9):
            for program_slot in range(128):
                record = MODULE.make_performance_record(
                    "Voice", bank_lsb, program_slot, active=True
                )
                for layer in range(4):
                    packet_start = 57 + 32 + 20 + layer * 52
                    self.assertEqual(record[packet_start + 9 + 0], 127)
                    self.assertEqual(record[packet_start + 9 + 11], 0)
                    self.assertEqual(record[packet_start + 9 + 12], 0x7F)

    def test_unavailable_tail_slot_uses_unmapped_active_sentinel(self):
        record = MODULE.make_performance_record("Empty", 8, 127, active=False)
        first_layer_start = 57 + 32 + 20
        self.assertEqual(record[first_layer_start + 9 + 0], 127)
        self.assertEqual(record[first_layer_start + 9 + 1], 127)
        self.assertEqual(record[first_layer_start + 9 + 2], 127)
        self.assertEqual(record[first_layer_start + 9 + 22], 1)
        for layer in range(1, 4):
            packet_start = first_layer_start + layer * 52
            self.assertEqual(record[packet_start + 9 + 22], 0)

    def test_address_offset_adjusts_preloop_not_sample_address(self):
        samples, voices, summary = MODULE.build_voice_and_sample_maps(
            minimal_catalog(), minimal_sample_report(), 0x400000
        )
        sample_row = next(line for line in samples.splitlines()
                          if line and not line.startswith("#"))
        fields = sample_row.split("|")
        self.assertEqual(fields[0], "qs300-sample-0000-ao0004")
        self.assertEqual(int(fields[2], 0), 104)  # anchor 110 - six pre-loop samples
        self.assertEqual(int(fields[4], 0), 110)  # loop anchor remains unchanged
        self.assertEqual(int(fields[5]), 6)       # 10 descriptor samples - Address Offset 4
        self.assertEqual(summary["zone_count"], 1)
        voice_row = next(line for line in voices.splitlines()
                         if line and not line.startswith("#"))
        self.assertEqual(len(voice_row.split("|")), 33)
        self.assertEqual(voice_row.split("|")[1], "127")  # Private experimental MSB

    def test_missing_wave_group_fails_closed(self):
        catalog = minimal_catalog()
        report = minimal_sample_report()
        report["wave_groups_by_number"] = {}
        with self.assertRaisesRegex(MODULE.BundleBuildError, "no Wave Number group"):
            MODULE.build_voice_and_sample_maps(catalog, report, 0x400000)

    def test_missing_key_zone_fails_closed(self):
        catalog = minimal_catalog()
        catalog["voices"][0]["elements"][0]["key_low"] = 120
        report = minimal_sample_report()
        report["descriptors"][0]["key_high"] = 119
        with self.assertRaisesRegex(MODULE.BundleBuildError, "no descriptor/key-zone overlap"):
            MODULE.build_voice_and_sample_maps(catalog, report, 0x400000)

    def test_bundle_builder_defaults_to_dry_wave_rom_audition_and_installs(self):
        from unittest.mock import patch
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            output = root / "bundle"
            rom = bytes(0x400000)
            sample_report = minimal_sample_report()
            directory = {"wave_groups": [{"wave_number": 37, "descriptors": [
                {"descriptor_index": 0}
            ]}]}
            with (
                patch.object(MODULE, "load_wave_rom_pair",
                             return_value=(rom, {
                                 "crc32": "00000000",
                                 "layout_id": "qs300_eos_b900",
                                 "members": ["xq057c0.ic10", "xq058c0.ic11"],
                             })),
                patch.object(MODULE, "build_sample_map",
                             return_value=("# sample map fixture\n", sample_report)),
            ):
                result = MODULE.build_bundle(
                    minimal_catalog(), directory, root / "not-read.zip", output
                )
            runtime = (output / "runtime.ini").read_text(encoding="utf-8")
            self.assertNotIn("dsp_preview=", runtime)
            self.assertIn("wave_rom_2=NO_DUMP\n", runtime)
            self.assertIn("wave_rom_2_crc32=NO_DUMP\n", runtime)
            self.assertFalse((output / "wave2-not-dumped-placeholder.bin").exists())
            self.assertEqual(result["dsp_preview"]["preset"], "off")
            self.assertEqual(result["mame_wave_rom_source"]["layout_id"], "qs300_eos_b900")
            self.assertFalse(result["unused_wave2"]["placeholder_file_written"])
            installer = output / "Install-QS300-Wave-ROM1-Reference.command"
            self.assertTrue(installer.is_file())
            self.assertTrue(installer.stat().st_mode & 0o100)
            self.assertTrue(installer.read_text(encoding="utf-8").startswith("#!/bin/bash\n"))

    def test_bundle_builder_allows_explicit_dsp_preview(self):
        from unittest.mock import patch
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            output = root / "bundle"
            rom = bytes(0x400000)
            sample_report = minimal_sample_report()
            directory = {"wave_groups": [{"wave_number": 37, "descriptors": [
                {"descriptor_index": 0}
            ]}]}
            with (
                patch.object(MODULE, "load_wave_rom_pair",
                             return_value=(rom, {
                                 "crc32": "00000000",
                                 "layout_id": "qs300_eos_b900",
                                 "members": ["xq057c0.ic10", "xq058c0.ic11"],
                             })),
                patch.object(MODULE, "build_sample_map",
                             return_value=("# sample map fixture\n", sample_report)),
            ):
                result = MODULE.build_bundle(
                    minimal_catalog(), directory, root / "not-read.zip", output,
                    dsp_preview="hall_chorus", dsp_preview_mix=24
                )
            runtime = (output / "runtime.ini").read_text(encoding="utf-8")
            self.assertIn("dsp_preview=hall_chorus\n", runtime)
            self.assertIn("dsp_preview_mix=24\n", runtime)
            self.assertEqual(result["dsp_preview"]["preset"], "hall_chorus")
            self.assertEqual(result["dsp_preview"]["wet_percent"], 24)

    def test_full_mame_rom_set_audit_binds_wave_and_subcpu_sources(self):
        import hashlib
        from unittest.mock import patch
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            output = root / "bundle"
            rom = bytes(0x400000)
            wave_crc = f"{__import__('zlib').crc32(rom) & 0xFFFFFFFF:08X}"
            wave_sha1 = hashlib.sha1(rom).hexdigest()
            wave_sha256 = hashlib.sha256(rom).hexdigest()
            directory = {
                "source_rom": {
                    "raw": {"crc32": "FF0ED0F9",
                            "sha1": "be80b5e7c701db708e435c2c825d562cf20a284e"},
                    "normalized_sha256": "3db13b212eb1dc412343ed350a4fdec7af0c5661b7ef000bddff6c3feb7753bf",
                },
                "wave_groups": [{"wave_number": 37, "descriptors": [
                    {"descriptor_index": 0}
                ]}],
            }
            audit = {
                "status": "all MAME QS300 ROM members verified",
                "regions": {
                    "maincpu": {"image_fingerprint": {"sha1": "main"}},
                    "subcpu": {
                        "image_fingerprint": {"sha256": directory["source_rom"]["normalized_sha256"]},
                        "loads": [{"raw_fingerprint": directory["source_rom"]["raw"]}],
                    },
                    "swp00": {"image_fingerprint": {
                        "crc32": wave_crc, "sha1": wave_sha1, "sha256": wave_sha256,
                    }},
                    "lcd_cgrom": {"image_fingerprint": {"sha1": "lcd"}},
                },
                "pitch_curve": {
                    "status": "verified QS300 cents-to-mantissa pitch curve",
                    "normalized_rom_address": "0x2D99A",
                    "entry_count": 1201,
                    "first_word": "0x0800",
                    "last_word": "0x0400",
                    "unique_word_count": 999,
                    "sha256": "827a7952c5ae7f22cdcd0c6e2c8ee6be13ad1ca68014796f257d8d1a4a60cac8",
                    "verified_all_entries": True,
                },
                "meg_register_index_tables": {
                    "status": "static QS300 SubCPU MEG index-table extraction",
                    "runtime_values_extracted": False,
                },
                "meg_effect_parameter_maps": {
                    "status": "QS300 static effect-parameter map extraction",
                    "runtime_values_extracted": False,
                    "complete_meg_image_extracted": False,
                },
            }
            with (
                patch.object(MODULE, "load_wave_rom_pair",
                             return_value=(rom, {
                                 "crc32": wave_crc, "sha1": wave_sha1,
                                 "layout_id": "qs300_eos_b900",
                                 "members": ["xq057c0.ic10", "xq058c0.ic11"],
                             })),
                patch.object(MODULE, "build_sample_map",
                             return_value=("# sample map fixture\\n", minimal_sample_report())),
                patch.object(MODULE, "audit_qs300_rom_set", return_value=audit) as audit_mock,
            ):
                result = MODULE.build_bundle(
                    minimal_catalog(), directory, root / "qs300.zip", output,
                    qs300_rom_set=root / "qs300.zip",
                )
            audit_mock.assert_called_once_with(root / "qs300.zip")
            self.assertEqual(
                result["mame_qs300_rom_set_audit"]["regions"]["subcpu"]["image_fingerprint"]["sha256"],
                directory["source_rom"]["normalized_sha256"],
            )
            self.assertTrue((output / "qs300-romset-audit.json").is_file())
            bank_map = json.loads((output / "performance-bank-map.json").read_text())
            range_audit = json.loads((output / "performance-note-range-audit.json").read_text())
            validation = json.loads((output / "validation-report.json").read_text())
            self.assertEqual(bank_map["summary"]["performance_slots"], 128)
            self.assertEqual(bank_map["summary"]["playable_slots"], 1)
            self.assertEqual(bank_map["summary"]["unavailable_slots"], 127)
            self.assertEqual(bank_map["transport_bank_msb"], 127)
            self.assertEqual(range_audit["key_limit_low"], 0)
            self.assertEqual(range_audit["key_limit_high"], 127)
            self.assertEqual(validation["playable_performance_slots"], 1)
            self.assertEqual(validation["unavailable_performance_slots"], 127)
            self.assertTrue((output / "runtime-bundle-validation.json").is_file())
            self.assertTrue((output / "pitch-curve-audit.json").is_file())
            self.assertTrue((output / "qs300-meg-rom-table-audit.json").is_file())
            self.assertTrue((output / "QS300-RuntimeBundle-Program-Selection-Audition.mid").is_file())
            self.assertTrue((output / "Install-QS300-Experimental-RuntimeBundle.command").is_file())
            self.assertEqual((output / "Install-QS300-Experimental-RuntimeBundle.command").is_file(), True)
            self.assertFalse((output / "wave2.bin").exists())
            self.assertEqual(result["qs300_pitch_curve"]["entry_count"], 1201)
            self.assertTrue(result["qs300_pitch_curve"]["verified_all_entries"])
            self.assertFalse(result["qs300_meg_register_index_tables"]["runtime_values_extracted"])
            self.assertFalse(result["qs300_meg_effect_parameter_maps"]["complete_meg_image_extracted"])

    def test_full_mame_rom_set_rejects_awm2_metadata_from_other_subcpu(self):
        from unittest.mock import patch
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            rom = bytes(0x400000)
            directory = {
                "source_rom": {
                    "raw": {"crc32": "00000000", "sha1": "0" * 40},
                    "normalized_sha256": "0" * 64,
                },
                "wave_groups": [{"wave_number": 37, "descriptors": [
                    {"descriptor_index": 0}
                ]}],
            }
            audit = {
                "regions": {
                    "subcpu": {
                        "image_fingerprint": {"sha256": "1" * 64},
                        "loads": [{"raw_fingerprint": {
                            "crc32": "FF0ED0F9",
                            "sha1": "be80b5e7c701db708e435c2c825d562cf20a284e",
                        }}],
                    },
                    "swp00": {"image_fingerprint": {"crc32": "0", "sha1": "0"}},
                },
                "pitch_curve": {"verified_all_entries": True},
            }
            with (
                patch.object(MODULE, "load_wave_rom_pair",
                             return_value=(rom, {"crc32": "0", "sha1": "0"})),
                patch.object(MODULE, "audit_qs300_rom_set", return_value=audit),
            ):
                with self.assertRaisesRegex(
                    MODULE.BundleBuildError, "AWM2 directory was not extracted from the SubCPU ROM"
                ):
                    MODULE.build_bundle(
                        minimal_catalog(), directory, root / "qs300.zip", root / "out",
                        qs300_rom_set=root / "qs300.zip",
                    )

    def test_bundle_build_requires_full_source_rom_pair(self):
        with tempfile.TemporaryDirectory() as temp:
            output = pathlib.Path(temp) / "out"
            with self.assertRaises(Exception):
                MODULE.build_bundle(
                    minimal_catalog(), {"wave_groups": []},
                    pathlib.Path(temp) / "missing.zip", output
                )


if __name__ == "__main__":
    unittest.main()
