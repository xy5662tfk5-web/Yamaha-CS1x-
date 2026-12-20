#!/usr/bin/env python3
"""Audit Yamaha MU50/QS300 two-chip SWP00 waveform ROM pairs against MU10.

MAME uses xq057c0.ic18 + xq058c0.ic19 in MU50 and xq057c0.ic10 +
xq058c0.ic11 in QS300/EOS B900. Both ordered pairs are placed at offsets
0 and 0x200000 in a 4 MiB SWP00 region and can be checked against the
published MU10 xr709a0.ic11 digest.

This tool does not download, modify, or redistribute any archive input.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import pathlib
import sys
import zipfile
import zlib
from typing import Any

CHIP_BYTES = 0x200000
COMBINED_BYTES = 0x400000
MAME_MU10_REFERENCE = {
    "filename": "xr709a0.ic11",
    "size_bytes": COMBINED_BYTES,
    "crc32": "4261c0bc",
    "sha1": "5286b933976f9e3a9ca82523b8d591b616cf9479",
}
MEMBERS = (
    {
        "filenames": ("xq057c0.ic18", "xq057c0.ic10"),
        "offset": 0x000000,
        "yamaha_reference": "XQ057C0",
    },
    {
        "filenames": ("xq058c0.ic19", "xq058c0.ic11"),
        "offset": 0x200000,
        "yamaha_reference": "XQ058C0",
    },
)


def digest_bytes(data: bytes) -> dict[str, Any]:
    return {
        "size_bytes": len(data),
        "crc32": f"{zlib.crc32(data) & 0xFFFFFFFF:08x}",
        "sha1": hashlib.sha1(data).hexdigest(),
        "sha256": hashlib.sha256(data).hexdigest(),
    }


def find_member(
    archive: zipfile.ZipFile, accepted_basenames: tuple[str, ...]
) -> zipfile.ZipInfo:
    accepted = {name.lower() for name in accepted_basenames}
    matches = [
        info for info in archive.infolist()
        if not info.is_dir()
        and pathlib.PurePosixPath(info.filename).name.lower() in accepted
    ]
    if not matches:
        choices = " or ".join(accepted_basenames)
        raise ValueError(f"Yamaha SWP00 archive does not contain {choices}")
    if len(matches) != 1:
        names = ", ".join(info.filename for info in matches)
        raise ValueError(f"Yamaha SWP00 archive contains ambiguous pair entries: {names}")
    info = matches[0]
    if info.file_size != CHIP_BYTES:
        raise ValueError(
            f"{info.filename} must be exactly 0x{CHIP_BYTES:X} bytes; got {info.file_size}"
        )
    return info


def audit_mu50_archive(
    archive_path: pathlib.Path,
    *,
    output_bin: pathlib.Path | None = None,
    force: bool = False,
) -> dict[str, Any]:
    archive_path = archive_path.resolve()
    if not archive_path.is_file():
        raise FileNotFoundError(f"Yamaha SWP00 ROM archive not found: {archive_path}")
    if not zipfile.is_zipfile(archive_path):
        raise ValueError(f"Input is not a ZIP archive: {archive_path}")

    if output_bin is not None:
        output_bin = output_bin.resolve()
        if output_bin == archive_path:
            raise ValueError("Combined output path must not overwrite the input archive")
        if output_bin.exists() and not force:
            raise FileExistsError(
                f"Output already exists (use --force to replace it): {output_bin}"
            )
        output_bin.parent.mkdir(parents=True, exist_ok=True)

    member_reports = []
    combined = bytearray()
    with zipfile.ZipFile(archive_path, "r") as archive:
        for member_spec in MEMBERS:
            info = find_member(archive, member_spec["filenames"])
            payload = archive.read(info)  # zipfile also verifies the member CRC.
            actual = digest_bytes(payload)
            combined.extend(payload)
            member_reports.append({
                "archive_member": info.filename,
                "accepted_mame_names": list(member_spec["filenames"]),
                "offset": f"0x{member_spec['offset']:06x}",
                "expected_bytes": CHIP_BYTES,
                "actual": actual,
            })

    if len(combined) != COMBINED_BYTES:
        raise ValueError(
            f"Combined Yamaha SWP00 waveform data must be 0x{COMBINED_BYTES:X} bytes; "
            f"got {len(combined)}"
        )

    combined_digest = digest_bytes(bytes(combined))
    matches = (
        combined_digest["size_bytes"] == MAME_MU10_REFERENCE["size_bytes"]
        and combined_digest["crc32"] == MAME_MU10_REFERENCE["crc32"]
        and combined_digest["sha1"] == MAME_MU10_REFERENCE["sha1"]
    )

    if output_bin is not None:
        output_bin.write_bytes(combined)

    return {
        "schema": "yamaha-swp00-wave-rom-pair-audit-v2",
        "input_archive": str(archive_path),
        "accepted_machine_layouts": {
            "MU50": ["xq057c0.ic18 at 0x000000", "xq058c0.ic19 at 0x200000"],
            "QS300_EOS_B900": ["xq057c0.ic10 at 0x000000", "xq058c0.ic11 at 0x200000"],
        },
        "mame_layout": "4 MiB SWP00 region: first XQ057C0 2-MiB chip at 0x000000, second XQ058C0 2-MiB chip at 0x200000",
        "members": member_reports,
        "combined": combined_digest,
        "mame_mu10_reference": MAME_MU10_REFERENCE,
        "matches_mame_mu10_wave_rom1_reference": matches,
        "interpretation": (
            "exact-byte-match-to-MAME-MU10-xr709a0.ic11"
            if matches else
            "not-an-exact-match-to-MAME-MU10-xr709a0.ic11"
        ),
        "cs1x_ic20_candidate": {
            "yamaha_part_number": "XR709A00",
            "physical_marking": "MX23C3210MC-12",
            "candidate_strength": (
                "high-confidence-reference-candidate"
                if matches else "unconfirmed"
            ),
            "direct_physical_cs1x_dump": False,
            "caution": (
                "The hash match establishes that this MU50 pair equals the "
                "MAME MU10 reference. CS1x IC20 has the same Yamaha part number "
                "and mask-ROM marking, but only a physical CS1x IC20 read can "
                "establish identity for the specific CS1x board."
            ),
        },
        "wave_rom2": {
            "cs1x_target_part_number": "XS291A00",
            "cs1x_target_marking": "MSM534021B",
            "expected_bytes": 0x080000,
            "included_in_this_mu50_wave_pair": False,
            "status": "not-found-in-this-mu50-waveform-region",
        },
        "output_binary": str(output_bin) if output_bin is not None else None,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("yamaha_zip", type=pathlib.Path, help="MAME Yamaha MU50 or QS300/EOS B900 ROM ZIP archive")
    parser.add_argument("--write-combined", type=pathlib.Path,
                        help="optional path to write the ordered 4 MiB SWP00 image")
    parser.add_argument("--force", action="store_true",
                        help="allow replacing an existing --write-combined output")
    parser.add_argument("--json", type=pathlib.Path,
                        help="optional path to write the JSON audit report")
    args = parser.parse_args()

    try:
        report = audit_mu50_archive(
            args.yamaha_zip,
            output_bin=args.write_combined,
            force=args.force,
        )
    except (OSError, ValueError, zipfile.BadZipFile) as exc:
        parser.error(str(exc))

    rendered = json.dumps(report, indent=2)
    print(rendered)
    if args.json is not None:
        args.json.write_text(rendered + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
