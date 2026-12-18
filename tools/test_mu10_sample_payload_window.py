from __future__ import annotations

import unittest

from tools.mu10_reference_parser import (
    describe_sample_payload_window,
    build_swp00_sample_candidate,
    build_swp00_drum_sample_candidate,
    minimum_swp00_encoded_bytes,
    parse_drum_voice_record,
    parse_sample_descriptor,
    SWP00_FORMAT_NAMES,
)


class Mu10SamplePayloadWindowTests(unittest.TestCase):
    def test_pcm12_window_uses_packed_pair_alignment_and_guard_samples(self) -> None:
        result = describe_sample_payload_window(1, 0x1000, 5, 11)
        self.assertEqual(result["address_semantics"], "loop_point_byte_address")
        self.assertEqual(result["sample_count_with_guard"], 19)
        self.assertEqual(result["attack_preroll_bytes"], 6)
        self.assertEqual(result["payload_start_byte"], 0x0FFA)
        self.assertEqual(result["payload_byte_count"], 29)
        self.assertEqual(result["payload_end_byte_exclusive"], 0x1017)
        self.assertEqual(result["window_status"], "in_range")

    def test_pcm8_and_dpcm_are_one_byte_per_sample(self) -> None:
        pcm8 = describe_sample_payload_window(2, 0x1000, 4, 8)
        dpcm = describe_sample_payload_window(3, 0x1000, 4, 8)
        for result in (pcm8, dpcm):
            self.assertEqual(result["attack_preroll_bytes"], 4)
            self.assertEqual(result["payload_start_byte"], 0x0FFC)
            self.assertEqual(result["sample_count_with_guard"], 15)
            self.assertEqual(result["payload_byte_count"], 15)
            self.assertEqual(result["payload_end_byte_exclusive"], 0x100B)
            self.assertEqual(result["window_status"], "in_range")

    def test_pcm12_even_and_odd_sample_counts_have_exact_read_footprint(self) -> None:
        even = describe_sample_payload_window(1, 0x100, 0, 1)
        odd = describe_sample_payload_window(1, 0x100, 1, 1)
        # The extractor adds three samples: four samples consume six bytes;
        # five samples consume eight bytes from the packed 12-bit stream.
        self.assertEqual(even["sample_count_with_guard"], 4)
        self.assertEqual(even["payload_byte_count"], 6)
        self.assertEqual(odd["sample_count_with_guard"], 5)
        self.assertEqual(odd["payload_byte_count"], 8)

    def test_underflow_and_overflow_are_not_silently_clamped(self) -> None:
        underflow = describe_sample_payload_window(1, 2, 2, 1)
        overflow = describe_sample_payload_window(2, 0x400000 - 2, 0, 1)
        self.assertEqual(underflow["payload_start_byte"], -1)
        self.assertEqual(underflow["window_status"], "underflow")
        self.assertGreater(overflow["payload_end_byte_exclusive"], 0x400000)
        self.assertEqual(overflow["window_status"], "overflow")

    def test_unknown_format_and_empty_descriptor_are_explicit(self) -> None:
        unknown = describe_sample_payload_window(0, 0x1234, 20, 30)
        empty = describe_sample_payload_window(2, 0x1234, 0, 0)
        self.assertEqual(unknown["window_status"], "unsupported_format")
        self.assertIsNone(unknown["payload_start_byte"])
        self.assertEqual(empty["window_status"], "empty")
        self.assertEqual(empty["payload_byte_count"], 0)

    def test_sample_descriptor_exposes_derived_wave_rom_window(self) -> None:
        record = bytes([
            0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00,
            0x08, 0x00, 0x10, 0x00, 0x40, 0x00, 0x00, 0x7F
        ])
        parsed = parse_sample_descriptor(record, 0)
        window = parsed["wave_payload_window"]
        self.assertEqual(window["payload_start_byte"], 0x0FFA)
        self.assertEqual(window["payload_byte_count"], 23)
        self.assertEqual(window["window_status"], "in_range")



    def test_swp00_encoded_byte_sizes_match_four_device_formats(self) -> None:
        self.assertEqual(minimum_swp00_encoded_bytes(5, 0), 10)
        self.assertEqual(minimum_swp00_encoded_bytes(5, 1), 12)
        self.assertEqual(minimum_swp00_encoded_bytes(5, 2), 5)
        self.assertEqual(minimum_swp00_encoded_bytes(5, 3), 5)
        self.assertEqual(minimum_swp00_encoded_bytes(0, 1), 0)
        self.assertEqual(minimum_swp00_encoded_bytes(5, 4), 0)

    def test_swp00_candidate_uses_device_grouping_not_mutable_extractor_window(self) -> None:
        descriptor = {
            "sample_format_code": 1,
            "loop_point_address_24bit": 0x1000,
            "attack_length_samples": 5,
            "loop_length_samples": 11,
            "sample_control_raw": 0x55,
        }
        candidate = build_swp00_sample_candidate(descriptor, 12)
        self.assertEqual(candidate["id"], "MU10_SAMPLE_0012")
        self.assertEqual(candidate["candidate_status"], "candidate_only")
        self.assertEqual(candidate["data_address"], 0x0FF4)
        self.assertEqual(candidate["loop_anchor_address"], 0x1000)
        self.assertEqual(candidate["minimum_pre_loop_bytes"], 12)
        self.assertEqual(candidate["minimum_post_anchor_bytes_including_interpolation"], 18)
        self.assertEqual(candidate["encoded_byte_length"], 30)
        self.assertEqual(candidate["format"], "pcm12")
        self.assertEqual(candidate["format_control"], 0x55)
        self.assertEqual(candidate["evidence"], "Hypothesis")
        self.assertIsNone(candidate["target_model"])

    def test_swp00_candidate_supports_pcm16_and_marks_address_underflow(self) -> None:
        descriptor = {
            "sample_format_code": 0,
            "loop_point_address_24bit": 0x1000,
            "attack_length_samples": 5,
            "loop_length_samples": 11,
            "sample_control_raw": 0x15,
        }
        candidate = build_swp00_sample_candidate(descriptor, 0)
        self.assertEqual(candidate["format"], "pcm16")
        self.assertEqual(candidate["data_address"], 0x0FF6)
        self.assertEqual(candidate["encoded_byte_length"], 34)
        underflow = build_swp00_sample_candidate({
            **descriptor, "loop_point_address_24bit": 2
        }, 1)
        self.assertEqual(underflow["candidate_status"], "address_underflow")
        self.assertIsNone(underflow["data_address"])
        self.assertIsNone(underflow["encoded_byte_length"])
        outside = build_swp00_sample_candidate({
            **descriptor, "loop_point_address_24bit": 0x400000 - 1,
            "attack_length_samples": 0, "loop_length_samples": 4
        }, 2)
        self.assertEqual(outside["candidate_status"], "outside_mu10_wave_rom")


    def test_embedded_drum_candidate_keeps_22_bit_address_distinct(self) -> None:
        candidate = build_swp00_drum_sample_candidate({
            "drum_voice_index": 7,
            "embedded_sample": {
                "sample_format_code": 2,
                "loop_point_address_22bit": 0x012345,
                "loop_point_address_raw_24bit": 0xD12345,
                "attack_length_samples": 4,
                "loop_length_samples": 8,
                "sample_control_raw": 0x80,
            },
        })
        self.assertIsNotNone(candidate)
        self.assertEqual(candidate["id"], "MU10_DRUM_SAMPLE_0007")
        self.assertEqual(candidate["source_record_type"], "embedded_drum_sample")
        self.assertEqual(candidate["loop_anchor_address_width_bits"], 22)
        self.assertEqual(candidate["loop_anchor_address"], 0x012345)
        self.assertEqual(candidate["raw_loop_point_address_24bit"], 0xD12345)
        self.assertEqual(candidate["data_address"], 0x012341)
        self.assertEqual(candidate["encoded_byte_length"], 13)
        self.assertEqual(candidate["candidate_status"], "candidate_only")
        self.assertIsNone(build_swp00_drum_sample_candidate({
            "drum_voice_index": 8, "embedded_sample": None
        }))

    def test_swp00_zero_length_one_shot_keeps_two_interpolation_positions(self) -> None:
        candidate = build_swp00_sample_candidate({
            "sample_format_code": 0,
            "loop_point_address_24bit": 0x200,
            "attack_length_samples": 0,
            "loop_length_samples": 0,
            "sample_control_raw": 0x00,
        }, 5)
        self.assertEqual(candidate["data_address"], 0x200)
        self.assertEqual(candidate["encoded_byte_length"], 4)
        self.assertEqual(candidate["minimum_post_anchor_bytes_including_interpolation"], 4)

    def test_format_zero_is_unknown_to_mutable_but_16_bit_in_swp00(self) -> None:
        record = bytearray(16)
        record[12] = 0x00
        parsed = parse_sample_descriptor(bytes(record), 0)
        self.assertEqual(parsed["sample_format"], "unknown")
        self.assertEqual(parsed["swp00_device_format_interpretation"], "pcm16")
        self.assertEqual(parsed["loop_fraction_6bit"], 0x00)
        record_with_fraction = bytearray(16)
        record_with_fraction[12] = 0x15
        parsed_fraction = parse_sample_descriptor(bytes(record_with_fraction), 1)
        self.assertEqual(parsed_fraction["sample_format_code"], 0)
        self.assertEqual(parsed_fraction["loop_fraction_6bit"], 0x15)
        self.assertEqual(SWP00_FORMAT_NAMES, {
            0: "pcm16", 1: "pcm12", 2: "pcm8", 3: "dpcm"
        })

    def test_embedded_drum_sample_exposes_22_bit_wave_rom_window(self) -> None:
        record = bytearray(30)
        record[16:18] = (0xFFFF).to_bytes(2, "big")
        record[19:21] = (4).to_bytes(2, "big")
        record[22:24] = (8).to_bytes(2, "big")
        record[24:27] = bytes([0x00, 0x10, 0x00])
        record[27] = 0x80  # 8-bit PCM
        parsed = parse_drum_voice_record(bytes(record), 0)
        window = parsed["embedded_sample"]["wave_payload_window"]
        self.assertEqual(window["payload_start_byte"], 0x0FFC)
        self.assertEqual(window["payload_byte_count"], 15)
        self.assertEqual(window["window_status"], "in_range")


if __name__ == "__main__":
    unittest.main()
