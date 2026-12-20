#!/usr/bin/env python3
"""Audit and optionally extract every region in the MAME Yamaha QS300 ROM set.

ROM bytes remain user-supplied. The tool verifies exact MAME member identities,
applies ROM_LOAD16_WORD_SWAP only to the two H8 CPU regions, preserves the
sequential SWP00 Wave ROM bytes, and never substitutes one region for another.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import pathlib
import sys
import zipfile
import zlib


MAME_DRIVER = "src/mame/yamaha/ymqs300.cpp"
MAME_DRIVER_URL = f"https://github.com/mamedev/mame/blob/master/{MAME_DRIVER}"


def digest(data: bytes) -> dict:
    return {
        "size_bytes": len(data),
        "crc32": f"{zlib.crc32(data) & 0xFFFFFFFF:08X}",
        "sha1": hashlib.sha1(data).hexdigest(),
        "sha256": hashlib.sha256(data).hexdigest(),
    }


def word_swap_16(data: bytes) -> bytes:
    if len(data) % 2:
        raise ValueError("ROM_LOAD16_WORD_SWAP image must have an even byte length")
    output = bytearray(len(data))
    output[0::2] = data[1::2]
    output[1::2] = data[0::2]
    return bytes(output)


# Each raw member fingerprint is taken from MAME's QS300 ROM_START declaration.
# Offsets and transforms mirror the driver exactly; no speculative board mapping.
ROM_LAYOUT = {
    "maincpu": {
        "region_size": 0x200000,
        "region_declaration": "ROM_REGION(0x200000, maincpu, 0)",
        "loads": [
            {
                "member": "xq055e0.ic04", "offset": 0x000000, "size": 0x100000,
                "crc32": "ABDBCC1F",
                "sha1": "998c3cd5b14d407cb0e1fcdea9a9f585cf73fe5a",
                "load": "ROM_LOAD16_WORD_SWAP",
            },
            {
                "member": "xq320e0.ic24", "offset": 0x100000, "size": 0x100000,
                "crc32": "5FE1A151",
                "sha1": "7e06716795fdd24e33a922a1f3fe77e6082b2abb",
                "load": "ROM_LOAD16_WORD_SWAP",
            },
        ],
    },
    "subcpu": {
        "region_size": 0x080000,
        "region_declaration": "ROM_REGION(0x80000, subcpu, 0)",
        "loads": [
            {
                "member": "xq056e0.ic09", "offset": 0, "size": 0x080000,
                "crc32": "FF0ED0F9",
                "sha1": "be80b5e7c701db708e435c2c825d562cf20a284e",
                "load": "ROM_LOAD16_WORD_SWAP",
            },
        ],
    },
    "swp00": {
        "region_size": 0x400000,
        "region_declaration": "ROM_REGION16_LE(0x400000, swp00, 0)",
        "loads": [
            {
                "member": "xq057c0.ic10", "offset": 0, "size": 0x200000,
                "crc32": "D4ADBC7E",
                "sha1": "32f653c7644d060f5a6d63a435ae3a7412386d92",
                "load": "ROM_LOAD",
            },
            {
                "member": "xq058c0.ic11", "offset": 0x200000, "size": 0x200000,
                "crc32": "7B68F475",
                "sha1": "adf68689b4842ec5bc9b0ea1bb99cf66d2dec4de",
                "load": "ROM_LOAD",
            },
        ],
    },
    "lcd_cgrom": {
        "region_size": 0x000400,
        "region_declaration": "ROM_REGION(0x400, vs254300:cgrom, 0)",
        "loads": [
            {
                "member": "t6963c_0101.bin", "offset": 0, "size": 0x400,
                "crc32": "547D118B",
                "sha1": "0dd3e3acd3d47e6ece644c98c390fc86587373e9",
                "load": "ROM_LOAD",
            },
        ],
    },
}


class Qs300RomAuditError(ValueError):
    pass


def _archive_members(path: pathlib.Path) -> tuple[zipfile.ZipFile, dict[str, str]]:
    if not path.is_file():
        raise Qs300RomAuditError(f"QS300 ROM archive does not exist: {path}")
    try:
        archive = zipfile.ZipFile(path)
    except (OSError, zipfile.BadZipFile) as exc:
        raise Qs300RomAuditError(f"Cannot open QS300 ROM ZIP: {exc}") from exc

    names: dict[str, str] = {}
    duplicates: set[str] = set()
    for member in archive.namelist():
        basename = member.rsplit("/", 1)[-1].lower()
        if not basename:
            continue
        if basename in names and names[basename] != member:
            duplicates.add(basename)
        else:
            names[basename] = member
    if duplicates:
        archive.close()
        raise Qs300RomAuditError(
            "Archive contains duplicate ROM basenames: " + ", ".join(sorted(duplicates))
        )
    return archive, names


def audit_qs300_rom_set(
    path: pathlib.Path,
    output_dir: pathlib.Path | None = None,
) -> dict:
    """Verify all MAME QS300 members and optionally write normalized region images."""
    archive, names = _archive_members(path)
    region_images: dict[str, bytes] = {}
    report_regions: dict[str, dict] = {}
    try:
        expected_members = {
            load["member"].lower()
            for spec in ROM_LAYOUT.values()
            for load in spec["loads"]
        }
        missing = sorted(expected_members - set(names))
        if missing:
            raise Qs300RomAuditError(
                "QS300 archive is incomplete; missing: " + ", ".join(missing)
            )

        for region_name, spec in ROM_LAYOUT.items():
            image = bytearray(spec["region_size"])
            occupied = bytearray(spec["region_size"])
            loads_report = []
            for load in spec["loads"]:
                member_name = load["member"]
                raw = archive.read(names[member_name.lower()])
                actual = digest(raw)
                if len(raw) != load["size"]:
                    raise Qs300RomAuditError(
                        f"{member_name}: expected {load['size']:#x} bytes, got {len(raw):#x}"
                    )
                if actual["crc32"] != load["crc32"] or actual["sha1"].lower() != load["sha1"].lower():
                    raise Qs300RomAuditError(
                        f"{member_name}: MAME fingerprint mismatch "
                        f"(CRC32 {actual['crc32']}, SHA-1 {actual['sha1']})"
                    )

                if load["load"] == "ROM_LOAD16_WORD_SWAP":
                    normalized = word_swap_16(raw)
                    normalization = "16-bit byte-pair swap, as declared by MAME"
                elif load["load"] == "ROM_LOAD":
                    normalized = raw
                    normalization = "unchanged sequential bytes, as declared by MAME"
                else:
                    raise Qs300RomAuditError(
                        f"{member_name}: unsupported MAME load operation {load['load']}"
                    )

                start = load["offset"]
                end = start + len(normalized)
                if start < 0 or end > spec["region_size"]:
                    raise Qs300RomAuditError(
                        f"{member_name}: load exceeds {region_name} region bounds"
                    )
                if any(occupied[start:end]):
                    raise Qs300RomAuditError(
                        f"{member_name}: load overlaps another member in {region_name}"
                    )
                image[start:end] = normalized
                occupied[start:end] = b"\x01" * len(normalized)
                loads_report.append({
                    "member": member_name,
                    "offset": f"0x{start:06X}",
                    "size_bytes": len(raw),
                    "load_operation": load["load"],
                    "normalization": normalization,
                    "raw_fingerprint": actual,
                    "loaded_fingerprint": digest(normalized),
                })

            if not all(occupied):
                first_gap = occupied.find(0)
                raise Qs300RomAuditError(
                    f"{region_name}: MAME loads leave an unmapped region byte at {first_gap:#x}"
                )
            region_bytes = bytes(image)
            region_images[region_name] = region_bytes
            report_regions[region_name] = {
                "region_size": spec["region_size"],
                "region_declaration": spec["region_declaration"],
                "image_fingerprint": digest(region_bytes),
                "loads": loads_report,
            }
    finally:
        archive.close()

    pitch_curve = None
    meg_register_tables = None
    meg_effect_parameter_maps = None
    # The normalized SubCPU region also contains pitch and DSP/MEG lookup data.
    # Run all model-specific extractors against this exact, already-audited
    # region so the resulting evidence remains bound to the same source ZIP.
    if len(region_images.get("subcpu", b"")) == 0x80000:
        try:
            from extract_qs300_awm2_tables import extract_pitch_curve
            from extract_qs300_meg_tables import extract as extract_meg_register_tables
            from extract_qs300_meg_effect_parameter_maps import (
                extract as extract_meg_effect_parameter_maps,
            )
            subcpu_source = {
                "member": "xq056e0.ic09",
                "raw": report_regions["subcpu"]["loads"][0]["raw_fingerprint"],
                "normalized_sha256": report_regions["subcpu"]["image_fingerprint"]["sha256"],
            }
            pitch_curve = extract_pitch_curve(region_images["subcpu"])
            meg_register_tables = extract_meg_register_tables(
                region_images["subcpu"], subcpu_source
            )
            meg_effect_parameter_maps = extract_meg_effect_parameter_maps(
                region_images["subcpu"], subcpu_source
            )
        except (ImportError, ValueError) as exception:
            raise Qs300RomAuditError(
                f"QS300 SubCPU pitch/MEG ROM-table verification failed: {exception}"
            ) from exception

    report = {
        "format": "YAMAHA_QS300_MAME_ROM_SET_AUDIT_V1",
        "status": "all MAME QS300 ROM members verified",
        "source_archive": path.name,
        "mame_driver": MAME_DRIVER,
        "mame_driver_url": MAME_DRIVER_URL,
        "region_order": ["maincpu", "subcpu", "swp00", "lcd_cgrom"],
        "regions": report_regions,
        "pitch_curve": pitch_curve,
        "meg_register_index_tables": meg_register_tables,
        "meg_effect_parameter_maps": meg_effect_parameter_maps,
        "model_boundary": (
            "QS300 MAME ROM regions only. This report does not prove CS1x IC15/IC20/IC21 "
            "identity, CS1x board wiring, or a CS1x SWP00 host/sample bus address."
        ),
        "extraction": {
            "performed": output_dir is not None,
            "normalization": {
                "maincpu": "ROM_LOAD16_WORD_SWAP per 1-MiB chip",
                "subcpu": "ROM_LOAD16_WORD_SWAP",
                "swp00": "ROM_LOAD sequential; two 2-MiB chips, no byte-pair swap",
                "lcd_cgrom": "ROM_LOAD unchanged bytes",
            },
        },
    }

    if output_dir is not None:
        output_dir.mkdir(parents=True, exist_ok=True)
        filenames = {
            "maincpu": "maincpu.bin",
            "subcpu": "subcpu.bin",
            "swp00": "wave1.bin",
            "lcd_cgrom": "lcd-cgrom.bin",
        }
        for region_name, data in region_images.items():
            (output_dir / filenames[region_name]).write_bytes(data)
        report["extraction"]["output_dir"] = str(output_dir)
        (output_dir / "romset-audit.json").write_text(
            json.dumps(report, indent=2) + "\n", encoding="utf-8"
        )

    return report


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Verify and optionally extract every region in a MAME QS300 ROM set"
    )
    parser.add_argument("romset", type=pathlib.Path, help="user-supplied qs300.zip")
    parser.add_argument("--output-dir", type=pathlib.Path,
                        help="optional directory for normalized CPU/Wave/LCD region images")
    parser.add_argument("--json-out", type=pathlib.Path,
                        help="optional path for the JSON audit report")
    args = parser.parse_args(argv)

    try:
        report = audit_qs300_rom_set(args.romset, args.output_dir)
    except (Qs300RomAuditError, OSError, ValueError) as exc:
        print(f"QS300 ROM audit failed: {exc}", file=sys.stderr)
        return 1

    rendered = json.dumps(report, indent=2) + "\n"
    if args.json_out:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(rendered, encoding="utf-8")
    print(rendered, end="")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
