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
    read_firmware_inputs,
    word_swap_16,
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
        normalized[position + 2:position + 10] = b"TESTVOICE"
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


if __name__ == "__main__":
    unittest.main()
