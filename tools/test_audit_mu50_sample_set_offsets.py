from __future__ import annotations

import pathlib
import tempfile
import unittest
import zipfile

from tools.audit_mu50_sample_set_offsets import (
    FIRMWARE_BYTES,
    NORMAL_VOICE_COUNT,
    NORMAL_VOICE_OFFSET,
    SAMPLE_DESCRIPTOR_BYTES,
    SAMPLE_DESCRIPTOR_COUNT,
    SAMPLE_DESCRIPTOR_OFFSET,
    SAMPLE_SET_COUNT,
    SAMPLE_SET_OFFSET,
    audit_firmware,
    audit_wave_rom_sample_spans,
    swp00_sample_window_relative_bytes,
    read_firmware_inputs,
    read_wave_rom_pair,
    word_swap_16,
    MU50_WAVE_ROM_MEMBER_BYTES,
    MU50_WAVE_ROM_BYTES,
)


def make_firmware(*, break_alignment: bool = False) -> bytes:
    normalized = bytearray(FIRMWARE_BYTES)

    # The 247 Sample Set words are relative byte offsets into the 16-byte
    # descriptor array. Wave ID 246 is the end-of-array sentinel.
    refs = [index * SAMPLE_DESCRIPTOR_BYTES for index in range(SAMPLE_SET_COUNT - 1)]
    refs.append(SAMPLE_DESCRIPTOR_COUNT * SAMPLE_DESCRIPTOR_BYTES)
    if break_alignment:
        refs[1] += 1

    for index, value in enumerate(refs):
        offset = SAMPLE_SET_OFFSET + index * 2
        normalized[offset:offset + 2] = value.to_bytes(2, "big")

    # All descriptors use a legal full-key range. The production report
    # validates per-group coverage without requiring this synthetic fixture
    # to represent real multisample splits.
    for index in range(SAMPLE_DESCRIPTOR_COUNT):
        offset = SAMPLE_DESCRIPTOR_OFFSET + index * SAMPLE_DESCRIPTOR_BYTES
        normalized[offset + 14] = 0
        normalized[offset + 15] = 127

    # 743 one-element voices, each referring to Wave ID 2.
    position = NORMAL_VOICE_OFFSET
    for voice_index in range(NORMAL_VOICE_COUNT):
        normalized[position] = 127
        normalized[position + 1] = 1
        normalized[position + 2:position + 10] = b"TESTVOIC"
        element = position + 10
        normalized[element] = 0
        normalized[element + 1] = 2
        position += 10 + 80

    return word_swap_16(bytes(normalized))


