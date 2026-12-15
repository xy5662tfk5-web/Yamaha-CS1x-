#!/usr/bin/env python3
from __future__ import annotations

import hashlib
import pathlib
import sys
import tempfile
import unittest
import zipfile
import zlib
from unittest.mock import patch

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import audit_mu50_wave_rom_pair as audit


def make_mu50_zip(path: pathlib.Path, first: bytes, second: bytes,
                  *, names: tuple[str, str] | None = None) -> None:
    names = names or ("xq057c0.ic18", "xq058c0.ic19")
    with zipfile.ZipFile(path, "w", compression=zipfile.ZIP_STORED) as archive:
        archive.writestr(names[0], first)
        archive.writestr(names[1], second)


class Mu50WaveRomPairAuditTests(unittest.TestCase):
    def test_reads_two_members_in_mame_address_order_and_reports_hashes(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            first = bytes([0x11]) * audit.CHIP_BYTES
            second = bytes([0x22]) * audit.CHIP_BYTES
            archive = root / "mu50.zip"
            make_mu50_zip(archive, first, second)

            expected = first + second
            report = audit.audit_mu50_archive(archive)
            self.assertEqual(report["combined"]["size_bytes"], audit.COMBINED_BYTES)
            self.assertEqual(report["combined"]["crc32"],
                             f"{zlib.crc32(expected) & 0xffffffff:08x}")
            self.assertEqual(report["combined"]["sha1"], hashlib.sha1(expected).hexdigest())
            self.assertEqual(report["combined"]["sha256"], hashlib.sha256(expected).hexdigest())
            self.assertEqual(report["members"][0]["offset"], "0x000000")
            self.assertEqual(report["members"][1]["offset"], "0x200000")
            self.assertFalse(report["matches_mame_mu10_wave_rom1_reference"])
            self.assertFalse(report["cs1x_ic20_candidate"]["direct_physical_cs1x_dump"])

    def test_reports_exact_known_reference_match(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            first = bytes([0x33]) * audit.CHIP_BYTES
            second = bytes([0x44]) * audit.CHIP_BYTES
            joined = first + second
            archive = root / "mu50.zip"
            make_mu50_zip(archive, first, second)
            synthetic_reference = {
                "filename": "test-reference",
                "size_bytes": audit.COMBINED_BYTES,
                "crc32": f"{zlib.crc32(joined) & 0xffffffff:08x}",
                "sha1": hashlib.sha1(joined).hexdigest(),
            }
            with patch.object(audit, "MAME_MU10_REFERENCE", synthetic_reference):
                report = audit.audit_mu50_archive(archive)
            self.assertTrue(report["matches_mame_mu10_wave_rom1_reference"])
            self.assertEqual(
                report["interpretation"],
                "exact-byte-match-to-MAME-MU10-xr709a0.ic11",
            )

    def test_writes_combined_wave_rom_without_modifying_archive(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            first = bytes([0xA1]) * audit.CHIP_BYTES
            second = bytes([0xB2]) * audit.CHIP_BYTES
            archive = root / "mu50.zip"
            output = root / "combined.bin"
            make_mu50_zip(archive, first, second)
            before = archive.read_bytes()

            report = audit.audit_mu50_archive(archive, output_bin=output)
            self.assertEqual(output.stat().st_size, audit.COMBINED_BYTES)
            self.assertEqual(output.read_bytes(), first + second)
            self.assertEqual(archive.read_bytes(), before)
            self.assertEqual(report["output_binary"], str(output.resolve()))

    def test_missing_rom_member_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            archive = pathlib.Path(tmp) / "missing.zip"
            make_mu50_zip(
                archive, bytes(audit.CHIP_BYTES), bytes(audit.CHIP_BYTES),
                names=("not-xq057c0.ic18", "xq058c0.ic19"),
            )
            with self.assertRaisesRegex(ValueError, "does not contain xq057c0.ic18"):
                audit.audit_mu50_archive(archive)

    def test_duplicate_basename_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            archive = pathlib.Path(tmp) / "duplicate.zip"
            with zipfile.ZipFile(archive, "w", compression=zipfile.ZIP_STORED) as z:
                z.writestr("a/xq057c0.ic18", bytes(audit.CHIP_BYTES))
                z.writestr("b/xq057c0.ic18", bytes(audit.CHIP_BYTES))
                z.writestr("xq058c0.ic19", bytes(audit.CHIP_BYTES))
            with self.assertRaisesRegex(ValueError, "ambiguous pair entries"):
                audit.audit_mu50_archive(archive)

    def test_wrong_member_size_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            archive = pathlib.Path(tmp) / "short.zip"
            make_mu50_zip(archive, b"short", bytes(audit.CHIP_BYTES))
            with self.assertRaisesRegex(ValueError, "must be exactly 0x200000"):
                audit.audit_mu50_archive(archive)

    def test_existing_output_requires_force(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            archive = root / "mu50.zip"
            output = root / "combined.bin"
            make_mu50_zip(archive, bytes(audit.CHIP_BYTES), bytes(audit.CHIP_BYTES))
            output.write_bytes(b"preserve")
            with self.assertRaises(FileExistsError):
                audit.audit_mu50_archive(archive, output_bin=output)
            self.assertEqual(output.read_bytes(), b"preserve")

    def test_accepts_qs300_eos_b900_rom_member_aliases(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            first = bytes([0x51]) * audit.CHIP_BYTES
            second = bytes([0x62]) * audit.CHIP_BYTES
            archive = root / "qs300.zip"
            make_mu50_zip(
                archive, first, second,
                names=("xq057c0.ic10", "xq058c0.ic11"),
            )
            joined = first + second
            expected = {
                "filename": "synthetic-reference",
                "size_bytes": audit.COMBINED_BYTES,
                "crc32": f"{zlib.crc32(joined) & 0xffffffff:08x}",
                "sha1": hashlib.sha1(joined).hexdigest(),
            }
            with patch.object(audit, "MAME_MU10_REFERENCE", expected):
                report = audit.audit_mu50_archive(archive)

            self.assertTrue(report["matches_mame_mu10_wave_rom1_reference"])
            self.assertEqual(report["members"][0]["archive_member"], "xq057c0.ic10")
            self.assertEqual(report["members"][1]["archive_member"], "xq058c0.ic11")
            self.assertEqual(report["members"][0]["offset"], "0x000000")
            self.assertEqual(report["members"][1]["offset"], "0x200000")
            self.assertIn("QS300_EOS_B900", report["accepted_machine_layouts"])

    def test_wave_rom2_is_explicitly_not_part_of_this_pair(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            archive = pathlib.Path(tmp) / "mu50.zip"
            make_mu50_zip(archive, bytes(audit.CHIP_BYTES), bytes(audit.CHIP_BYTES))
            report = audit.audit_mu50_archive(archive)
            self.assertFalse(report["wave_rom2"]["included_in_this_mu50_wave_pair"])
            self.assertEqual(report["wave_rom2"]["expected_bytes"], 0x080000)


if __name__ == "__main__":
    unittest.main(verbosity=2)
