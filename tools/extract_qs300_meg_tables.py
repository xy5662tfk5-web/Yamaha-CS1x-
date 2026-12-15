#!/usr/bin/env python3
"""Extract QS300 SubCPU MEG register-index tables (metadata only).

The ROM tables select destination indices. Runtime 16-bit coefficient values
are copied/calculated from QS300 SubCPU RAM and are deliberately not invented.
"""
from __future__ import annotations
import argparse, hashlib, json, pathlib, zipfile, zlib

ROM_MEMBER = "xq056e0.ic09"
ROM_SIZE = 0x80000
ROM_CRC32 = 0xFF0ED0F9
ROM_SHA1 = "be80b5e7c701db708e435c2c825d562cf20a284e"
TABLES = {
    "variant_0": {"offset": (0x72E39, 0x1B), "constants": (0x72E0C, 0x2D), "global_ctrl": False},
    "variant_1": {"offset": (0x72E70, 0x0A), "constants": (0x72E54, 0x1C), "global_ctrl": False},
    "variant_2": {"offset": (0x72EC9, 0x1B), "constants": (0x72E7A, 0x4F), "global_ctrl": True},
    "fallback":  {"offset": None, "constants": (0x72EE4, 0x17), "global_ctrl": False},
}

def swap_words(data: bytes) -> bytes:
    if len(data) % 2:
        raise ValueError("QS300 ROM length must be even")
    out = bytearray(data)
    for p in range(0, len(data), 2):
        out[p], out[p + 1] = data[p + 1], data[p]
    return bytes(out)

def load_rom(path: pathlib.Path):
    if zipfile.is_zipfile(path):
        with zipfile.ZipFile(path) as z:
            matches = [n for n in z.namelist() if n.rsplit("/", 1)[-1].lower() == ROM_MEMBER]
            if len(matches) != 1:
                raise ValueError(f"ZIP must contain exactly one {ROM_MEMBER}; found {len(matches)}")
            raw, member = z.read(matches[0]), matches[0]
    else:
        raw, member = path.read_bytes(), path.name
    crc, sha = zlib.crc32(raw) & 0xFFFFFFFF, hashlib.sha1(raw).hexdigest()
    if len(raw) != ROM_SIZE or crc != ROM_CRC32 or sha.lower() != ROM_SHA1:
        raise ValueError("input does not match the QS300 xq056e0.ic09 512-KiB ROM fingerprint")
    return swap_words(raw), {"member": member, "size_bytes": len(raw),
        "crc32": f"{crc:08X}", "sha1": sha,
        "normalization": "16-bit word swap (MAME ROM_LOAD16_WORD_SWAP)"}

def _read(image, spec):
    if spec is None:
        return None
    off, count = spec
    if off < 0 or off + count > len(image):
        raise ValueError("MEG index table exceeds normalized ROM")
    return list(image[off:off + count])

def _rows(indices, base):
    if indices is None:
        return None
    if len(indices) != len(set(indices)):
        raise ValueError("duplicate MEG register index")
    limit = 0x3F if base == 0x180 else 0xBF
    if any(x > limit for x in indices):
        raise ValueError("MEG register index outside SWP00 register window")
    return [{"table_position": i, "register_index": x,
             "swp00_offset": base + 2*x} for i, x in enumerate(indices)]

def extract(image: bytes, source=None):
    if len(image) != ROM_SIZE:
        raise ValueError(f"normalized ROM must be {ROM_SIZE:#x} bytes")
    profiles = {}
    for name, spec in TABLES.items():
        offsets = _read(image, spec["offset"])
        constants = _read(image, spec["constants"])
        profiles[name] = {
            "offset_registers": _rows(offsets, 0x180),
            "constant_registers": _rows(constants, 0x200),
            "writes_global_meg_control_register_0x04": spec["global_ctrl"],
            "offset_table_rom_address": None if spec["offset"] is None else f"0x{spec['offset'][0]:05X}",
            "constant_table_rom_address": f"0x{spec['constants'][0]:05X}",
        }
    return {
        "status": "static QS300 SubCPU MEG index-table extraction",
        "source_rom": source or {"member": ROM_MEMBER, "normalized": True},
        "routines": {"profile_dispatch": "0x027FF2", "offset_writer": "0x027908",
                     "constant_writer": "0x027732", "global_control_writer": "0x027F7A",
                     "variant_2_clear": "0x01A01E", "common_constant_clear": ["0x0282F0", "0x0283DE"]},
        "profiles": profiles,
        "runtime_values_extracted": False,
        "runtime_value_note": "ROM tables select register indices. Actual 16-bit MEG values are copied or calculated from QS300 SubCPU RAM; this report does not fabricate them.",
        "model_boundary": "QS300-specific host firmware/effect setup. Do not install these profiles into CS1x without CS1x firmware or hardware evidence."
    }

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("input", type=pathlib.Path, help="qs300.zip or raw xq056e0.ic09")
    p.add_argument("--json-out", type=pathlib.Path)
    a = p.parse_args()
    try:
        image, meta = load_rom(a.input)
        report = extract(image, meta)
    except (OSError, zipfile.BadZipFile, ValueError) as e:
        p.error(str(e))
    rendered = json.dumps(report, indent=2) + "\n"
    if a.json_out:
        a.json_out.parent.mkdir(parents=True, exist_ok=True)
        a.json_out.write_text(rendered, encoding="utf-8")
    print(rendered, end="")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