class Mu50SampleSetOffsetAuditTests(unittest.TestCase):
    def test_wave_ids_resolve_as_byte_offsets_and_last_entry_is_end_sentinel(self) -> None:
        report = audit_firmware(make_firmware(), "yamaha_mu50.bin")
        validation = report["sample_set_reference_validation"]
        voices = report["voice_wave_id_validation"]

        self.assertEqual(
            report["sample_set_reference_interpretation"],
            "relative_byte_offset_to_16_byte_sample_descriptor_table",
        )
        self.assertTrue(validation["table_is_adjacent_to_sample_descriptors"])
        self.assertTrue(validation["all_live_offsets_16_byte_aligned"])
        self.assertTrue(validation["all_live_offsets_within_descriptor_table"])
        self.assertTrue(validation["live_offsets_strictly_increasing"])
        self.assertTrue(validation["end_sentinel_equals_descriptor_table_size"])
        self.assertEqual(validation["live_reference_count"], 246)
        self.assertEqual(validation["end_sentinel_wave_id"], 246)
        self.assertEqual(validation["end_sentinel_value"], 1141 * 16)
        self.assertEqual(validation["group_count"], 246)
        self.assertTrue(validation["descriptor_groups_partition_all_records"])
        self.assertEqual(voices["element_count"], 743)
        self.assertEqual(voices["unique_wave_id_count"], 1)
        self.assertEqual(voices["referenced_wave_ids"], [2])
        self.assertTrue(voices["all_voice_wave_ids_resolve_to_live_sample_sets"])
        self.assertFalse(voices["wave_id_246_sentinel_used_by_voice"])

    def test_unaligned_reference_is_not_promoted_to_a_descriptor_index(self) -> None:
        report = audit_firmware(make_firmware(break_alignment=True), "xr174c0.ic7")
        validation = report["sample_set_reference_validation"]
        self.assertFalse(validation["all_live_offsets_16_byte_aligned"])
        self.assertEqual(report["sample_set_reference_interpretation"], "not_verified")
        self.assertEqual(validation["group_count"], 0)

    def test_word_swap_is_involutive(self) -> None:
        original = bytes([0x12, 0x34, 0x56, 0x78])
        self.assertEqual(word_swap_16(word_swap_16(original)), original)

    def test_reads_all_recognized_firmware_members_from_zip_without_extracting(self) -> None:
        firmware = make_firmware()
        with tempfile.TemporaryDirectory() as temp_dir:
            root = pathlib.Path(temp_dir)
            archive_path = root / "mu50.zip"
            with zipfile.ZipFile(archive_path, "w", compression=zipfile.ZIP_DEFLATED) as archive:
                archive.writestr("xq332e0.bin", firmware)
                archive.writestr("yamaha_mu50.bin", firmware)
                archive.writestr("xr174c0.ic7", firmware)

            inputs = read_firmware_inputs(archive_path)
            self.assertEqual(
                [name for name, _ in inputs],
                ["xq332e0.bin", "yamaha_mu50.bin", "xr174c0.ic7"],
            )
            self.assertTrue(all(data == firmware for _, data in inputs))
            self.assertEqual({item.name for item in root.iterdir()}, {"mu50.zip"})

    def test_raw_firmware_requires_an_explicit_known_profile_when_renamed(self) -> None:
        with tempfile.TemporaryDirectory() as temp_dir:
            raw_path = pathlib.Path(temp_dir) / "renamed.bin"
            raw_path.write_bytes(make_firmware())
            with self.assertRaisesRegex(ValueError, "must identify"):
                read_firmware_inputs(raw_path)
            inputs = read_firmware_inputs(raw_path, "xr174c0.ic7")
            self.assertEqual(inputs[0][0], "xr174c0.ic7")

    def test_zip_rejects_duplicate_firmware_member(self) -> None:
        firmware = make_firmware()
        with tempfile.TemporaryDirectory() as temp_dir:
            archive_path = pathlib.Path(temp_dir) / "duplicate.zip"
            with zipfile.ZipFile(archive_path, "w") as archive:
                archive.writestr("xr174c0.ic7", firmware)
                archive.writestr("nested/xr174c0.ic7", firmware)
            with self.assertRaisesRegex(ValueError, "duplicate xr174c0.ic7"):
                read_firmware_inputs(archive_path)


    def test_reads_two_wave_rom_members_in_mame_address_order(self) -> None:
        wave1 = bytes([0x11]) * MU50_WAVE_ROM_MEMBER_BYTES
        wave2 = bytes([0x22]) * MU50_WAVE_ROM_MEMBER_BYTES
        with tempfile.TemporaryDirectory() as temp_dir:
            root = pathlib.Path(temp_dir)
            archive_path = root / "mu50.zip"
            with zipfile.ZipFile(archive_path, "w", compression=zipfile.ZIP_DEFLATED) as archive:
                archive.writestr("xq057c0.ic18", wave1)
                archive.writestr("xq058c0.ic19", wave2)
            combined = read_wave_rom_pair(archive_path)
            self.assertEqual(len(combined), MU50_WAVE_ROM_BYTES)
            self.assertEqual(combined[:16], bytes([0x11]) * 16)
            self.assertEqual(combined[MU50_WAVE_ROM_MEMBER_BYTES:MU50_WAVE_ROM_MEMBER_BYTES + 16],
                             bytes([0x22]) * 16)
            self.assertEqual({item.name for item in root.iterdir()}, {"mu50.zip"})


    def test_firmware_report_includes_physical_wave_rom_span_validation(self) -> None:
        wave_rom = bytes(range(256)) * (MU50_WAVE_ROM_BYTES // 256)
        report = audit_firmware(make_firmware(), "yamaha_mu50.bin", wave_rom)
        validation = report["wave_rom_sample_span_validation"]["descriptor_span_validation"]
        self.assertEqual(validation["descriptor_count"], SAMPLE_DESCRIPTOR_COUNT)
        self.assertEqual(validation["sample_windows_in_range"], SAMPLE_DESCRIPTOR_COUNT)
        self.assertTrue(validation["all_windows_in_range"])
        self.assertEqual(validation["sample_windows_underflow"], 0)
        self.assertEqual(validation["sample_windows_overflow"], 0)
        self.assertEqual(len(report["wave_rom_sample_span_validation"]["sample_window_records"]),
                         SAMPLE_DESCRIPTOR_COUNT)


    def test_exact_swp00_read_footprints_include_format_specific_guard_reads(self) -> None:
        # Five pre-loop samples and a four-sample loop. Bounds are relative
        # to the descriptor's loop-anchor address.
        self.assertEqual(swp00_sample_window_relative_bytes(5, 4, 0x00), (-10, 10))
        self.assertEqual(swp00_sample_window_relative_bytes(5, 4, 0x40), (-8, 8))
        self.assertEqual(swp00_sample_window_relative_bytes(5, 4, 0x80), (-5, 5))
        self.assertEqual(swp00_sample_window_relative_bytes(5, 4, 0xC0), (-4, 5))


    def test_pcm_fractional_loop_control_adds_one_post_wrap_guard_but_dpcm_does_not(self) -> None:
        pcm_no_fraction = swp00_sample_window_relative_bytes(0, 1, 0x80)
        pcm_fraction = swp00_sample_window_relative_bytes(0, 1, 0x81)
        dpcm_mode_zero = swp00_sample_window_relative_bytes(0, 1, 0xC0)
        dpcm_mode_one = swp00_sample_window_relative_bytes(0, 1, 0xC1)
        self.assertEqual(pcm_no_fraction, (0, 2))
        self.assertEqual(pcm_fraction, (0, 3))
        self.assertEqual(dpcm_mode_zero, (1, 2))
        self.assertEqual(dpcm_mode_one, (1, 2))

    def test_exact_swp00_dpcm_one_shot_start_offset(self) -> None:
        self.assertEqual(swp00_sample_window_relative_bytes(5, 0, 0xC0), (-4, 1))
        self.assertEqual(swp00_sample_window_relative_bytes(0, 0, 0xC0), (1, 2))

    def test_exact_pcm12_window_uses_word_reads_not_only_six_byte_group_rounding(self) -> None:
        # At sample position 3, read_12() fetches the adjacent word at +6.
        # The interpolation guard therefore reaches byte +7, not the full
        # next six-byte group. This exact footprint avoids hashing unrelated ROM.
        self.assertEqual(swp00_sample_window_relative_bytes(0, 4, 0x40), (0, 8))
        self.assertEqual(swp00_sample_window_relative_bytes(4, 0, 0x40), (-6, 2))
        self.assertEqual(swp00_sample_window_relative_bytes(0, 3, 0x40), (0, 6))

    def test_wave_rom_sample_windows_cover_all_four_swp00_formats(self) -> None:
        wave_rom = bytes(range(256)) * (MU50_WAVE_ROM_BYTES // 256)
        descriptors = []
        for format_code in range(4):
            record = bytearray(16)
            record[4:6] = (4).to_bytes(2, "big")
            record[7:9] = (8).to_bytes(2, "big")
            anchor = 0x100 + format_code * 0x100
            record[9:12] = anchor.to_bytes(3, "big")
            record[12] = format_code << 6
            descriptors.append(bytes(record))

        report = audit_wave_rom_sample_spans(descriptors, wave_rom)
        validation = report["descriptor_span_validation"]
        self.assertEqual(validation["descriptor_count"], 4)
        self.assertEqual(validation["sample_windows_in_range"], 4)
        self.assertEqual(validation["sample_windows_underflow"], 0)
        self.assertEqual(validation["sample_windows_overflow"], 0)
        self.assertTrue(validation["all_windows_in_range"])
        self.assertEqual(validation["all_zero_sample_windows"], 0)
        self.assertEqual(validation["all_ff_sample_windows"], 0)
        self.assertEqual(validation["sample_format_counts"], {
            "dpcm": 1, "pcm12": 1, "pcm16": 1, "pcm8": 1
        })
        self.assertEqual(len(report["sample_window_records"]), 4)
        self.assertTrue(all(len(item["slice_sha256"]) == 64
                            for item in report["sample_window_records"]))
        self.assertTrue(all(
            "nominal source-position sweep" in item["pitch_scope"].lower()
            for item in report["sample_window_records"]
        ))
        self.assertIn(
            "not a worst-case bound",
            report["pitch_scope_note"],
        )
        self.assertFalse(report["mame_reference"]["matches_both"])

    def test_wave_rom_sample_window_underflow_and_overflow_are_detected(self) -> None:
        wave_rom = bytes(range(256)) * (MU50_WAVE_ROM_BYTES // 256)
        underflow = bytearray(16)
        underflow[4:6] = (4).to_bytes(2, "big")
        underflow[7:9] = (8).to_bytes(2, "big")
        underflow[9:12] = (2).to_bytes(3, "big")
        overflow = bytearray(16)
        overflow[7:9] = (8).to_bytes(2, "big")
        overflow[9:12] = (MU50_WAVE_ROM_BYTES - 2).to_bytes(3, "big")
        result = audit_wave_rom_sample_spans(
            [bytes(underflow), bytes(overflow)], wave_rom
        )
        validation = result["descriptor_span_validation"]
        self.assertEqual(validation["sample_windows_in_range"], 0)
        self.assertEqual(validation["sample_windows_underflow"], 1)
        self.assertEqual(validation["sample_windows_overflow"], 1)
        self.assertFalse(validation["all_windows_in_range"])

    def test_wave_rom_pair_reader_rejects_missing_member(self) -> None:
        with tempfile.TemporaryDirectory() as temp_dir:
            archive_path = pathlib.Path(temp_dir) / "missing.zip"
            with zipfile.ZipFile(archive_path, "w") as archive:
                archive.writestr("xq057c0.ic18", bytes(MU50_WAVE_ROM_MEMBER_BYTES))
            with self.assertRaisesRegex(ValueError, "xq058c0.ic19"):
                read_wave_rom_pair(archive_path)


if __name__ == "__main__":
    unittest.main()
