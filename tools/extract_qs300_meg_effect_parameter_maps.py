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

LFO_DEPTH_INDEX_ADDRESSES = [0x72F86, 0x72F89, 0x72F8C, 0x72F8E]
PM_DEPTH_INDEX_ADDRESSES = [0x73057, 0x73056]
PHASE_DIFF_LUT_ADDRESS = 0x6F0FE
PHASE_DIFF_LUT_COUNT = 128
PHASE_OFFSET_INDEX_ADDRESS = 0x7308B
EQ_SOURCE_GROUPS = {
    "low_band": 0x72F34,
    "high_band": 0x72F37,
}
EQ_DESTINATION_GROUPS = {
    "low_band": 0x72F3A,
    "high_band": 0x72F3D,
}
WET_DRY_LUT_ADDRESS = 0x6EEFA
WET_DRY_LUT_COUNT = 129
WET_DRY_REGISTER_INDEX_ADDRESS = 0x730A4
WET_DRY_REGISTER_COUNT = 6

EFFECT_HANDLERS = {
    "E": {
        "selector_byte": 0x45,
        "variation_type_msb": 0x45,
        "effect_name": "Rotary Speaker",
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
        "variation_type_msb": 0x46,
        "effect_name": "Tremolo",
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

    This returns only coefficient words covered by H8 helpers 0x01FD02
    and 0x01F980. It is not a complete MEG image or a host-state emulator.
    """
    if len(lut) != SCALAR_LUT_COUNT:
        raise ValueError("scalar LUT must contain exactly 128 words")
    if not 0 <= parameter_value <= 0x7F:
        raise ValueError("post-clamp parameter value must be in 0..127")

    base = lut[parameter_value]
    generic = ((base & 0x007F) >> 1) | (base & 0x0380)
    special_upper = (base & 0x0380) + 0x0080
    special = (0x037F if special_upper >= 0x0380
               else special_upper | (base & 0x007F))
    # The firmware shifts a non-negative 16-bit RAM word (the LUT output).
    effect_f_third = min(base >> 4, 0x000A) + 0x00F5

    return {
        "input_post_clamp": parameter_value,
        "base_coefficient": base,
        "effect_E": {
            "selector_byte": 0x45,
            "effect_name": "Rotary Speaker",
            "generic_group_word_formula": "v=((base & 0x007F) >> 1) | (base & 0x0380)",
            "generic_group_words": [generic, generic, 0x0100, 0x03C0],
            "special_group_4_words": [base, special, 0x0100, 0x03C0],
            "generic_groups": ["group_1", "group_2", "group_3"],
            "special_group": "group_4",
        },
        "effect_F": {
            "selector_byte": 0x46,
            "effect_name": "Tremolo",
            "normal_group_words": [base, base, effect_f_third, 0x03C0],
            "normal_groups": ["group_1", "group_2"],
            "third_word_formula": "min(base >> 4, 0x000A) + 0x00F5",
        },
        "complete_meg_image": False,
    }

def calculate_lfo_depth_word(parameter_value: int) -> int:
    if not 0 <= parameter_value <= 0x7F:
        raise ValueError("LFO/AM depth value must be in 0..127")
    return ((parameter_value * 0x80) // 0x7F) & 0x03FF

def calculate_pm_depth_word(parameter_value: int) -> int:
    if not 0 <= parameter_value <= 0x7F:
        raise ValueError("PM depth value must be in 0..127")
    delta = (parameter_value - 0x40) & 0xFFFF
    product_low = (delta * 0x007D) & 0xFFFF
    signed_low = product_low if product_low < 0x8000 else product_low - 0x10000
    return (signed_low >> 4) & 0x03FF

def calculate_phase_diff_scale(lookup_word: int) -> int:
    if not 0 <= lookup_word <= 0xFFFF:
        raise ValueError("phase-difference LUT word must be 16-bit")
    return (lookup_word * 0x468F >> 12) & 0xFFFF

def calculate_wet_dry_lut_pair(lut: list[int], parameter_value: int) -> tuple[int, int]:
    if len(lut) != WET_DRY_LUT_COUNT:
        raise ValueError("wet/dry LUT must contain exactly 129 words")
    if not 0 <= parameter_value <= 0x7F:
        raise ValueError("wet/dry value must be in 0..127")
    return lut[parameter_value], lut[0x80 - parameter_value]

def extract(image: bytes, source: dict | None = None,
            parameter_value: int | None = None,
            depth_value: int | None = None,
            pm_depth_value: int | None = None,
            phase_diff_value: int | None = None,
            wet_dry_value: int | None = None) -> dict:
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

    depth_register_indices = [image[address] for address in LFO_DEPTH_INDEX_ADDRESSES]
    pm_depth_register_indices = [image[address] for address in PM_DEPTH_INDEX_ADDRESSES]
    phase_lut = read_words_be(image, PHASE_DIFF_LUT_ADDRESS, PHASE_DIFF_LUT_COUNT)
    wet_dry_lut = read_words_be(image, WET_DRY_LUT_ADDRESS, WET_DRY_LUT_COUNT)
    wet_dry_indices = list(image[WET_DRY_REGISTER_INDEX_ADDRESS:
                                 WET_DRY_REGISTER_INDEX_ADDRESS + WET_DRY_REGISTER_COUNT])
    phase_offset_indices = list(image[PHASE_OFFSET_INDEX_ADDRESS:
                                      PHASE_OFFSET_INDEX_ADDRESS + 10])
    for label, values in (
        ("LFO depth", depth_register_indices),
        ("PM depth", pm_depth_register_indices),
        ("phase offset", phase_offset_indices),
        ("wet/dry", wet_dry_indices),
    ):
        if any(index > 0xBF for index in values):
            raise ValueError(f"{label} table contains an index outside MEG constant RAM")
    if any(a > b for a, b in zip(phase_lut, phase_lut[1:])):
        raise ValueError("phase-difference LUT must be monotonically non-decreasing")
    if any(a > b for a, b in zip(wet_dry_lut, wet_dry_lut[1:])):
        raise ValueError("wet/dry LUT must be monotonically non-decreasing")
    if any(value > 0x03FF for value in phase_lut + wet_dry_lut):
        raise ValueError("variation parameter LUT contains a value outside 10-bit MEG range")
    eq_groups = {}
    for name, source_address in EQ_SOURCE_GROUPS.items():
        destination_address = EQ_DESTINATION_GROUPS[name]
        source_indices = list(image[source_address:source_address + 3])
        destination_indices = list(image[destination_address:destination_address + 3])
        eq_groups[name] = {
            "converter_source_table_address": f"0x{source_address:05X}",
            "converter_source_bytes": source_indices,
            "destination_table_address": f"0x{destination_address:05X}",
            "destination_register_indices": destination_indices,
            "destination_swp00_constant_addresses": [
                f"0x{0x200 + 2 * index:03X}" for index in destination_indices
            ],
            "converter": "0x01BEBC",
            "commit_helper": "0x01FE62",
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
        "variation_parameter_paths": {
            "parameter_1_lfo_frequency": {
                "workspace_word_address": "0x6002A4",
                "input_byte_address": "0x6002A5",
                "converter": "0x01F52E",
                "lookup_table_address": f"0x{SCALAR_LUT_ADDRESS:05X}",
                "destination_register_index": scalar_slot,
            },
            "parameter_2_lfo_or_am_depth": {
                "rotary_speaker_name": "LFO Depth",
                "tremolo_name": "AM Depth",
                "workspace_word_address": "0x6002A6",
                "input_byte_address": "0x6002A7",
                "converter": "0x01F5FE",
                "formula": "floor(parameter * 0x80 / 0x7F)",
                "register_indices": depth_register_indices,
                "swp00_constant_addresses": [
                    f"0x{0x200 + 2 * index:03X}" for index in depth_register_indices
                ],
                "rom_index_table_addresses": [f"0x{x:05X}" for x in LFO_DEPTH_INDEX_ADDRESSES],
            },
            "parameter_3_pm_depth": {
                "effect": "Tremolo",
                "workspace_word_address": "0x6002A8",
                "converter": "0x01BCFE",
                "formula": "((int16((parameter - 0x40) * 0x7D) >> 4) & 0x03FF)",
                "register_indices": pm_depth_register_indices,
                "swp00_constant_addresses": [
                    f"0x{0x200 + 2 * index:03X}" for index in pm_depth_register_indices
                ],
            },
            "parameter_4_phase_or_offset": {
                "workspace_word_address": "0x6002AA",
                "lookup_table_address": f"0x{PHASE_DIFF_LUT_ADDRESS:05X}",
                "lookup_table_entry_count": len(phase_lut),
                "converter": "0x01BD76",
                "formula": "(phase_lut[value] * 0x468F) >> 12",
                "offset_index_table_address": f"0x{PHASE_OFFSET_INDEX_ADDRESS:05X}",
                "offset_register_indices": phase_offset_indices,
                "offset_register_groups": {
                    "base_1": phase_offset_indices[0],
                    "group_1": phase_offset_indices[1:5],
                    "base_2": phase_offset_indices[5],
                    "group_2": phase_offset_indices[6:10],
                },
            },
            "parameters_6_7_eq_low_band": eq_groups["low_band"],
            "parameters_8_9_eq_high_band": eq_groups["high_band"],
            "parameter_10_wet_dry": {
                "workspace_word_address": "0x6002B6",
                "converter": "0x02569A",
                "lookup_table_address": f"0x{WET_DRY_LUT_ADDRESS:05X}",
                "lookup_table_entry_count": len(wet_dry_lut),
                "register_index_table_address": f"0x{WET_DRY_REGISTER_INDEX_ADDRESS:05X}",
                "register_indices": wet_dry_indices,
                "swp00_constant_addresses": [
                    f"0x{0x200 + 2 * index:03X}" for index in wet_dry_indices
                ],
            },
            "parameter_15_input_mode": {
                "workspace_word_address": "0x6002C0",
                "paired_converter": "0x02569A",
                "notes": ["Selects a branch inside the wet/dry/output-mode setup."]
            },
            "tremolo_parameter_14_phase_difference": {
                "converter": "0x01BEBC",
                "input_workspace_addresses": ["0x6002A6", "0x6002A9"],
                "converter_selector": "R0H=0x0E",
                "status": "static call path identified; complete arithmetic not yet isolated",
            },
        },
        "phase_difference_lut": {
            "rom_address": f"0x{PHASE_DIFF_LUT_ADDRESS:05X}",
            "entry_count": len(phase_lut),
            "values": phase_lut,
            "min": min(phase_lut),
            "max": max(phase_lut),
            "monotonic": all(a <= b for a, b in zip(phase_lut, phase_lut[1:])),
        },
        "wet_dry_lut": {
            "rom_address": f"0x{WET_DRY_LUT_ADDRESS:05X}",
            "entry_count": len(wet_dry_lut),
            "values": wet_dry_lut,
            "register_indices": wet_dry_indices,
        },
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
    if depth_value is not None:
        value = calculate_lfo_depth_word(depth_value)
        report["calculated_parameter_2_depth"] = {
            "input_value": depth_value,
            "coefficient_word": f"0x{value:04X}",
            "register_words": [
                {
                    "register_index": index,
                    "swp00_constant_address": f"0x{0x200 + 2 * index:03X}",
                    "coefficient_word": f"0x{value:04X}",
                }
                for index in depth_register_indices
            ],
        }
    if pm_depth_value is not None:
        value = calculate_pm_depth_word(pm_depth_value)
        report["calculated_parameter_3_pm_depth"] = {
            "input_value": pm_depth_value,
            "coefficient_word": f"0x{value:04X}",
            "register_words": [
                {
                    "register_index": index,
                    "swp00_constant_address": f"0x{0x200 + 2 * index:03X}",
                    "coefficient_word": f"0x{value:04X}",
                }
                for index in pm_depth_register_indices
            ],
        }
    if phase_diff_value is not None:
        lookup = phase_lut[phase_diff_value]
        scaled = calculate_phase_diff_scale(lookup)
        report["calculated_parameter_4_phase_offset"] = {
            "input_value": phase_diff_value,
            "lookup_word": f"0x{lookup:04X}",
            "scaled_phase_word": f"0x{scaled:04X}",
            "offset_register_indices": phase_offset_indices,
            "note": "The final offset RAM words also depend on live QS300 RAM at 0x6001E4 and are not calculated here.",
        }
    if wet_dry_value is not None:
        direct, complement = calculate_wet_dry_lut_pair(wet_dry_lut, wet_dry_value)
        report["calculated_parameter_10_wet_dry"] = {
            "input_value": wet_dry_value,
            "direct_lut_word": f"0x{direct:04X}",
            "complement_lut_word": f"0x{complement:04X}",
            "register_indices": wet_dry_indices,
            "note": "Further conversion depends on 0x01BE72/0x01BE2A and live input-mode/global state.",
        }
    return report

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=pathlib.Path, help="qs300.zip or raw xq056e0.ic09")
    parser.add_argument("--json-out", type=pathlib.Path)
    parser.add_argument("--parameter-value", type=int, choices=range(128),
                        help="calculate the traced parameter-1 Rotary/Tremolo coefficient subset for this post-clamp value")
    parser.add_argument("--depth-value", type=int, choices=range(128),
                        help="calculate parameter-2 LFO/AM depth coefficients for value 0..127")
    parser.add_argument("--pm-depth-value", type=int, choices=range(128),
                        help="calculate parameter-3 Tremolo PM depth coefficients for value 0..127")
    parser.add_argument("--phase-diff-value", type=int, choices=range(128),
                        help="calculate the parameter-4 phase lookup/scaled word for value 0..127")
    parser.add_argument("--wet-dry-value", type=int, choices=range(128),
                        help="report the two parameter-10 wet/dry LUT words for value 0..127")
    args = parser.parse_args()
    try:
        image, metadata = load_rom(args.input)
        report = extract(image, metadata, args.parameter_value, args.depth_value,
                         args.pm_depth_value, args.phase_diff_value,
                         args.wet_dry_value)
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
