#!/usr/bin/env python3
"""End-to-end tests for the portable C++ CS1x Wave ROM audit CLI."""

from __future__ import annotations

import argparse
import hashlib
import json
import subprocess
import sys
import tempfile
import unittest
import zlib
from pathlib import Path


IC20_BYTES = 0x400000
IC21_BYTES = 0x080000


def write_sparse_zero_file(path: Path, size: int) -> None:
    with path.open("wb") as output:
        output.truncate(size)


def zero_file_hashes(size: int) -> tuple[str, str]:
    # Chunk the input so the test does not allocate an additional 4 MiB buffer.
    crc = 0
    sha = hashlib.sha256()
    zeros = bytes(64 * 1024)
    remaining = size
    while remaining:
        chunk = zeros[: min(len(zeros), remaining)]
        crc = zlib.crc32(chunk, crc)
        sha.update(chunk)
        remaining -= len(chunk)
    return f"{crc & 0xffffffff:08x}", sha.hexdigest()


class WaveRomAuditCliTests(unittest.TestCase):
    executable: Path

    @classmethod
    def setUpClass(cls) -> None:
        if not cls.executable.is_file():
            raise SystemExit(f"CLI executable does not exist: {cls.executable}")

    def run_cli(self, *arguments: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [str(self.executable), *arguments],
            check=False,
            capture_output=True,
            text=True,
        )

    def test_two_physical_chip_images_emit_valid_json_and_digests(self) -> None:
        with tempfile.TemporaryDirectory(prefix="cs1x-rom-audit-") as folder:
            root = Path(folder)
            ic20 = root / "ic20-zero.bin"
            ic21 = root / "ic21-zero.bin"
            write_sparse_zero_file(ic20, IC20_BYTES)
            write_sparse_zero_file(ic21, IC21_BYTES)

            result = self.run_cli("--ic20", str(ic20), "--ic21", str(ic21))
            self.assertEqual(result.returncode, 0, result.stderr)
            report = json.loads(result.stdout)

            self.assertEqual(report["schema"], "cs1x-wave-rom-audit-v1")
            self.assertEqual(report["digest_scope"], "byte_identity_only")
            self.assertIs(report["dump_authenticity_verified"], False)
            self.assertIs(report["swp00_address_map_verified"], False)

            chips = {entry["reference"]: entry for entry in report["roms"]}
            self.assertEqual(set(chips), {"IC20", "IC21"})
            for reference, expected_size, part, yamaha in (
                ("IC20", IC20_BYTES, "MX23C3210MC-12", "XR709A00"),
                ("IC21", IC21_BYTES, "MSM534021B", "XS291A00"),
            ):
                entry = chips[reference]
                expected_crc, expected_sha = zero_file_hashes(expected_size)
                self.assertIs(entry["loaded"], True)
                self.assertEqual(entry["actual_bytes"], expected_size)
                self.assertEqual(entry["capacity_bytes"], expected_size)
                self.assertEqual(entry["part_marking"], part)
                self.assertEqual(entry["yamaha_part_number"], yamaha)
                self.assertEqual(entry["crc32"], expected_crc)
                self.assertEqual(entry["sha256"], expected_sha)

    def test_one_chip_is_allowed_and_other_is_reported_unloaded(self) -> None:
        with tempfile.TemporaryDirectory(prefix="cs1x-rom-audit-") as folder:
            ic21 = Path(folder) / "ic21-zero.bin"
            write_sparse_zero_file(ic21, IC21_BYTES)
            result = self.run_cli("--ic21", str(ic21))
            self.assertEqual(result.returncode, 0, result.stderr)
            report = json.loads(result.stdout)
            chips = {entry["reference"]: entry for entry in report["roms"]}
            self.assertIs(chips["IC21"]["loaded"], True)
            self.assertIs(chips["IC20"]["loaded"], False)
            self.assertIsNone(chips["IC20"]["sha256"])

    def test_wrong_capacity_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory(prefix="cs1x-rom-audit-") as folder:
            invalid = Path(folder) / "short.bin"
            invalid.write_bytes(b"not-a-rom")
            result = self.run_cli("--ic20", str(invalid))
            self.assertEqual(result.returncode, 2)
            self.assertIn("expected 4194304 bytes, got 9", result.stderr)

    def test_oversized_image_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory(prefix="cs1x-rom-audit-") as folder:
            oversized = Path(folder) / "oversized.bin"
            write_sparse_zero_file(oversized, IC20_BYTES + 1)
            result = self.run_cli("--ic20", str(oversized))
            self.assertEqual(result.returncode, 2)
            self.assertIn("expected 4194304 bytes, got more than expected", result.stderr)

    def test_missing_image_argument_is_rejected(self) -> None:
        result = self.run_cli()
        self.assertEqual(result.returncode, 2)
        self.assertIn("provide at least one of --ic20 or --ic21", result.stderr)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--exe", required=True, type=Path)
    args, unittest_arguments = parser.parse_known_args()
    sys.argv = [sys.argv[0], *unittest_arguments]
    WaveRomAuditCliTests.executable = args.exe.resolve()
    unittest.main(verbosity=2)
