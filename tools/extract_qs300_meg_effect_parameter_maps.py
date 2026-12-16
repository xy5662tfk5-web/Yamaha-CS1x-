#!/usr/bin/env python3
"""Extract QS300 effect-parameter tables and the statically traced MEG data path.

This is metadata only. It does not simulate runtime RAM, reconstruct a complete
MEG coefficient image, or produce a CS1x effect profile.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import pathlib
import zipfile
import zlib

from extract_qs300_meg_tables import load_rom, ROM_SIZE

SCALAR_LUT_ADDRESS = 0x6E6D4
SCALAR_LUT_COUNT = 128
SCALAR_REGISTER_INDEX_ADDRESS = 0x72F71
SCALAR_REGISTER_INDEX_EXPECTED = 0x77

EFFECT_GROUPS = {
    "group_1": 0x72F97,
    "group_2": 0x72F9B,
    "group_3": 0x72F9F,
    "group_4": 0x72FA3,
}
GROUP_WIDTH = 4

EFFECT_HANDLERS = {
    "E": {
        "selector_byte": 0x45,
        "handler": 0x028AEE,
        "calls_from_effect_state": [0x028904, 0x02899E],
        "parameter_converter": 0x01FD02,
        "register_groups": ["group_1", "group_2", "group_3", "group_4"],
        "parameter_workspace_base": 0x6002A4,
        "slot_selector_offsets_from_part": [0x2A, 0x12],
        "notes": [
            "Adds the current smoothed value at RAM 0x600370 to the byte at workspace +1 (0x6002A5), then clamps to 0..127.",
            "Maps that value through the 128-word scalar LUT into coefficient RAM index 0x77.",
            "Runs the four coefficient groups through 0x01FD02."
        ],
    },
    "F": {
        "selector_byte": 0x46,
        "handler": 0x028B34,
        "calls_from_effect_state": [0x02891C, 0x0289B6],
        "parameter_converter": 0x01F980,
        "register_groups": ["group_1", "group_2"],
        "parameter_workspace_base": 0x6002A4,
        "slot_selector_offsets_from_part": [0x2A, 0x12],
        "notes": [
            "Uses the same smoothed-plus-offset parameter and scalar LUT/index 0x77.",
            "Runs the first two coefficient groups through 0x01F980.",
            "Contains a special early-exit condition when the selector is 0x47 and workspace byte +7 is at least 5; the 0x46 handler itself is a distinct dispatch case."
        ],
    },
}

CALL_PATH = {
    "effect_state_tick": 0x02886A,
    "effect_state_pointer_ram": 0x60FDB2,
    "part_change_tracker": 0x028DAC,
    "part_change_tracking_offsets": [0x69, 0x6B],
    "part_change_tracking_global_ram": [0x600364, 0x600367],
    "part_parameter_record_base": 0x60C5AE,
    "part_parameter_record_stride": 0x120,
    "effect_depth_target_helper": 0x0289F4,
    "effect_depth_target_ram": 0x600371,
    "effect_depth_current_smoothed_ram": 0x600370,
    "effect_slot_dispatchers": [0x0288C0, 0x02895A],
    "selector_byte_offsets_from_part": [0x2A, 0x12],
    "smoothed_parameter_ram": 0x600370,
    "parameter_workspace_base": 0x6002A4,
    "parameter_clamp_helper": 0x028D12,
    "scalar_lut_writer": 0x01F56E,
    "scalar_lut_address": SCALAR_LUT_ADDRESS,
    "coefficient_ram_base": 0x600064,
    "constant_register_commit_helper": 0x0277A6,
    "constant_byte_write_helper": 0x02769E,
    "constant_byte_bus_writer": 0x027676,
    "constant_write_gate": 0x028DE0,
    "constant_write_gate_ram": 0x600349,
}

def read_words_be(image: bytes, address: int, count: int) -> list[int]:
    end = address + count * 2
    if address < 0 or end > len(image):
        raise ValueError("coefficient LUT exceeds normalized QS300 ROM")
    return [
        int.from_bytes(image[address + 2 * i:address + 2 * i + 2], "big")
        for i in range(count)
    ]

def calculate_coefficient_groups(lut: list[int], parameter_value: int) -> dict:
    """Replay the statically decoded E/F arithmetic for one post-clamp 7-bit value.

    This returns only the coefficient words covered by H8 helpers 0x01FD02
    and 0x01F980. It is not a complete MEG image or a host-state emulator.
    """
    if len(lut) != SCALAR_LUT_COUNT:
        raise ValueError("scalar LUT must contain exactly 128 words")
    if not 0 <= parameter_value <= 0x7F:
        raise ValueError("post-clamp parameter value must be in 0..127")
    base = lut[parameter_value]

    generic = ((base & 0x007F) >> 1) | (base & 0x0380)
    special_upper = (base & 0x0380) + 0x0080
    special = 0x037F if special_upper >= 0x0380 else (special_upper | (base & 0x007F))

    signed_shift = base >> 4  # H8 SHAR.W on a non-negative 16-bit RAM word.
    effect_f_third = min(signed_shift, 0x000A) + 0x00F5

    group_values = {
        "group_1": [generic, generic, 0x0100, 0x03C0],
        "group_2": [generic, generic, 0x0100, 0x03C0],
        "group_3": [generic, generic, 0x0100, 0x03C0],
        "group_4": [base, special, 0x0100, 0x03C0],
    }
    effect_f_values = {
        "group_1": [base, base, effect_f_third, 0x03C0],
        "group_2": [base, base, effect_f_third, 0x03C0],
    }

    def rows(values_by_group):
        out = {}
        for group_name, words in values_by_group.items():
            start = EFFECT_GROUPS[group_name]
            indices = list(range(SCALAR_LUT_COUNT))  # unused; replaced below
            del indices
            out[group_name] = [
                {
                    "register_index": index,
                    "swp00_constant_address": f"0x{0x200 + 2 * index:03X}",
                    "coefficient_word": f"0x{word:04X}",
                }
                for index, word in zip(image[group_name] if False else (), words)
            ]
        return out

    # Keep the pure arithmetic independent of a ROM image; the caller joins
    # these word arrays to the ROM-derived register-index groups.
    return {
        "input_post_clamp": parameter_value,
        "base_coefficient": base,
        "effect_E": {
            "generic_group_word_formula": "v=((base & 0x007F) >> 1) | (base & 0x0380)",
            "generic_group_words": [generic, generic, 0x0100, 0x03C0],
            "special_group_4_words": [base, special, 0x0100, 0x03C0],
            "generic_groups": ["group_1", "group_2", "group_3"],
            "special_group": "group_4",
        },
        "effect_F": {
            "normal_group_words": [base, base, effect_f_third, 0x03C0],
            "normal_groups": ["group_1", "group_2"],
            "third_word_formula": "min(base >> 4, 0x000A) + 0x00F5",
        },
        "complete_meg_image": False,
    }

def extract(image: bytes, source: dict | None = None,
            parameter_value: int | None = None) -> dict:
    if len(image) != ROM_SIZE:
        raise ValueError(f"normalized QS300 ROM must be {ROM_SIZE:#x} bytes")

    scalar_slot = image[SCALAR_REGISTER_INDEX_ADDRESS]
    if scalar_slot != SCALAR_REGISTER_INDEX_EXPECTED:
        raise ValueError(
            f"unexpected scalar coefficient slot at {SCALAR_REGISTER_INDEX_ADDRESS:#x}: "
            f"{scalar_slot:#04x}"
        )

    lut = read_words_be(image, SCALAR_LUT_ADDRESS, SCALAR_LUT_COUNT)
    if any(a > b for a, b in zip(lut, lut[1:])):
        raise ValueError("scalar parameter LUT must be monotonically non-decreasing")
    if any(value > 0x03FF for value in lut):
        raise ValueError("scalar parameter LUT contains a value outside 10-bit MEG range")

    groups = {}
    for name, address in EFFECT_GROUPS.items():
        indices = list(image[address:address + GROUP_WIDTH])
        if len(indices) != GROUP_WIDTH:
            raise ValueError(f"{name} register-index group is truncated")
        if len(indices) != len(set(indices)):
            raise ValueError(f"{name} register-index group has duplicate entries")
        if any(index > 0xBF for index in indices):
            raise ValueError(f"{name} register-index group exceeds MEG constant index 0xBF")
        groups[name] = {
            "rom_address": f"0x{address:05X}",
            "register_indices": indices,
            "swp00_constant_addresses": [f"0x{0x200 + 2 * index:03X}" for index in indices],
        }

    handlers = {}
    for name, item in EFFECT_HANDLERS.items():
        handlers[name] = {
            **item,
            "selector_byte_hex": f"0x{item['selector_byte']:02X}",
            "handler_hex": f"0x{item['handler']:06X}",
            "calls_from_effect_state_hex": [
                f"0x{x:06X}" for x in item["calls_from_effect_state"]
            ],
            "register_groups": [
                {
                    "name": group,
                    **groups[group],
                }
                for group in item["register_groups"]
            ],
        }

    report = {
        "status": "QS300 static effect-parameter map extraction",
        "source_rom": source or {
            "member": "xq056e0.ic09",
            "normalized": True,
        },
        "rom_fingerprint": {
            "size_bytes": len(image),
            "normalized_image_sha256": hashlib.sha256(image).hexdigest(),
        },
        "scalar_parameter_lut": {
            "rom_address": f"0x{SCALAR_LUT_ADDRESS:05X}",
            "entry_count": SCALAR_LUT_COUNT,
            "value_width_bits": 16,
            "value_order": "big-endian words in word-swapped/normalized ROM",
            "values": lut,
            "min": min(lut),
            "max": max(lut),
            "monotonic": True,
            "destination_ram_index_rom_address": f"0x{SCALAR_REGISTER_INDEX_ADDRESS:05X}",
            "destination_ram_index": scalar_slot,
            "swp00_constant_address": f"0x{0x200 + 2 * scalar_slot:03X}",
        },
        "coefficient_register_groups": groups,
        "effect_handlers": handlers,
        "call_path": CALL_PATH,
        "runtime_values_extracted": False,
        "complete_meg_image_extracted": False,
        "evidence_boundary": (
            "This report contains QS300 ROM lookup values, register-index groups, "
            "and static H8 call/data-flow references. The final coefficient values "
            "depend on live QS300 RAM at 0x600064, the current effect/part state, "
            "and runtime gates. No complete MEG image or CS1x profile is produced."
        ),
        "model_boundary": (
            "QS300 subCPU firmware. Its SWP00 bus mapping and handler semantics "
            "must not be installed into the single-H8 CS1x runtime without "
            "independent CS1x firmware or hardware evidence."
        ),
    }
    if parameter_value is not None:
        calculated = calculate_coefficient_groups(lut, parameter_value)
        for effect_name, group_names in (("effect_E", ["group_1", "group_2", "group_3", "group_4"]),
                                         ("effect_F", ["group_1", "group_2"])):
            formula = calculated[effect_name]
            for group_name in group_names:
                words = (formula["special_group_4_words"] if
                         effect_name == "effect_E" and group_name == "group_4" else
                         formula["generic_group_words"] if effect_name == "effect_E" else
                         formula["normal_group_words"])
                indices = groups[group_name]["register_indices"]
                formula.setdefault("groups", {})[group_name] = [
                    {
                        "register_index": index,
                        "swp00_constant_address": f"0x{0x200 + 2 * index:03X}",
                        "coefficient_word": f"0x{word:04X}",
                    }
                    for index, word in zip(indices, words)
                ]
        report["calculated_partial_coefficients"] = calculated
    return report

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=pathlib.Path, help="qs300.zip or raw xq056e0.ic09")
    parser.add_argument("--json-out", type=pathlib.Path)
    parser.add_argument("--parameter-value", type=int, choices=range(128),
                        help="also calculate the traced E/F coefficient subsets for this post-clamp value 0..127")
    args = parser.parse_args()
    try:
        image, metadata = load_rom(args.input)
        report = extract(image, metadata, args.parameter_value)
    except (OSError, zipfile.BadZipFile, ValueError) as exc:
        parser.error(str(exc))
    rendered = json.dumps(report, indent=2) + "\n"
    if args.json_out:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(rendered, encoding="utf-8")
    print(rendered, end="")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
