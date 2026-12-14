from __future__ import annotations

import pathlib
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import compare_cs1x_performance_portamento as compare


def make_packet(page: int, middle: int, low: int, payload: bytes) -> bytes:
    count_hi = (len(payload) >> 7) & 0x7F
    count_lo = len(payload) & 0x7F
    data = bytearray([
        0xF0, 0x43, 0x10, 0x4B, count_hi, count_lo, page, middle, low
    ])
    data.extend(payload)
    checksum = (-sum(data[5:])) & 0x7F
    data.extend([checksum, 0xF7])
    return bytes(data)


def make_capture(
    common_switch: int = 0,
    common_time: int = 0,
    layer2_volume: int = 100,
    extension: bytes | None = None,
) -> bytes:
    common = bytes(0x2E)
    effects = bytes(0x17)
    controls = bytearray(9)
    controls[7] = common_switch
    controls[8] = common_time
    packets = [
        make_packet(0x60, 0, 0x00, common),
        make_packet(0x60, 0, 0x30, effects),
        make_packet(0x60, 0, 0x50, bytes(controls)),
    ]
    for layer in range(1, 5):
        payload = bytearray([0x40] * 0x29)
        if layer == 2:
            payload[0x07] = layer2_volume
        packets.append(make_packet(0x60, layer, 0x00, bytes(payload)))
    if extension is not None:
        packets.append(make_packet(0x60, 2, 0x50, extension))
    return b"".join(packets)


class PerformancePortamentoDiffTests(unittest.TestCase):
    def write_pair(self, root: pathlib.Path, before: bytes, after: bytes):
        baseline = root / "before.syx"
        changed = root / "after.syx"
        baseline.write_bytes(before)
        changed.write_bytes(after)
        return baseline, changed

    def test_detects_documented_common_switch_and_time(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            before, after = self.write_pair(
                root,
                make_capture(common_switch=0, common_time=0),
                make_capture(common_switch=1, common_time=64),
            )
            result = compare.compare_captures(before, after)
            self.assertEqual(result["conclusion"], "only_documented_common_switch_changed")
            self.assertEqual(result["common_portamento_switch_change"]["baseline"], "0x00")
            self.assertEqual(result["common_portamento_switch_change"]["changed"], "0x01")
            self.assertEqual(result["common_portamento_time_change"]["changed"], "0x40")
            self.assertEqual(result["layer_payload_changes"], [])

    def test_detects_one_layer_payload_difference_without_assigning_portamento(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            before, after = self.write_pair(
                root,
                make_capture(layer2_volume=100),
                make_capture(layer2_volume=101),
            )
            result = compare.compare_captures(before, after)
            self.assertEqual(result["conclusion"], "layer_payload_changed_but_portamento_semantics_unproven")
            change = result["layer_payload_changes"][0]
            self.assertEqual(change["layer"], 2)
            self.assertEqual(change["changes"][0]["field"], "Volume")

    def test_detects_nonstandard_per_layer_controller_extension(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            before, after = self.write_pair(
                root,
                make_capture(),
                make_capture(extension=b"\x01"),
            )
            result = compare.compare_captures(before, after)
            self.assertEqual(result["conclusion"], "undocumented_per_layer_extension_candidate")
            self.assertTrue(any(
                x["address"] == "60 02 50"
                for x in result["per_layer_controller_extension_candidates"]
            ))

    def test_detects_changed_payload_in_per_layer_controller_extension(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            before, after = self.write_pair(
                root,
                make_capture(extension=b"\\x00"),
                make_capture(extension=b"\\x01"),
            )
            result = compare.compare_captures(before, after)
            self.assertEqual(result["conclusion"], "undocumented_per_layer_extension_candidate")
            candidate = next(
                x for x in result["per_layer_controller_extension_candidates"]
                if x["address"] == "60 02 50"
            )
            self.assertEqual(candidate["baseline_payload"], "00")
            self.assertEqual(candidate["changed_payload"], "01")
            self.assertEqual(candidate["changed_offsets"], ["0x00"])

    def test_rejects_missing_documented_layer_block(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            baseline = root / "before.syx"
            changed = root / "after.syx"
            packets = [
                make_packet(0x60, 0, 0x00, bytes(0x2E)),
                make_packet(0x60, 0, 0x30, bytes(0x17)),
                make_packet(0x60, 0, 0x50, bytes(9)),
            ] + [
                make_packet(0x60, i, 0x00, bytes(0x29))
                for i in (1, 2, 4)
            ]
            baseline.write_bytes(b"".join(packets))
            changed.write_bytes(b"".join(packets))
            with self.assertRaisesRegex(ValueError, "missing required Performance block 60 03 00"):
                compare.compare_captures(baseline, changed)

    def test_rejects_bad_checksum(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            baseline = root / "before.syx"
            changed = root / "after.syx"
            good = bytearray(make_capture())
            good[20] ^= 1
            baseline.write_bytes(bytes(good))
            changed.write_bytes(make_capture())
            with self.assertRaisesRegex(ValueError, "checksum"):
                compare.compare_captures(baseline, changed)

    def test_rejects_capture_missing_common_control_block(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            baseline = root / "before.syx"
            changed = root / "after.syx"
            packets = [
                make_packet(0x60,0,0x00,bytes(0x2E)),
                make_packet(0x60,0,0x30,bytes(0x17)),
            ] + [make_packet(0x60,i,0x00,bytes(0x29)) for i in range(1,5)]
            baseline.write_bytes(b"".join(packets))
            changed.write_bytes(b"".join(packets))
            with self.assertRaisesRegex(ValueError, "Common Controller"):
                compare.compare_captures(baseline, changed)

    def test_user_performance_common_address_is_supported(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            baseline = root / "before.syx"
            changed = root / "after.syx"
            packets_before = [
                make_packet(0x70,0x05,0x00,bytes(0x2E)),
                make_packet(0x70,0x05,0x30,bytes(0x15)),
                make_packet(0x70,0x05,0x50,bytes(9)),
            ] + [make_packet(0x70 + i,0x05,0x00,bytes(0x29)) for i in range(1,5)]
            controls = bytearray(9); controls[7] = 1
            packets_after = packets_before[:2] + [
                make_packet(0x70,0x05,0x50,bytes(controls))
            ] + packets_before[3:]
            baseline.write_bytes(b"".join(packets_before))
            changed.write_bytes(b"".join(packets_after))
            result = compare.compare_captures(baseline, changed)
            self.assertEqual(result["performance_address_page"], "0x70")
            self.assertEqual(result["user_performance_slot"], 5)
            self.assertEqual(result["conclusion"], "only_documented_common_switch_changed")


if __name__ == "__main__":
    unittest.main()
