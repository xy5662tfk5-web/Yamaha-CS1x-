from __future__ import annotations

import json
import pathlib
import subprocess
import sys
import tempfile
import unittest
import zipfile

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
    DRUM_BANK_OFFSET,
    DRUM_VOICE_OFFSET,
    DRUM_VOICE_COUNT,
    DRUM_KIT_OFFSET,
    DRUM_KIT_COUNT,
    SFX_VOICE_REFERENCE_OFFSET,
    parse_normal_voice_records,
    parse_program_banks,
    parse_bank_lists,
    parse_drum_voice_record,
    parse_drum_bank_selectors,
    parse_drum_kit_records,
    parse_sfx_voice_references,
    parse_sample_descriptor,
    analyze_sample_set_reference_words,
    parse_firmware,
    word_swap_16,
    read_mu10_firmware_input,
    read_mu10_wave_rom1_input,
    annotate_sample_candidates_with_wave_rom,
    MU10_WAVE_ROM_BYTES,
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


    def test_sample_set_reference_analysis_keeps_index_and_offset_hypotheses_separate(self) -> None:
        records = [
            {"raw_reference_word": 0},
            {"raw_reference_word": 16},
            {"raw_reference_word": 32},
            {"raw_reference_word": 1140},
            {"raw_reference_word": 16},
            {"raw_reference_word": 0xFFFF},
            {"raw_reference_word": 12},
        ]
        analysis = analyze_sample_set_reference_words(records)
        self.assertEqual(analysis["entry_count"], 7)
        self.assertEqual(analysis["unique_raw_word_count"], 6)
        self.assertEqual(analysis["duplicate_entry_count"], 1)
        self.assertEqual(analysis["zero_value_count"], 1)
        self.assertEqual(analysis["top_16_raw_word_frequencies"][0],
                         {"raw_reference_word": 16, "count": 2})
        self.assertEqual(analysis["descriptor_ordinal_candidate_count"], 6)
        self.assertEqual(analysis["descriptor_byte_offset_candidate_count"], 4)
        self.assertEqual(analysis["first_32_descriptor_ordinal_candidates"],
                         [0, 16, 32, 1140, 16, None, 12])
        self.assertEqual(analysis["first_32_descriptor_byte_offset_candidates"],
                         [0, 16, 32, None, 16, None, None])
        self.assertEqual(analysis["interpretation"], "not_directly_verified_for_mu10")
        self.assertEqual(
            analysis["most_supported_cross_model_hypothesis"],
            "relative_byte_offset_to_16_byte_sample_descriptor_table",
        )
        self.assertIn("not yet a direct MU10", analysis["cross_model_evidence"])
        self.assertIn("before assigning", analysis["note"])


    def test_reads_mu10_system_rom_from_zip_without_extracting(self) -> None:
        firmware = bytes([0x5A]) * MU10_FIRMWARE_BYTES
        with tempfile.TemporaryDirectory() as temp_dir:
            root = pathlib.Path(temp_dir)
            raw_path = root / "xs289a0.ic07"
            raw_path.write_bytes(firmware)
            self.assertEqual(read_mu10_firmware_input(raw_path), firmware)

            archive_path = root / "mu10.zip"
            with zipfile.ZipFile(archive_path, "w", compression=zipfile.ZIP_DEFLATED) as archive:
                archive.writestr("xr709a0.ic11", b"wave-rom-placeholder")
                archive.writestr("nested/xs289a0.ic07", firmware)
            self.assertEqual(read_mu10_firmware_input(archive_path), firmware)
            self.assertEqual({p.name for p in root.iterdir()},
                             {"xs289a0.ic07", "mu10.zip"})

    def test_mu10_zip_reader_rejects_missing_duplicate_or_wrong_sized_member(self) -> None:
        with tempfile.TemporaryDirectory() as temp_dir:
            root = pathlib.Path(temp_dir)
            missing = root / "missing.zip"
            with zipfile.ZipFile(missing, "w") as archive:
                archive.writestr("xr709a0.ic11", b"not the MU10 system ROM")
            with self.assertRaisesRegex(ValueError, "found 0"):
                read_mu10_firmware_input(missing)

            duplicate = root / "duplicate.zip"
            with zipfile.ZipFile(duplicate, "w") as archive:
                archive.writestr("xs289a0.ic07", bytes(MU10_FIRMWARE_BYTES))
                archive.writestr("folder/xs289a0.ic07", bytes(MU10_FIRMWARE_BYTES))
            with self.assertRaisesRegex(ValueError, "found 2"):
                read_mu10_firmware_input(duplicate)

            wrong_size = root / "wrong-size.zip"
            with zipfile.ZipFile(wrong_size, "w") as archive:
                archive.writestr("xs289a0.ic07", b"bad")
            with self.assertRaisesRegex(ValueError, "must be exactly"):
                read_mu10_firmware_input(wrong_size)

            not_zip = root / "not-zip.zip"
            not_zip.write_bytes(b"not an archive")
            with self.assertRaisesRegex(ValueError, "invalid MAME ZIP archive"):
                read_mu10_firmware_input(not_zip)


    def test_reads_wave_rom1_from_local_mame_zip(self) -> None:
        wave_rom = bytes(range(256)) * (MU10_WAVE_ROM_BYTES // 256)
        with tempfile.TemporaryDirectory() as temp_dir:
            root = pathlib.Path(temp_dir)
            raw_path = root / "wave1.bin"
            raw_path.write_bytes(wave_rom)
            self.assertEqual(read_mu10_wave_rom1_input(raw_path), wave_rom)

            archive_path = root / "mu10.zip"
            with zipfile.ZipFile(archive_path, "w", compression=zipfile.ZIP_DEFLATED) as archive:
                archive.writestr("xs289a0.ic07", b"firmware-member-not-used")
                archive.writestr("xr709a0.ic11", wave_rom)
            self.assertEqual(read_mu10_wave_rom1_input(archive_path), wave_rom)

    def test_wave_rom_annotation_hashes_melodic_and_drum_candidate_spans(self) -> None:
        wave_rom = bytes(range(256)) * (MU10_WAVE_ROM_BYTES // 256)
        report = {
            "swp00_sample_candidate_records": [
                {
                    "id": "MU10_SAMPLE_0001",
                    "candidate_status": "candidate_only",
                    "data_address": 0x100,
                    "encoded_byte_length": 8,
                },
                {
                    "id": "MU10_SAMPLE_0002",
                    "candidate_status": "address_underflow",
                    "data_address": None,
                    "encoded_byte_length": None,
                },
            ],
            "swp00_embedded_drum_sample_candidate_records": [
                {
                    "id": "MU10_DRUM_SAMPLE_0003",
                    "candidate_status": "candidate_only",
                    "data_address": 0x200,
                    "encoded_byte_length": 4,
                }
            ],
            "statistics": {},
        }
        annotate_sample_candidates_with_wave_rom(report, wave_rom)
        melodic = report["swp00_sample_candidate_records"][0]["wave_rom_slice"]
        drum = report["swp00_embedded_drum_sample_candidate_records"][0]["wave_rom_slice"]
        self.assertEqual(melodic["status"], "read")
        self.assertEqual(melodic["start_byte"], 0x100)
        self.assertEqual(melodic["digest"]["size_bytes"], 8)
        self.assertEqual(melodic["distinct_byte_values"], 8)
        self.assertFalse(melodic["all_zero"])
        self.assertFalse(melodic["all_ff"])
        self.assertEqual(drum["status"], "read")
        self.assertEqual(drum["digest"]["size_bytes"], 4)
        self.assertEqual(report["swp00_sample_candidate_records"][1]["wave_rom_slice"]["status"],
                         "candidate_not_ready")
        self.assertEqual(report["statistics"]["wave_rom1_melodic_slices_read"], 1)
        self.assertEqual(report["statistics"]["wave_rom1_drum_slices_read"], 1)
        self.assertEqual(report["statistics"]["wave_rom1_candidate_spans_not_ready"], 1)
        self.assertFalse(report["wave_rom1_reference"]["mame_reference"]["matches_crc32"])

    def test_wave_rom_annotation_rejects_wrong_physical_capacity(self) -> None:
        with self.assertRaisesRegex(ValueError, "must be exactly"):
            annotate_sample_candidates_with_wave_rom({}, b"too short")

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



    def test_all_swp00_dpcm_smoothing_modes_are_decoded(self) -> None:
        expected = ("7/8", "3/4", "1/2", "0")
        for mode, smoothing in enumerate(expected):
            record = bytearray(16)
            record[12] = 0xC0 | mode
            parsed = parse_sample_descriptor(bytes(record), mode)
            self.assertEqual(parsed["sample_format_code"], 3)
            self.assertEqual(parsed["mutable_dpcm_offset_code"], mode)
            self.assertEqual(parsed["swp00_dpcm_smoothing_mode"], mode)
            self.assertEqual(parsed["swp00_dpcm_smoothing"], smoothing)
            self.assertIsNone(parsed["loop_fraction_6bit"])

    def test_melodic_dpcm_keeps_mutable_offset_and_swp00_mode_separate(self) -> None:
        record = bytearray(16)
        record[12] = 0xC1  # DPCM, scale 0, low mode/offset bits 1
        parsed = parse_sample_descriptor(bytes(record), 0)
        self.assertEqual(parsed["sample_format"], "dpcm")
        self.assertEqual(parsed["dpcm_scale_code"], 0)
        self.assertEqual(parsed["mutable_dpcm_offset_code"], 1)
        self.assertEqual(parsed["dpcm_offset_code"], 1)  # legacy alias
        self.assertEqual(parsed["swp00_dpcm_smoothing_mode"], 1)
        self.assertEqual(parsed["swp00_dpcm_smoothing"], "3/4")
        self.assertIsNone(parsed["loop_fraction_6bit"])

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

        # Voice record 1 has a name and is referenced by one SFX table entry.
        second_voice = NORMAL_VOICE_OFFSET + 90
        normalized[second_voice + 2:second_voice + 10] = b"ALIAS   "
        sfx_ref = SFX_VOICE_REFERENCE_OFFSET + 3 * 4
        normalized[sfx_ref:sfx_ref + 4] = second_voice.to_bytes(4, "big")
        drum_voice_offset = DRUM_VOICE_OFFSET + 7 * 30
        normalized[drum_voice_offset + 16:drum_voice_offset + 18] = (3).to_bytes(2, "big")
        embedded_drum_offset = DRUM_VOICE_OFFSET + 8 * 30
        normalized[embedded_drum_offset + 16:embedded_drum_offset + 18] = (0xFFFF).to_bytes(2, "big")
        normalized[embedded_drum_offset + 19:embedded_drum_offset + 21] = (5).to_bytes(2, "big")
        normalized[embedded_drum_offset + 22:embedded_drum_offset + 24] = (9).to_bytes(2, "big")
        normalized[embedded_drum_offset + 24:embedded_drum_offset + 27] = bytes([0x00, 0x10, 0x00])
        normalized[embedded_drum_offset + 27] = 0x80  # embedded 8-bit PCM

        raw = word_swap_16(bytes(normalized))
        report = parse_firmware(raw)
        self.assertEqual(len(report["normal_voice_records"]), NORMAL_VOICE_COUNT)
        self.assertEqual(len(report["program_bank_records"]), 71)
        self.assertEqual(len(report["bank_list_records"]), 3)
        voice = report["normal_voice_records"][0]
        self.assertEqual(voice["name"], "CS1XREF")
        self.assertEqual(voice["elements"][0]["wave_id"], 3)
        self.assertEqual(voice["elements"][0]["sample_set_reference_word"], 12)
        self.assertEqual(report["sample_set_reference_records"][3]["raw_reference_word_hex"], "0x000C")
        self.assertEqual(
            report["sample_set_reference_analysis"]["interpretation"],
            "not_directly_verified_for_mu10",
        )
        self.assertEqual(
            report["sample_set_reference_records"][3][
                "descriptor_index_from_16byte_offset_candidate"
            ],
            None,
        )
        self.assertEqual(
            report["sample_set_reference_records"][3]["descriptor_ordinal_candidate"],
            12,
        )
        self.assertEqual(report["sample_set_reference_analysis"]["entry_count"], SAMPLE_SET_REFERENCE_COUNT)
        resolved = report["bank_list_records"][1]["programs"][10]
        self.assertEqual(resolved["voice_record_index"], 0)
        self.assertEqual(report["sfx_voice_reference_records"][3]["normal_voice_name"], "ALIAS")
        self.assertEqual(report["drum_voice_records"][7]["resolved_sfx_normal_voice_record_index"], 1)
        self.assertEqual(report["drum_voice_records"][7]["resolved_sfx_normal_voice_name"], "ALIAS")
        self.assertEqual(len(report["swp00_embedded_drum_sample_candidate_records"]), 1)
        drum_candidate = report["swp00_embedded_drum_sample_candidate_records"][0]
        self.assertEqual(drum_candidate["id"], "MU10_DRUM_SAMPLE_0008")
        self.assertEqual(drum_candidate["loop_anchor_address_width_bits"], 22)
        self.assertEqual(drum_candidate["loop_anchor_address"], 0x1000)
        self.assertEqual(drum_candidate["candidate_status"], "candidate_only")
        self.assertEqual(resolved["voice_name"], "CS1XREF")
        self.assertEqual(resolved["voice_firmware_offset"], NORMAL_VOICE_OFFSET)

        self.assertEqual(report["statistics"]["normal_voice_records"], NORMAL_VOICE_COUNT)
        self.assertEqual(report["statistics"]["normal_voice_elements"], NORMAL_VOICE_COUNT)
        self.assertEqual(len(report["swp00_sample_candidate_records"]), SAMPLE_DESCRIPTOR_COUNT)
        self.assertEqual(report["swp00_sample_candidate_records"][0]["source_model"], "Yamaha MU10")
        self.assertEqual(report["swp00_sample_candidate_records"][0]["evidence"], "Hypothesis")
        self.assertIsNone(report["swp00_sample_candidate_records"][0]["target_model"])
        self.assertGreater(report["statistics"]["normal_voice_program_links_resolved"], 0)
        self.assertEqual(report["statistics"]["voice_element_wave_ids_outside_sample_set"], 0)

    def test_drum_voice_embedded_sample_and_sfx_reference_layout(self) -> None:
        record = bytearray(30)
        record[0] = 60
        record[1] = 70
        record[2] = 96
        record[3] = 5
        record[4] = 64
        record[8] = 1
        record[9] = 1
        record[10] = 1
        record[16:18] = (0xFFFF).to_bytes(2, "big")
        record[18] = 68
        record[19:21] = (0x0123).to_bytes(2, "big")
        record[22:24] = (0x0456).to_bytes(2, "big")
        record[24:27] = bytes([0x92, 0x34, 0x56])
        record[27] = 0xD2  # DPCM, scale code 4, offset code 2
        record[28] = 0xFE
        record[29] = 0x03

        parsed = parse_drum_voice_record(bytes(record), 7)
        self.assertEqual(parsed["drum_voice_index"], 7)
        self.assertEqual(parsed["pitch_coarse_note"], 60)
        self.assertEqual(parsed["pitch_fine_cents"], 6)
        self.assertEqual(parsed["alternate_group"], 5)
        self.assertTrue(parsed["uses_embedded_drum_sample"])
        self.assertIsNone(parsed["sfx_voice_reference_index"])
        sample = parsed["embedded_sample"]
        self.assertEqual(sample["attack_length_samples"], 0x0123)
        self.assertEqual(sample["loop_length_samples"], 0x0456)
        self.assertEqual(sample["loop_point_address_raw_24bit"], 0x923456)
        self.assertEqual(sample["loop_point_address_22bit"], 0x123456)
        self.assertEqual(sample["sample_format"], "dpcm")
        self.assertIsNone(sample["loop_fraction_6bit"])
        self.assertEqual(sample["dpcm_scale_code"], 4)
        self.assertEqual(sample["mutable_dpcm_offset_code"], 2)
        self.assertEqual(sample["dpcm_offset_code"], 2)  # legacy alias
        self.assertEqual(sample["swp00_dpcm_smoothing_mode"], 2)
        self.assertEqual(sample["swp00_dpcm_smoothing"], "1/2")
        self.assertEqual(sample["pitch_fine_signed"], -2)
        self.assertEqual(sample["pitch_coarse_signed"], 3)

        record[16:18] = (12).to_bytes(2, "big")
        sfx_parsed = parse_drum_voice_record(bytes(record), 8)
        self.assertFalse(sfx_parsed["uses_embedded_drum_sample"])
        self.assertEqual(sfx_parsed["sfx_voice_reference_index"], 12)
        self.assertIsNone(sfx_parsed["embedded_sample"])

    def test_drum_bank_program_and_kit_note_resolve_drum_voice(self) -> None:
        data = bytearray(DRUM_KIT_OFFSET + DRUM_KIT_COUNT * 128 * 2)
        program = 5
        xg_family = 1
        kit_index = 11
        voice_index = 7
        data[DRUM_BANK_OFFSET + xg_family * 128 + program] = kit_index
        kit_entry = DRUM_KIT_OFFSET + (kit_index * 128 + 60) * 2
        data[kit_entry:kit_entry + 2] = (voice_index * 30).to_bytes(2, "big")
        # An unaligned byte offset is retained but must not be promoted to
        # a resolved 30-byte drum-voice record index.
        unaligned_entry = DRUM_KIT_OFFSET + (kit_index * 128 + 61) * 2
        data[unaligned_entry:unaligned_entry + 2] = (31).to_bytes(2, "big")

        banks = parse_drum_bank_selectors(bytes(data))
        kits = parse_drum_kit_records(bytes(data))
        bank_entry = banks[xg_family]["programs"][program]
        note_entry = kits[kit_index]["notes"][60]
        self.assertEqual(banks[xg_family]["family"], "XG")
        self.assertEqual(bank_entry["drum_kit_index"], kit_index)
        self.assertEqual(bank_entry["drum_kit_name"], "XG Room Kit")
        self.assertEqual(note_entry["raw_drum_voice_offset"], voice_index * 30)
        self.assertEqual(note_entry["drum_voice_index_candidate"], voice_index)
        self.assertIsNone(parse_drum_kit_records(bytes(data))[kit_index]["notes"][61]["drum_voice_index_candidate"])

    def test_sfx_voice_reference_resolves_to_normal_voice_record(self) -> None:
        data = bytearray(SFX_VOICE_REFERENCE_OFFSET + 87 * 4)
        sfx_index = 3
        relative_voice_offset = 90
        absolute_voice_offset = NORMAL_VOICE_OFFSET + relative_voice_offset
        offset = SFX_VOICE_REFERENCE_OFFSET + sfx_index * 4
        data[offset:offset + 4] = absolute_voice_offset.to_bytes(4, "big")
        references = parse_sfx_voice_references(bytes(data), {relative_voice_offset: 1})
        result = references[sfx_index]
        self.assertEqual(result["raw_normal_voice_firmware_address"], absolute_voice_offset)
        self.assertEqual(result["normal_voice_table_relative_offset"], relative_voice_offset)
        self.assertEqual(result["normal_voice_record_index"], 1)

    def test_parse_firmware_outputs_mu10_only_scope_and_table_counts(self) -> None:
        firmware = bytearray(MU10_FIRMWARE_BYTES)
        report = parse_firmware(bytes(firmware), include_records=False)
        self.assertEqual(report["source_model"], "Yamaha MU10")
        self.assertIsNone(report["target_model"])
        self.assertIn("not asserted to be CS1x", report["applicability"])
        self.assertEqual(report["tables"]["sample_descriptors"]["count"], 1141)
        self.assertEqual(report["tables"]["sample_set_references"]["count"], 247)
        self.assertEqual(report["tables"]["drum_voices"]["count"], DRUM_VOICE_COUNT)
        self.assertEqual(report["tables"]["drum_kits"]["count"], DRUM_KIT_COUNT)
        self.assertEqual(report["tables"]["sfx_voice_references"]["count"], 87)
        self.assertEqual(report["sample_descriptor_records"], [])
        self.assertEqual(report["swp00_sample_candidate_records"], [])
        self.assertEqual(report["swp00_embedded_drum_sample_candidate_records"], [])
        self.assertEqual(report["statistics"]["swp00_sample_candidates_ready"], 1141)
        self.assertEqual(report["statistics"]["swp00_embedded_drum_sample_candidates"], 0)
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
            self.assertIn("Normal voices/elements:", completed.stdout)
            self.assertIn("Sample formats:", completed.stdout)
            self.assertEqual(firmware.read_bytes(), payload)


    def test_cli_reads_both_roms_from_one_mame_zip_and_summary_only(self) -> None:
        firmware = word_swap_16(bytes(MU10_FIRMWARE_BYTES))
        wave_rom = bytes(range(256)) * (MU10_WAVE_ROM_BYTES // 256)
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            archive_path = root / "mu10.zip"
            report_path = root / "mu10-report.json"
            with zipfile.ZipFile(archive_path, "w", compression=zipfile.ZIP_DEFLATED) as archive:
                archive.writestr("xs289a0.ic07", firmware)
                archive.writestr("xr709a0.ic11", wave_rom)

            completed = subprocess.run(
                [
                    sys.executable, "tools/mu10_reference_parser.py",
                    str(archive_path), "--wave-rom1", str(archive_path),
                    "--json-report", str(report_path), "--summary-only",
                ],
                check=False, capture_output=True, text=True,
            )
            self.assertEqual(completed.returncode, 0, completed.stderr + completed.stdout)
            report = json.loads(report_path.read_text(encoding="utf-8"))
            self.assertEqual(report["wave_rom1_reference"]["image_digest"]["size_bytes"],
                             MU10_WAVE_ROM_BYTES)
            self.assertEqual(report["statistics"]["wave_rom1_melodic_slices_read"],
                             SAMPLE_DESCRIPTOR_COUNT)
            self.assertEqual(report["statistics"]["wave_rom1_drum_slices_read"], 0)
            self.assertEqual(report["swp00_sample_candidate_records"], [])
            self.assertEqual(report["swp00_embedded_drum_sample_candidate_records"], [])
            self.assertIn("Wave ID -> sample descriptor mapping: unresolved",
                          completed.stdout)
            self.assertIn("MU10 Wave ROM 1 hash match: False", completed.stdout)
            self.assertEqual({entry.name for entry in root.iterdir()},
                             {"mu10.zip", "mu10-report.json"})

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
