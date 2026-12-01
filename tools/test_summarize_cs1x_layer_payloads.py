#!/usr/bin/env python3
from __future__ import annotations

import pathlib
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import summarize_cs1x_layer_payloads as summary


def line(payload: bytes) -> str:
    return f"layer=1 raw_layer={payload.hex()}\n"


class LayerPayloadSummaryTests(unittest.TestCase):
    def test_offsets_and_distinct_payloads(self) -> None:
        first = bytes(range(summary.LAYER_BYTES))
        second = bytearray(first)
        second[19] = 0x7F
        report = summary.summarize_texts([
            ("a.txt", line(first) + line(first)),
            ("b.txt", line(bytes(second))),
        ])
        self.assertEqual(report["total_layer_rows"], 3)
        self.assertEqual(report["unique_layer_payloads"], 2)
        self.assertEqual(report["duplicate_rows"], 1)
        self.assertEqual(report["fields"][19]["field"], "ampEgAttackRaw")
        self.assertEqual(report["fields"][19]["unique_values"], 2)
        self.assertEqual(report["fields"][19]["values"][0]["hex"], "0x13")
        self.assertEqual(report["fields"][19]["values"][0]["count"], 2)

    def test_groups_by_bank_program_and_tracks_varying_fields(self) -> None:
        base = bytearray([0x3F, 0x00, 0x05] + [0x40] * (summary.LAYER_BYTES - 3))
        first = bytes(base)
        second = bytearray(first)
        second[19] = 0x22
        third = bytearray(first)
        third[2] = 0x06
        report = summary.summarize_texts([("groups.txt", line(first) + line(bytes(second)) + line(bytes(third)))])
        self.assertEqual(report["unique_bank_program_selectors"], 2)
        group = next(g for g in report["voice_bank_program_groups"] if g["program_change"] == 5)
        self.assertEqual(group["program_number"], 6)
        self.assertEqual(group["layer_rows"], 2)
        self.assertEqual(group["unique_payloads"], 2)
        self.assertIn("ampEgAttackRaw", [f["field"] for f in group["variable_fields"]])
        self.assertNotIn("ampEgDecayRaw", [f["field"] for f in group["variable_fields"]])
    def test_rejects_wrong_payload_length(self) -> None:
        with self.assertRaisesRegex(ValueError, "expected 41"):
            summary.summarize_texts([("bad.txt", "raw_layer=0011\n")])

    def test_rejects_empty_input(self) -> None:
        with self.assertRaisesRegex(ValueError, "No raw_layer"):
            summary.summarize_texts([("empty.txt", "no layers here")])

    def test_path_directory_and_markdown_render(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            (root / "one.txt").write_text(line(bytes([0x40]) * summary.LAYER_BYTES))
            (root / "two.txt").write_text(line(bytes([0x7F]) * summary.LAYER_BYTES))
            report = summary.summarize_paths(root)
            markdown = summary.render_markdown(report)
            self.assertEqual(report["total_layer_rows"], 2)
            self.assertEqual(report["unique_layer_payloads"], 2)
            self.assertIn("ampEgAttackRaw", markdown)
            self.assertIn("Repeated rows", markdown)


if __name__ == "__main__":
    unittest.main()
