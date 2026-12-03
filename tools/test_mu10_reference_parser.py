from __future__ import annotations

import json
import pathlib
import subprocess
import sys
import tempfile
import unittest

from tools.mu10_reference_parser import (
    MU10_FIRMWARE_BYTES,
    SAMPLE_DESCRIPTOR_OFFSET,
    SAMPLE_DESCRIPTOR_COUNT,
    SAMPLE_DESCRIPTOR_BYTES,
    SAMPLE_SET_REFERENCE_OFFSET,
    SAMPLE_SET_REFERENCE_COUNT,
    NORMAL_VOICE_OFFSET,
    NORMAL_VOICE_COUNT,
    PROGRAM_BANK_OFFSET,
    BANK_LIST_OFFSET,
    parse_normal_voice_records,
    parse_program_banks,
    parse_bank_lists,
    parse_sample_descriptor,
    parse_firmware,
    word_swap_16,
)


class Mu10ReferenceParserTests(unittest.TestCase):
    def test_word_swap_is_per_16_bit_word_and_involutive(self) -> None:
        source = bytes([0x12, 0x34, 0x56, 0x78])
        self.assertEqual(word_swap_16(source), bytes([0x34, 0x12, 0x78, 0x56]))
        self.assertEqual(word_swap_16(word_swap_16(source)), source)

    def test_word_swap_rejects_odd_byte_count(self) -> None:
        with self.assertRaises(ValueError):
            word_swap_16(b"abc")

    def test_sample_descriptor_big_endian_fields_and_signed_pitch(self) -> None:
        record = bytes([
            0x05, 0xFE, 0x7F, 0x00, 0x12, 0x34, 0x00, 0x01,
            0x02, 0x12, 0x34, 0x56, 0x52, 0xA5, 0x24, 0xFF
        ])
        parsed = parse_sample_descriptor(record, 7)
        self.assertEqual(parsed["index"], 7)
        self.assertEqual(parsed["attenuation"], 5)
        self.assertEqual(parsed["pitch_coarse_signed"], -2)
        self.assertEqual(parsed["pitch_fine_signed_cents"], 127)
        self.assertEqual(parsed["attack_length_samples"], 0x1234)
        self.assertEqual(parsed["loop_length_samples"], 0x0102)
        self.assertEqual(parsed["loop_point_address_24bit"], 0x123456)
        self.assertEqual(parsed["sample_format_code"], 1)
        self.assertEqual(parsed["sample_format"], "pcm12")
        self.assertEqual(parsed["format_fraction_or_dpcm_parameters"], 0x12)
        self.assertEqual(parsed["note_limit_low"], 0x24)
        self.assertTrue(parsed["note_limit_high_is_all_notes_sentinel"])
        self.assertTrue(parsed["loop_point_within_4mib_wave_region"])

    def test_parse_rejects_wrong_firmware_size(self) -> None:
        with self.assertRaisesRegex(ValueError, "exactly 0x80000 bytes"):
            parse_firmware(b"too short")

    def test_sample_table_boundaries_match_published_reference_layout(self) -> None:
        self.assertEqual(
            SAMPLE_DESCRIPTOR_OFFSET + SAMPLE_DESCRIPTOR_COUNT * SAMPLE_DESCRIPTOR_BYTES,
            SAMPLE_SET_REFERENCE_OFFSET,
        )
        self.assertEqual(
            SAMPLE_SET_REFERENCE_OFFSET + SAMPLE_SET_REFERENCE_COUNT * 2,
            0x4B3AE,
        )

    def test_format_code_mapping_is_explicit_and_keeps_raw_control(self) -> None:
        base = bytearray(16)
        for code, expected in ((0, "unknown"), (1, "pcm12"), (2, "pcm8"), (3, "dpcm")):
            base[12] = (code << 6) | 0x15
            parsed = parse_sample_descriptor(bytes(base), code)
            self.assertEqual(parsed["sample_format_code"], code)
            self.assertEqual(parsed["sample_format"], expected)
            self.assertEqual(parsed["format_fraction_or_dpcm_parameters"], 0x15)
            self.assertEqual(parsed["sample_control_raw"], (code << 6) | 0x15)

    def test_normal_voice_parser_handles_one_and_two_elements_and_zones(self) -> None:
        data = bytearray(512)
        first = 0x40
        data[first:first + 10] = bytes([100, 1]) + b"PIANO   "
        element = first + 10
        data[element:element + 80] = bytes(80)
        data[element] = 1  # Wave ID MSB
        data[element + 1] = 2  # Wave ID LSB => 130
        data[element + 2:element + 6] = bytes([36, 84, 10, 120])
        data[element + 15] = 68
        data[element + 16] = 60

        second = first + 10 + 80
        data[second:second + 10] = bytes([90, 3]) + b"DUAL    "
        data[second + 10:second + 10 + 160] = bytes(160)

        records, offset_map = parse_normal_voice_records(
            bytes(data), offset=first, count=2, next_table_offset=len(data)
        )
        self.assertEqual(len(records), 2)
        self.assertEqual(records[0]["name"], "PIANO")
        self.assertEqual(records[0]["element_count"], 1)
        self.assertEqual(records[0]["elements"][0]["wave_id"], 130)
        self.assertEqual(records[0]["elements"][0]["note_limit_low"], 36)
        self.assertEqual(records[0]["elements"][0]["note_limit_high"], 84)
        self.assertEqual(records[0]["elements"][0]["velocity_limit_low"], 10)
        self.assertEqual(records[0]["elements"][0]["velocity_limit_high"], 120)
        self.assertEqual(records[0]["elements"][0]["note_shift_semitones"], 4)
        self.assertEqual(records[0]["elements"][0]["detune_cents"], -4)
        self.assertEqual(records[1]["name"], "DUAL")
        self.assertEqual(records[1]["element_count"], 2)
        self.assertEqual(offset_map[0], 0)
        self.assertEqual(offset_map[second - first], 1)

    def test_program_bank_and_xg_bank_list_resolve_program_to_voice_offset(self) -> None:
        data = bytearray(0x43000)
        voice_table_offset = 0x100
        voice_offset = NORMAL_VOICE_OFFSET + voice_table_offset
        bank_index = 2
        program = 4
        bank_entry_offset = PROGRAM_BANK_OFFSET + (
            bank_index * 128 + program
        ) * 2
        data[bank_entry_offset:bank_entry_offset + 2] = (
            (voice_table_offset >> 1).to_bytes(2, "big")
        )
        data[BANK_LIST_OFFSET + 1 * 128 + program] = bank_index

        voices = [{"voice_index": 17, "firmware_offset": voice_offset, "name": "TEST"}]
        offset_map = {voice_table_offset: 17}
        program_banks = parse_program_banks(bytes(data), offset_map)
        families = parse_bank_lists(bytes(data), program_banks)
        result = families[1]["programs"][program]
        self.assertEqual(families[1]["family"], "XG")
        self.assertEqual(result["program_bank_index"], bank_index)
        self.assertEqual(result["voice_table_relative_offset"], voice_table_offset)
        self.assertEqual(result["voice_firmware_offset"], voice_offset)
        self.assertEqual(result["voice_record_index"], 17)

    def test_full_report_connects_program_voice_wave_id_and_sample_reference(self) -> None:
        normalized = bytearray(MU10_FIRMWARE_BYTES)
        voice_offset = NORMAL_VOICE_OFFSET
        normalized[voice_offset:voice_offset + 10] = bytes([96, 1]) + b"CS1XREF "
        element = voice_offset + 10
        normalized[element:element + 80] = bytes(80)
        normalized[element] = 0
        normalized[element + 1] = 3
        normalized[element + 2:element + 6] = bytes([24, 96, 1, 127])

        # XG program 10 -> program bank 0 -> first normal voice record.
        bank_entry = PROGRAM_BANK_OFFSET + 10 * 2
        normalized[bank_entry:bank_entry + 2] = (0).to_bytes(2, "big")
        normalized[BANK_LIST_OFFSET + 128 + 10] = 0

        # MU10 Wave ID 3 has a raw sample-set reference value of 12.
        sample_ref = SAMPLE_SET_REFERENCE_OFFSET + 3 * 2
        normalized[sample_ref:sample_ref + 2] = (12).to_bytes(2, "big")

        raw = word_swap_16(bytes(normalized))
        report = parse_firmware(raw)
        self.assertEqual(len(report["normal_voice_records"]), NORMAL_VOICE_COUNT)
        self.assertEqual(len(report["program_bank_records"]), 71)
        self.assertEqual(len(report["bank_list_records"]), 3)
        voice = report["normal_voice_records"][0]
        self.assertEqual(voice["name"], "CS1XREF")
        self.assertEqual(voice["elements"][0]["wave_id"], 3)
        self.assertEqual(voice["elements"][0]["sample_set_reference_word"], 12)
        resolved = report["bank_list_records"][1]["programs"][10]
        self.assertEqual(resolved["voice_record_index"], 0)
        self.assertEqual(resolved["voice_name"], "CS1XREF")
        self.assertEqual(resolved["voice_firmware_offset"], NORMAL_VOICE_OFFSET)

    def test_parse_firmware_outputs_mu10_only_scope_and_table_counts(self) -> None:
        firmware = bytearray(MU10_FIRMWARE_BYTES)
        report = parse_firmware(bytes(firmware), include_records=False)
        self.assertEqual(report["source_model"], "Yamaha MU10")
        self.assertIsNone(report["target_model"])
        self.assertIn("not asserted to be CS1x", report["applicability"])
        self.assertEqual(report["tables"]["sample_descriptors"]["count"], 1141)
        self.assertEqual(report["tables"]["sample_set_references"]["count"], 247)
        self.assertEqual(report["sample_descriptor_records"], [])
        self.assertEqual(report["sample_set_reference_records"], [])

    def test_cli_writes_json_without_modifying_source_firmware(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            firmware = root / "mu10-firmware.bin"
            report_path = root / "mu10-report.json"
            payload = word_swap_16(bytes(MU10_FIRMWARE_BYTES))
            firmware.write_bytes(payload)
            completed = subprocess.run(
                [sys.executable, "tools/mu10_reference_parser.py",
                 str(firmware), "--json-report", str(report_path), "--summary-only"],
                check=False, capture_output=True, text=True,
            )
            self.assertEqual(completed.returncode, 0, completed.stderr + completed.stdout)
            report = json.loads(report_path.read_text(encoding="utf-8"))
            self.assertEqual(report["raw_firmware"]["size_bytes"], MU10_FIRMWARE_BYTES)
            self.assertEqual(report["tables"]["sample_descriptors"]["count"], 1141)
            self.assertIn("MU10 (cross-model reference only)", completed.stdout)
            self.assertEqual(firmware.read_bytes(), payload)

    def test_cli_refuses_to_overwrite_source_firmware(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            firmware = pathlib.Path(directory) / "mu10-firmware.bin"
            payload = word_swap_16(bytes(MU10_FIRMWARE_BYTES))
            firmware.write_bytes(payload)
            completed = subprocess.run(
                [sys.executable, "tools/mu10_reference_parser.py",
                 str(firmware), "--json-report", str(firmware)],
                check=False, capture_output=True, text=True,
            )
            self.assertNotEqual(completed.returncode, 0)
            self.assertEqual(firmware.read_bytes(), payload)


if __name__ == "__main__":
    unittest.main()
