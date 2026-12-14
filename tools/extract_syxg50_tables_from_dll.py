#!/usr/bin/env python3
"""Extract the two Yamaha S-YXG50 TBL resources from a user-supplied PE DLL.

This tool only extracts resources. It never decrypts, rewrites, or patches Yamaha
data. It requires the third-party 'pefile' package:
    python3 -m pip install pefile
    python3 tools/extract_syxg50_tables_from_dll.py /path/to/syxg50.dll --out-dir extracted

The DLL and extracted resources remain local; none are written to the repository.
"""
from __future__ import annotations

import argparse
import json
import struct
import zlib
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable


KNOWN_PAIRS = {
    (0xB23C8878, 0xBC2AA577): "S-YXG50 2 MiB encrypted reference",
    (0x32919DF0, 0x10F63E24): "S-YXG50 4.1 MiB decoded reference",
}


@dataclass(frozen=True)
class PeResource:
    name: str
    data: bytes
    loaded_address: int | None = None


@dataclass(frozen=True)
class TableHeader:
    header_text: str
    wave_filename: str
    decoded_flag: int
    segment_lengths: tuple[int, ...]


def crc32(data: bytes) -> int:
    return zlib.crc32(data) & 0xFFFFFFFF


def parse_table_header(data: bytes) -> TableHeader:
    """Validate an SXGBIN21/41-style table header and its 17-segment lengths."""
    if len(data) < 0x64:
        raise ValueError("resource is shorter than the 0x64-byte table header")

    try:
        header_text = data[:0x10].split(b"\0", 1)[0].decode("ascii")
        wave_filename = data[0x10:0x20].split(b"\0", 1)[0].decode("ascii")
    except UnicodeDecodeError as exc:
        raise ValueError("table header contains non-ASCII names") from exc

    if not header_text or not wave_filename:
        raise ValueError("table header or associated waveform filename is empty")

    lengths = struct.unpack("<17I", data[0x20:0x64])
    expected_size = 0x64 + sum(lengths)
    if expected_size != len(data):
        raise ValueError(
            f"17 segment lengths imply {expected_size} bytes, resource has {len(data)}"
        )

    return TableHeader(
        header_text=header_text,
        wave_filename=wave_filename,
        decoded_flag=data[0x1F],
        segment_lengths=tuple(lengths),
    )


def find_resource_pair(resources: Iterable[PeResource]) -> tuple[PeResource, PeResource, TableHeader]:
    """Find a table resource and the waveform resource named by its header."""
    items = list(resources)
    by_name: dict[str, list[PeResource]] = {}
    for item in items:
        by_name.setdefault(item.name.casefold(), []).append(item)

    matches = []
    for table in items:
        try:
            header = parse_table_header(table.data)
        except ValueError:
            continue
        wave_candidates = by_name.get(header.wave_filename.casefold(), [])
        for wave in wave_candidates:
            if wave is not table:
                matches.append((table, wave, header))

    # PE files may contain resource-language duplicates. Collapse only exact
    # data/name duplicates; do not silently choose between different tables.
    unique = {}
    for table, wave, header in matches:
        key = (table.name.casefold(), crc32(table.data), wave.name.casefold(), crc32(wave.data))
        unique[key] = (table, wave, header)

    if not unique:
        raise ValueError("no TBL resource with a matching waveform resource was found")
    if len(unique) != 1:
        names = ", ".join(
            f"{t.name} -> {w.name}" for t, w, _ in unique.values()
        )
        raise ValueError(f"multiple TBL/resource pairs found; refusing to guess: {names}")
    return next(iter(unique.values()))


def read_pe_resources(dll_path: Path) -> list[PeResource]:
    try:
        import pefile  # type: ignore
    except ImportError as exc:
        raise RuntimeError(
            "Missing dependency 'pefile'. Install it with: python3 -m pip install pefile"
        ) from exc

    pe = pefile.PE(str(dll_path), fast_load=False)
    if not hasattr(pe, "DIRECTORY_ENTRY_RESOURCE"):
        raise ValueError(f"{dll_path} has no PE resource directory")

    resources: list[PeResource] = []
    for type_entry in pe.DIRECTORY_ENTRY_RESOURCE.entries:
        type_name = str(type_entry.name) if type_entry.name else str(type_entry.id)
        if not hasattr(type_entry, "directory"):
            continue
        for name_entry in type_entry.directory.entries:
            name = str(name_entry.name) if name_entry.name else str(name_entry.id)
            if not hasattr(name_entry, "directory"):
                continue
            for language_entry in name_entry.directory.entries:
                payload = language_entry.data.struct
                data = pe.get_data(payload.OffsetToData, payload.Size)
                loaded_address = pe.OPTIONAL_HEADER.ImageBase + payload.OffsetToData
                resources.append(
                    PeResource(
                        name=name,
                        data=data,
                        loaded_address=loaded_address,
                    )
                )
    pe.close()
    if not resources:
        raise ValueError(f"{dll_path} contains no named PE resources")
    return resources


def extract_pair(dll_path: Path, out_dir: Path) -> dict:
    resources = read_pe_resources(dll_path)
    table, wave, header = find_resource_pair(resources)

    out_dir.mkdir(parents=True, exist_ok=True)
    table_path = out_dir / Path(table.name).name
    wave_path = out_dir / Path(header.wave_filename).name
    table_path.write_bytes(table.data)
    wave_path.write_bytes(wave.data)

    table_crc = crc32(table.data)
    wave_crc = crc32(wave.data)
    known = KNOWN_PAIRS.get((table_crc, wave_crc), "unknown / not in current CRC reference list")

    manifest = {
        "source_dll": str(dll_path),
        "table_resource": table.name,
        "wave_resource": wave.name,
        "table_file": table_path.name,
        "wave_file": wave_path.name,
        "table_bytes": len(table.data),
        "wave_bytes": len(wave.data),
        "table_crc32": f"{table_crc:08X}",
        "wave_crc32": f"{wave_crc:08X}",
        "reference_pair": known,
        "table_header": header.header_text,
        "table_decoded_flag": header.decoded_flag,
        "table_wave_filename": header.wave_filename,
        "segment_lengths": list(header.segment_lengths),
        "wave_loaded_address": wave.loaded_address,
        "note": (
            "Resources were extracted byte-for-byte. No decryption, descrambling, "
            "resampling or other transformation was applied."
        ),
    }
    (out_dir / "syxg50_resources.json").write_text(
        json.dumps(manifest, indent=2) + "\n", encoding="utf-8"
    )
    return manifest


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dll", type=Path, help="user-supplied 32-bit syxg50.dll")
    parser.add_argument(
        "--out-dir", type=Path, default=Path("syxg50-extracted"),
        help="output directory (default: ./syxg50-extracted)",
    )
    args = parser.parse_args()

    if not args.dll.is_file():
        parser.error(f"DLL does not exist: {args.dll}")

    try:
        result = extract_pair(args.dll, args.out_dir)
    except (OSError, ValueError, RuntimeError) as exc:
        parser.exit(2, f"error: {exc}\n")

    print(f"Voice table: {result['table_file']} ({result['table_bytes']} bytes)")
    print(f"Wave data:   {result['wave_file']} ({result['wave_bytes']} bytes)")
    print(f"CRC32:       {result['table_crc32']} / {result['wave_crc32']}")
    print(f"Reference:   {result['reference_pair']}")
    print(f"Decoded flag:{result['table_decoded_flag']:#04x}")
    print(f"Manifest:    {args.out_dir / 'syxg50_resources.json'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
