#!/usr/bin/env python3
"""Verify sparse SWP00 Wave ROM1 read-port captures against golden bytes.

A matching sparse probe validates only the sampled address/data path. It does
not prove the complete 4-MiB IC20 image, the CS1x CPU host-window decode, or the
missing IC21 contents. The capture must be produced by a separate, board-safe
diagnostic method; this tool does not access hardware.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import pathlib
import zlib

WAVE1_SIZE = 0x400000
DEFAULT_GOLDEN = (
    pathlib.Path(__file__).resolve().parents[1]
    / "docs" / "CS1X_WAVE1_PROBE_GOLDEN_VECTORS.json"
)

REGISTER_OFFSETS = {
    "address_high": 0x63F,
    "address_middle": 0x67E,
    "address_low": 0x67F,
    "status": 0x002,
    "data": 0x003,
}
EXPECTED_CHANNEL = 0x1F
CAPTURE_SCHEMA = "CS1X_SWP00_WAVE1_PROBE_CAPTURE_V1"


class ProbeCaptureError(ValueError):
    """Raised when a capture cannot be safely or unambiguously verified."""


def _number(value: object, field: str, maximum: int) -> int:
    if isinstance(value, bool):
        raise ProbeCaptureError(f"{field} must be an integer or numeric string")
    if isinstance(value, str):
        try:
            parsed = int(value, 0)
        except ValueError as exc:
            raise ProbeCaptureError(f"{field} is not a valid integer: {value!r}") from exc
    elif isinstance(value, int):
        parsed = value
    else:
        raise ProbeCaptureError(f"{field} must be an integer or numeric string")
    if parsed < 0 or parsed > maximum:
        raise ProbeCaptureError(
            f"{field} must be in range 0..0x{maximum:X}; got {parsed}"
        )
    return parsed


def load_golden(path: pathlib.Path = DEFAULT_GOLDEN) -> dict:
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise ProbeCaptureError(f"Cannot read golden vector file {path}: {exc}") from exc
    if data.get("schema") != "CS1X_SWP00_WAVE1_PROBE_GOLDEN_VECTORS_V1":
        raise ProbeCaptureError("Unsupported Wave1 golden-vector schema")
    vectors = data.get("probe_addresses")
    if not isinstance(vectors, list) or not vectors:
        raise ProbeCaptureError("Golden vector file has no probe_addresses")
    expected = {}
    for index, item in enumerate(vectors):
        if not isinstance(item, dict):
            raise ProbeCaptureError(f"Golden vector {index} is not an object")
        address = _number(item.get("wave_address"), f"golden[{index}].wave_address", 0xFFFFFF)
        value = _number(item.get("expected_byte"), f"golden[{index}].expected_byte", 0xFF)
        if address in expected:
            raise ProbeCaptureError(f"Duplicate golden Wave ROM address 0x{address:06X}")
        if address >= WAVE1_SIZE:
            raise ProbeCaptureError(
                f"Golden address 0x{address:06X} is outside the 4-MiB Wave1 reference"
            )
        expected[address] = value
    return {"document": data, "bytes": expected}


def verify_reference(path: pathlib.Path, golden_document: dict) -> dict:
    try:
        digest = hashlib.sha1()
        digest256 = hashlib.sha256()
        crc = 0
        size = 0
        with path.open("rb") as stream:
            while chunk := stream.read(1024 * 1024):
                size += len(chunk)
                digest.update(chunk)
                digest256.update(chunk)
                crc = zlib.crc32(chunk, crc)
    except OSError as exc:
        raise ProbeCaptureError(f"Cannot read Wave1 reference {path}: {exc}") from exc

    actual = {
        "size_bytes": size,
        "crc32": f"{crc & 0xFFFFFFFF:08X}",
        "sha1": digest.hexdigest().upper(),
        "sha256": digest256.hexdigest().upper(),
    }
    expected = golden_document["source"]
    for key in ("size_bytes", "crc32", "sha1", "sha256"):
        if actual[key] != expected[key]:
            raise ProbeCaptureError(
                f"Wave1 reference {key} mismatch: got {actual[key]}, "
                f"expected {expected[key]}"
            )
    return actual


def verify_capture(capture: dict, *, golden_path: pathlib.Path = DEFAULT_GOLDEN,
                   reference_path: pathlib.Path | None = None) -> dict:
    if not isinstance(capture, dict):
        raise ProbeCaptureError("Capture root must be a JSON object")
    if capture.get("schema") != CAPTURE_SCHEMA:
        raise ProbeCaptureError(f"Capture schema must be {CAPTURE_SCHEMA}")

    golden = load_golden(golden_path)
    reference_fingerprint = (
        verify_reference(reference_path, golden["document"])
        if reference_path is not None else None
    )

    host = capture.get("host_window")
    if not isinstance(host, dict):
        raise ProbeCaptureError("Capture must include host_window metadata")
    base = _number(host.get("base_address"), "host_window.base_address", 0xFFFFFF)
    stride = _number(host.get("cpu_address_stride"), "host_window.cpu_address_stride", 2)
    if stride not in (1, 2):
        raise ProbeCaptureError("cpu_address_stride must be 1 or 2")
    if base + max(REGISTER_OFFSETS.values()) * stride > 0xFFFFFF:
        raise ProbeCaptureError("Host register address calculation exceeds 24-bit H8 space")

    swp = capture.get("swp00")
    if not isinstance(swp, dict):
        raise ProbeCaptureError("Capture must include swp00 metadata")
    channel = _number(swp.get("address_channel"), "swp00.address_channel", 0x1F)
    if channel != EXPECTED_CHANNEL:
        raise ProbeCaptureError("Diagnostic Wave ROM address channel must be 31 (0x1F)")

    reported_offsets = swp.get("register_offsets")
    if not isinstance(reported_offsets, dict):
        raise ProbeCaptureError("Capture must include swp00.register_offsets")
    for key, expected_offset in REGISTER_OFFSETS.items():
        value = _number(
            reported_offsets.get(key),
            f"swp00.register_offsets.{key}",
            0x7FF,
        )
        if value != expected_offset:
            raise ProbeCaptureError(
                f"SWP00 {key} offset mismatch: got 0x{value:03X}, "
                f"expected 0x{expected_offset:03X}"
            )

    calculated_cpu_addresses = {
        key: base + offset * stride
        for key, offset in REGISTER_OFFSETS.items()
    }
    reported_cpu_addresses = host.get("register_cpu_addresses")
    if not isinstance(reported_cpu_addresses, dict):
        raise ProbeCaptureError("Capture must include host_window.register_cpu_addresses")
    for key, expected_address in calculated_cpu_addresses.items():
        actual_address = _number(
            reported_cpu_addresses.get(key),
            f"host_window.register_cpu_addresses.{key}",
            0xFFFFFF,
        )
        if actual_address != expected_address:
            raise ProbeCaptureError(
                f"CPU address for {key} does not match base/stride: "
                f"got 0x{actual_address:06X}, expected 0x{expected_address:06X}"
            )

    status_raw = _number(
        swp.get("status_raw"),
        "swp00.status_raw",
        0xFF,
    )

    reads = capture.get("reads")
    if not isinstance(reads, list) or not reads:
        raise ProbeCaptureError("Capture must contain a non-empty reads array")

    actual_bytes = {}
    for index, item in enumerate(reads):
        if not isinstance(item, dict):
            raise ProbeCaptureError(f"reads[{index}] must be an object")
        address = _number(item.get("wave_address"),
                          f"reads[{index}].wave_address", 0xFFFFFF)
        value = _number(item.get("value"),
                        f"reads[{index}].value", 0xFF)
        if address in actual_bytes:
            raise ProbeCaptureError(f"Duplicate captured Wave ROM address 0x{address:06X}")
        actual_bytes[address] = value

    expected_bytes = golden["bytes"]
    missing = sorted(set(expected_bytes) - set(actual_bytes))
    extra = sorted(set(actual_bytes) - set(expected_bytes))
    mismatches = [
        {
            "wave_address": f"0x{address:06X}",
            "actual": f"0x{actual_bytes[address]:02X}",
            "expected": f"0x{expected_bytes[address]:02X}",
        }
        for address in sorted(set(actual_bytes) & set(expected_bytes))
        if actual_bytes[address] != expected_bytes[address]
    ]

    matched = not missing and not extra and not mismatches
    host_profile = (
        "CS1x_8bit_Area2_candidate"
        if stride == 1 else "CS1x_16bit_upper_lane_candidate"
    )
    return {
        "schema": "CS1X_SWP00_WAVE1_PROBE_VERIFICATION_V1",
        "status": "all_reference_probe_bytes_match" if matched else "probe_mismatch_or_incomplete",
        "hardware_authenticity_proven": False,
        "full_wave1_dump_verified": False,
        "ic21_data_verified": False,
        "host_window": {
            "base_address": f"0x{base:06X}",
            "cpu_address_stride": stride,
            "candidate_profile": host_profile,
            "register_cpu_addresses": {
                key: f"0x{value:06X}"
                for key, value in calculated_cpu_addresses.items()
            },
            "physical_decode_confirmed": False,
        },
        "swp00": {
            "address_channel": channel,
            "register_offsets": {
                key: f"0x{value:03X}" for key, value in REGISTER_OFFSETS.items()
            },
            "status_raw": f"0x{status_raw:02X}",
            "status_semantics_confirmed": False,
        },
        "comparison": {
            "expected_probe_bytes": len(expected_bytes),
            "captured_probe_bytes": len(actual_bytes),
            "missing_addresses": [f"0x{x:06X}" for x in missing],
            "unexpected_addresses": [f"0x{x:06X}" for x in extra],
            "mismatches": mismatches,
            "all_reference_probe_bytes_match": matched,
        },
        "reference": {
            "fingerprint": golden["document"]["source"],
            "supplied_local_reference_verified": reference_fingerprint is not None,
            "local_reference_fingerprint": reference_fingerprint,
        },
        "limitations": [
            "Sparse matching probes validate only these sampled Wave1 addresses.",
            "A matching probe does not prove the complete IC20 image or board-level CPU decode.",
            "The 0x400000 CS1x host base and Area-2 stride remain candidates until measured.",
            "Status is recorded raw; physical busy timing and access-control semantics remain uncharacterized.",
            "Do not read candidate IC21 addresses until the Wave1 probe passes on the physical board.",
        ],
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=pathlib.Path,
                        help="JSON capture produced by a separate diagnostic")
    parser.add_argument("--golden", type=pathlib.Path, default=DEFAULT_GOLDEN)
    parser.add_argument("--reference-wave1", type=pathlib.Path,
                        help="optional local 4-MiB Wave1 reference image")
    parser.add_argument("--json-out", type=pathlib.Path)
    args = parser.parse_args()
    try:
        capture = json.loads(args.capture.read_text(encoding="utf-8"))
        report = verify_capture(
            capture,
            golden_path=args.golden,
            reference_path=args.reference_wave1,
        )
    except (OSError, json.JSONDecodeError, ProbeCaptureError) as exc:
        parser.error(str(exc))

    rendered = json.dumps(report, indent=2) + "\n"
    if args.json_out:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(rendered, encoding="utf-8")
    print(rendered, end="")
    return 0 if report["comparison"]["all_reference_probe_bytes_match"] else 2


if __name__ == "__main__":
    raise SystemExit(main())
