from __future__ import annotations

import copy
import importlib.util
import pathlib
import unittest

SCRIPT = pathlib.Path(__file__).with_name("verify_cs1x_wave1_probe_capture.py")
SPEC = importlib.util.spec_from_file_location("verify_cs1x_wave1_probe_capture", SCRIPT)
assert SPEC and SPEC.loader
M = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(M)


def make_capture(stride: int = 1) -> dict:
    golden = M.load_golden()
    base = 0x00400000
    reads = [
        {
            "wave_address": f"0x{address:06X}",
            "value": f"0x{value:02X}",
        }
        for address, value in sorted(golden["bytes"].items())
    ]
    return {
        "schema": M.CAPTURE_SCHEMA,
        "host_window": {
            "base_address": "0x400000",
            "cpu_address_stride": stride,
            "register_cpu_addresses": {
                key: f"0x{base + offset * stride:06X}"
                for key, offset in M.REGISTER_OFFSETS.items()
            },
        },
        "swp00": {
            "address_channel": 31,
            "register_offsets": {
                key: f"0x{value:03X}"
                for key, value in M.REGISTER_OFFSETS.items()
            },
            "status_raw": "0x00",
        },
        "reads": reads,
    }


class Wave1ProbeCaptureTests(unittest.TestCase):
    def test_complete_golden_capture_matches_with_8bit_area_stride(self):
        report = M.verify_capture(make_capture(stride=1))
        self.assertEqual(report["status"], "all_reference_probe_bytes_match")
        self.assertFalse(report["hardware_authenticity_proven"])
        self.assertFalse(report["host_window"]["physical_decode_confirmed"])
        self.assertEqual(report["host_window"]["candidate_profile"],
                         "CS1x_8bit_Area2_candidate")
        self.assertEqual(
            report["comparison"]["expected_probe_bytes"],
            report["comparison"]["captured_probe_bytes"],
        )

    def test_complete_golden_capture_matches_with_16bit_upper_lane_stride(self):
        report = M.verify_capture(make_capture(stride=2))
        self.assertTrue(report["comparison"]["all_reference_probe_bytes_match"])
        self.assertEqual(report["host_window"]["candidate_profile"],
                         "CS1x_16bit_upper_lane_candidate")
        self.assertEqual(
            report["host_window"]["register_cpu_addresses"]["data"],
            "0x400006",
        )

    def test_wrong_probe_byte_is_reported(self):
        capture = make_capture()
        capture["reads"][0]["value"] = "0x00"
        report = M.verify_capture(capture)
        self.assertEqual(report["status"], "probe_mismatch_or_incomplete")
        self.assertEqual(len(report["comparison"]["mismatches"]), 1)

    def test_missing_probe_address_is_reported(self):
        capture = make_capture()
        capture["reads"].pop()
        report = M.verify_capture(capture)
        self.assertFalse(report["comparison"]["all_reference_probe_bytes_match"])
        self.assertEqual(report["comparison"]["missing_addresses"], ["0x3FFFFF"])

    def test_duplicate_capture_address_is_rejected(self):
        capture = make_capture()
        capture["reads"].append(copy.deepcopy(capture["reads"][0]))
        with self.assertRaisesRegex(M.ProbeCaptureError, "Duplicate captured"):
            M.verify_capture(capture)

    def test_register_cpu_address_stride_mismatch_is_rejected(self):
        capture = make_capture(stride=2)
        capture["host_window"]["register_cpu_addresses"]["data"] = "0x400003"
        with self.assertRaisesRegex(M.ProbeCaptureError,
                                    "does not match base/stride"):
            M.verify_capture(capture)

    def test_unknown_or_unverified_swpm00_offsets_are_rejected(self):
        capture = make_capture()
        capture["swp00"]["register_offsets"]["address_low"] = "0x67E"
        with self.assertRaisesRegex(M.ProbeCaptureError, "offset mismatch"):
            M.verify_capture(capture)

    def test_only_channel_31_is_accepted_for_diagnostic(self):
        capture = make_capture()
        capture["swp00"]["address_channel"] = 30
        with self.assertRaisesRegex(M.ProbeCaptureError, "channel must be 31"):
            M.verify_capture(capture)

    def test_busy_status_is_recorded_but_not_interpreted_as_proven_ready(self):
        capture = make_capture()
        capture["swp00"]["status_raw"] = "0x80"
        report = M.verify_capture(capture)
        self.assertEqual(report["swp00"]["status_raw"], "0x80")
        self.assertFalse(report["swp00"]["status_semantics_confirmed"])


if __name__ == "__main__":
    unittest.main()
