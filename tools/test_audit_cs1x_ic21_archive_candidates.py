import io
import pathlib
import tempfile
import unittest
import zipfile

from tools.audit_cs1x_ic21_archive_candidates import scan_inputs


def make_zip(path: pathlib.Path, members: dict[str, bytes]) -> None:
    with zipfile.ZipFile(path, "w", compression=zipfile.ZIP_DEFLATED) as archive:
        for name, payload in members.items():
            archive.writestr(name, payload)


class Ic21ArchiveCandidateTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self.temp.name)
        self.wave_bytes = bytes(range(256)) * 2048
        self.assertEqual(len(self.wave_bytes), 512 * 1024)

    def tearDown(self):
        self.temp.cleanup()

    def test_named_nonuniform_ic21_member_is_only_unverified_candidate(self):
        archive_path = self.root / "candidate.zip"
        make_zip(archive_path, {"IC21_MSM534021B.bin": self.wave_bytes})

        report = scan_inputs([archive_path])
        self.assertEqual(report["summary"]["verified_physical_ic21_dumps"], 0)
        self.assertEqual(
            report["candidates"][0]["classification"],
            "named_ic21_candidate_unverified",
        )
        self.assertEqual(
            report["candidates"][0]["fingerprint"]["size_bytes"],
            512 * 1024,
        )
        self.assertEqual(
            report["candidates"][0]["fingerprint"]["unique_byte_values"],
            256,
        )

    def test_explicit_placeholder_is_not_promoted(self):
        archive_path = self.root / "placeholder.zip"
        make_zip(archive_path, {
            "wave2-not-dumped-placeholder.bin": b"\xff" * (512 * 1024)
        })

        report = scan_inputs([archive_path])
        self.assertEqual(
            report["candidates"][0]["classification"],
            "explicit_placeholder_or_padding",
        )

    def test_uniform_raw_file_is_rejected_as_placeholder(self):
        raw_path = self.root / "unknown.bin"
        raw_path.write_bytes(b"\x00" * (512 * 1024))

        report = scan_inputs([raw_path])
        self.assertEqual(
            report["candidates"][0]["classification"],
            "uniform_fill_placeholder",
        )
        self.assertEqual(
            report["candidates"][0]["fingerprint"]["uniform_fill"],
            "0x00",
        )

    def test_known_mu50_bios_name_is_excluded(self):
        archive_path = self.root / "mu50.zip"
        make_zip(archive_path, {"xq332e0.bin": self.wave_bytes})

        report = scan_inputs([archive_path])
        self.assertEqual(
            report["candidates"][0]["classification"],
            "known_mu50_cpu_firmware",
        )

    def test_nested_zip_is_scanned_recursively(self):
        inner = io.BytesIO()
        with zipfile.ZipFile(inner, "w", compression=zipfile.ZIP_DEFLATED) as archive:
            archive.writestr("unknown_audio.bin", self.wave_bytes)

        outer_path = self.root / "outer.zip"
        make_zip(outer_path, {"runtime/nested.zip": inner.getvalue()})

        report = scan_inputs([outer_path])
        self.assertEqual(len(report["candidates"]), 1)
        self.assertEqual(
            report["candidates"][0]["classification"],
            "unclassified_512k_member",
        )
        self.assertGreaterEqual(
            len(report["candidates"][0]["archive_chain"]), 2
        )

    def test_named_ic21_wrong_size_is_reported(self):
        archive_path = self.root / "wrong-size.zip"
        make_zip(archive_path, {"IC21.bin": b"\x12" * 1024})

        report = scan_inputs([archive_path])
        self.assertEqual(
            report["candidates"][0]["classification"],
            "named_ic21_size_mismatch",
        )

    def test_ordinary_512k_file_is_not_assumed_to_be_ic21(self):
        archive_path = self.root / "generic.zip"
        make_zip(archive_path, {"memory.bin": self.wave_bytes})

        report = scan_inputs([archive_path])
        self.assertEqual(
            report["candidates"][0]["classification"],
            "unclassified_512k_member",
        )


if __name__ == "__main__":
    unittest.main()
