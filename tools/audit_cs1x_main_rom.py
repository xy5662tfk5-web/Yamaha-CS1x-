#!/usr/bin/env python3
"""Audit a lawfully obtained Yamaha CS1x IC15 Main ROM dump.

The tool verifies the 1 MiB capacity listed in the CS1x service manual,
records untouched-image hashes and reports H8/3002 reset-vector diagnostics.
It does not emulate or disassemble H8 firmware.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import pathlib
import zlib

MAIN_ROM_SIZE = 0x100000

# Port 8 multiplexed chip-select pins from the HD6413002 hardware manual.
# Bit masks correspond to the P8DDR register, not to external address bits.
H8_3002_CS_PINS = {
    # Package pin numbers are taken from the Yamaha CS1x IC11 LSI pin table,
    # not from another H8 package variant.
    "CS0": {"port_pin": "P8_4", "package_pin": 93, "p8ddr_mask": "0x10", "active_level": "low"},
    "CS1": {"port_pin": "P8_3", "package_pin": 92, "p8ddr_mask": "0x08", "active_level": "low"},
    "CS2": {"port_pin": "P8_2", "package_pin": 91, "p8ddr_mask": "0x04", "active_level": "low"},
    "CS3": {"port_pin": "P8_1", "package_pin": 90, "p8ddr_mask": "0x02", "active_level": "low"},
}
H8_3002_RESET_CS_DIRECTION = {
    "CS0": "output",
    "CS1": "input",
    "CS2": "input",
    "CS3": "input",
}
H8_3002_PORT8 = {
    # Register tables quote the low 16 address bits. In H8/3002 modes 3/4,
    # signed @aa:16 and @aa:8 absolute forms reach the upper 24-bit register map.
    "P8DDR_address_low16": "0xFFCD",
    "P8DDR_address_mode1_2": "0x0FFFCD",
    "P8DDR_address_mode3_4": "0xFFFFCD",
    "P8DR_address_low16": "0xFFCF",
    "P8DR_address_mode1_2": "0x0FFFCF",
    "P8DR_address_mode3_4": "0xFFFFCF",
    "P8DDR_reset_value": "0xF0",
    "P8DR_reset_value": "0xE0",
    "chip_select_enable_bits": {
        "CS0": {"p8_pin": "P8_4", "bit": 4, "mask": "0x10"},
        "CS1": {"p8_pin": "P8_3", "bit": 3, "mask": "0x08"},
        "CS2": {"p8_pin": "P8_2", "bit": 2, "mask": "0x04"},
        "CS3": {"p8_pin": "P8_1", "bit": 1, "mask": "0x02"},
    },
}

# Physical pin numbers from the Yamaha CS1x service manual LSI pin table.
# Mode codes below are conventionally written MD2:MD1:MD0; this map makes
# the actual package-pin order explicit for bench measurements.
H8_3002_PACKAGE_PINS = {
    "MD0": {"pin": 75, "function": "mode_select_input", "bit_position": 0},
    "MD1": {"pin": 76, "function": "mode_select_input", "bit_position": 1},
    "MD2": {"pin": 77, "function": "mode_select_input", "bit_position": 2},
    "A20": {"pin": 2, "function": "address_output"},
    "A21": {"pin": 1, "function": "address_output"},
    "A22": {"pin": 100, "function": "address_output"},
    "A23": {"pin": 99, "function": "address_output"},
}

# Exact Mitsubishi SRAM fitted as CS1x IC16/IC17, from the M5M5256CFP
# family data sheet. Pin numbers below are 28-pin 450-mil SOP (CFP).
CS1X_M5M5256CFP = {
    "organization_words": 32768,
    "organization_bits": 8,
    "capacity_bytes": 0x8000,
    "package": "28-pin 450-mil SOP",
    "pins": {
        "A14": 1, "A12": 2, "A7": 3, "A6": 4, "A5": 5, "A4": 6,
        "A3": 7, "A2": 8, "A1": 9, "A0": 10,
        "DQ1": 11, "DQ2": 12, "DQ3": 13, "GND": 14,
        "DQ4": 15, "DQ5": 16, "DQ6": 17, "DQ7": 18, "DQ8": 19,
        "CS": 20, "A10": 21, "OE": 22, "A11": 23, "A9": 24,
        "A8": 25, "A13": 26, "WE": 27, "VCC": 28,
    },
    "control_active_levels": {"CS": "low", "OE": "low", "WE": "low"},
}

H8_3002_MODES = {
    1: {"md_pins": "001", "address_space_bytes": 0x100000,
        "area_size_bytes": 0x20000,
        "initial_bus_width_bits": 8, "initial_abwcr": "0xFF"},
    2: {"md_pins": "010", "address_space_bytes": 0x100000,
        "area_size_bytes": 0x20000,
        "initial_bus_width_bits": 16, "initial_abwcr": "0x00"},
    3: {"md_pins": "011", "address_space_bytes": 0x1000000,
        "area_size_bytes": 0x200000,
        "initial_bus_width_bits": 8, "initial_abwcr": "0xFF"},
    4: {"md_pins": "100", "address_space_bytes": 0x1000000,
        "area_size_bytes": 0x200000,
        "initial_bus_width_bits": 16, "initial_abwcr": "0x00"},
}


def infer_h8_mode_from_md_pins(md0: int, md1: int, md2: int) -> int:
    """Infer a documented external-memory H8/3002 mode from sampled pin levels.

    Arguments follow the CS1x package-pin names, not the conventional printed
    bit-string order: MD0 is IC11 pin 75, MD1 pin 76, MD2 pin 77.
    """
    levels = {"MD0": md0, "MD1": md1, "MD2": md2}
    if any(value not in (0, 1) for value in levels.values()):
        raise ValueError("MD0, MD1 and MD2 levels must each be 0 or 1")
    code = f"{md2}{md1}{md0}"  # conventional MD2:MD1:MD0 order
    for mode, spec in H8_3002_MODES.items():
        if spec["md_pins"] == code:
            return mode
    raise ValueError(
        f"MD2:MD1:MD0={code} is not one of the documented external-memory modes 1-4"
    )


def digest_bytes(data: bytes) -> dict[str, str | int]:
    return {
        "size_bytes": len(data),
        "crc32": f"{zlib.crc32(data) & 0xFFFFFFFF:08X}",
        "sha1": hashlib.sha1(data).hexdigest().upper(),
        "sha256": hashlib.sha256(data).hexdigest().upper(),
    }


def swap_adjacent_bytes_in_16bit_words(data: bytes) -> bytes:
    """Return a diagnostic copy; never write the transformed bytes to disk."""
    if len(data) % 2:
        raise ValueError("16-bit word-byte-swap requires an even-length image")
    result = bytearray(len(data))
    result[0::2] = data[1::2]
    result[1::2] = data[0::2]
    return bytes(result)


def describe_h8_chip_selects() -> dict[str, object]:
    """Return the H8/3002 CS pin/DDR mapping and hardware reset direction."""
    return {
        name: {
            **spec,
            "direction_after_reset": H8_3002_RESET_CS_DIRECTION[name],
            "enabled_after_reset": H8_3002_RESET_CS_DIRECTION[name] == "output",
            "ddr_write_required_after_reset": (
                H8_3002_RESET_CS_DIRECTION[name] != "output"
            ),
            "p8ddr_address_low16": H8_3002_PORT8["P8DDR_address_low16"],
            "p8ddr_address_mode1_2": H8_3002_PORT8["P8DDR_address_mode1_2"],
            "p8ddr_address_mode3_4": H8_3002_PORT8["P8DDR_address_mode3_4"],
            "p8ddr_reset_value": H8_3002_PORT8["P8DDR_reset_value"],
            "p8ddr_bit": H8_3002_PORT8["chip_select_enable_bits"][name]["bit"],
            "enable_mask": H8_3002_PORT8["chip_select_enable_bits"][name]["mask"],
        }
        for name, spec in H8_3002_CS_PINS.items()
    }


def describe_cs1x_candidate_cpu_memory_map(mode: int) -> dict[str, object]:
    """Describe the evidence-gated CS1x CPU map for H8/3002 Modes 3/4 only.

    The SRAM address window follows the H8/3002 manufacturer's 32Kx8 even/odd
    SRAM example and the CS1x fitted pair/capacities. CS1-to-SRAM CE is still a
    continuity-trace hypothesis, so no production address map is asserted.
    """
    if mode not in (3, 4):
        return {
            "applicable": False,
            "reason": "Modes 1/2 have 128-KiB CS areas; this 1-MiB IC15 / two-SRAM candidate does not fit the direct CS0/CS1 topology.",
            "production_map_assigned": False,
        }

    area_size = H8_3002_MODES[mode]["area_size_bytes"]
    sram_total = CS1X_M5M5256CFP["capacity_bytes"] * 2
    sram_start = area_size  # Area 1 / CS1 begins at 0x200000 in Modes 3/4.
    sram_end = sram_start + sram_total - 1
    swp_start = 2 * area_size  # Area 2 / CS2 begins at 0x400000.
    return {
        "applicable": True,
        "mode": mode,
        "area_size_bytes": area_size,
        "production_map_assigned": False,
        "devices": {
            "IC15_MAIN_ROM": {
                "chip_select": "CS0",
                "area": 0,
                "area_start": "0x000000",
                "area_end": "0x1FFFFF",
                "physical_capacity_bytes": MAIN_ROM_SIZE,
                "schematic_paths": {"CS0": "confirmed", "RD_or_OE": "confirmed"},
                "used_rom_offset_range": None,
                "status": "CS0/ROM relationship is CS1x-specific; exact ROM organization, offset window and unused half of Area 0 remain unresolved.",
            },
            "IC16_IC17_SRAM_PAIR": {
                "chip_select_candidate": "CS1",
                "area": 1,
                "candidate_start": f"0x{sram_start:06X}",
                "candidate_end": f"0x{sram_end:06X}",
                "aggregate_capacity_bytes": sram_total,
                "per_chip_capacity_bytes": CS1X_M5M5256CFP["capacity_bytes"],
                "organization_per_chip": "32K x 8",
                "area_bus_width_required": "16-bit candidate for the even/odd byte-lane pair",
                "abwcr_control": {
                    "area": 1,
                    "register_bit": "ABW1",
                    "register_bit_number": 1,
                    "value_for_16bit_access": 0,
                    "mode3_reset_value": 1,
                    "mode4_reset_value": 0,
                    "firmware_must_change_after_reset_in_mode3": True,
                    "firmware_must_change_after_reset_in_mode4": False,
                },
                "address_bus_candidate": "CPU A1-A15 to each SRAM A0-A14; CPU A0 selects byte lane",
                "read_enable_candidate": "RD to active-low SRAM OE",
                "write_lane_from_cs1x_schematic": {
                    "IC16": "LWR (lower byte lane; do not assign physical odd/even lane until DQ continuity is traced)",
                    "IC17": "HWR (upper byte lane; do not assign physical odd/even lane until DQ continuity is traced)",
                },
                "chip_select_candidate": "CS1",
                "chip_select_topology_candidate": "one common active-low CS1 may select both SRAM chips",
                "cs1_enable_control": {
                    "p8ddr_address_low16": H8_3002_PORT8["P8DDR_address_low16"],
                    "p8ddr_address_mode3_4": H8_3002_PORT8["P8DDR_address_mode3_4"],
                    "port_pin": "P8_3",
                    "cpu_package_pin": 92,
                    "p8ddr_bit": 3,
                    "mask": "0x08",
                    "reset_p8ddr_value": "0xF0",
                    "reset_state": "input; /CS1 output not enabled",
                    "required_action": "write P8DDR bit 3 = 1 before external SRAM access",
                },
                "cs1_ce_continuity_verified": False,
                "h8_reference_topology": "H8/3002 hardware-manual Figure 6-17/6-18 uses two 32Kx8 SRAMs in Area 1 at 0x200000-0x20FFFF, one for even and one for odd byte addresses.",
                "status": "Strong topology match, but CS1-to-IC16/IC17 pin-20 continuity and exact data-lane wiring are not yet confirmed on the CS1x DM board.",
                "device_pinout": CS1X_M5M5256CFP,
            },
            "IC18_SWP00": {
                "chip_select": "CS2",
                "area": 2,
                "candidate_register_start": f"0x{swp_start:06X}",
                "candidate_register_end": f"0x{swp_start + 0x7FF:06X}",
                "host_address_inputs": "A0-A10",
                "data_bus_connection": "H8 D8-D15 (upper byte lane)",
                "area_bus_width_candidate": "8-bit, because SWP00 exposes an 8-bit host data port on the H8 upper byte lane",
                "abwcr_control_candidate": {
                    "area": 2,
                    "register_bit": "ABW2",
                    "register_bit_number": 2,
                    "value_for_8bit_access": 1,
                    "mode3_reset_value": 1,
                    "mode4_reset_value": 0,
                    "firmware_must_change_after_reset_in_mode3": False,
                    "firmware_must_change_after_reset_in_mode4": True,
                    "status": "bus-width inference from 8-bit upper-lane wiring; confirm by reading IC15 firmware's ABWCR writes",
                },
                "cs2_enable_control": {
                    "p8ddr_address_low16": H8_3002_PORT8["P8DDR_address_low16"],
                    "p8ddr_address_mode3_4": H8_3002_PORT8["P8DDR_address_mode3_4"],
                    "port_pin": "P8_2",
                    "cpu_package_pin": 91,
                    "p8ddr_bit": 2,
                    "mask": "0x04",
                    "reset_p8ddr_value": "0xF0",
                    "reset_state": "input; /CS2 output not enabled",
                    "required_action": "write P8DDR bit 2 = 1 before external SWP00 access",
                },
                "schematic_paths": {"CS2": "confirmed", "HWR": "confirmed", "RD": "confirmed"},
                "mirror_behavior": "unresolved",
                "status": "CS1x-specific CS2 connection and 11 host address inputs support this first register-window candidate; do not assume MU10 decoding beyond it.",
            },
            "IC9_DECODER": {
                "chip_select_input": "CS3",
                "additional_inputs": ["RD", "A19"],
                "area": 3,
                "area_start": "0x600000",
                "downstream_output_nets": "unresolved",
                "status": "Decoder input relationship is recorded; do not assign its outputs to SRAM or peripherals without tracing.",
            },
        },
        "p8ddr_interpretation": {
            "register_address_low16": H8_3002_PORT8["P8DDR_address_low16"],
            "register_address_mode1_2": H8_3002_PORT8["P8DDR_address_mode1_2"],
            "register_address_mode3_4": H8_3002_PORT8["P8DDR_address_mode3_4"],
            "absolute_operand_values_that_reach_mode3_4_register": ["@0xFFCD:16", "@0xCD:8"],
            "reset_value": "0xF0",
            "reset_outputs": ["CS0"],
            "reset_inputs": ["CS1", "CS2", "CS3"],
            "value_if_firmware_enables_cs1_cs2_cs3_and_leaves_cs0_enabled": "0xFE",
            "assumption": "CS1/CS2/CS3 are enabled as outputs only if firmware writes the corresponding P8DDR bits; 0xFE is a search signature if all three are enabled together.",
        },
        "abwcr_interpretation": {
            "register_address_low16": "0xFFEC",
            "register_address_mode1_2": "0x0FFFEC",
            "register_address_mode3_4": "0xFFFFEC",
            "absolute_operand_values_that_reach_mode3_4_register": ["@0xFFEC:16", "@0xEC:8"],
            "bit_order": "ABW7..ABW0 correspond to Areas 7..0",
            "value_0": "16-bit access for the corresponding area",
            "value_1": "8-bit access for the corresponding area",
            "minimum_candidate_value_if_area1_is_16bit_and_area2_is_8bit": {
                "mode3": {"reset": "0xFF", "after_area1_clear": "0xFD"},
                "mode4": {"reset": "0x00", "after_area2_set": "0x04"},
                "assumption": "All other ABWCR bits remain at their reset values; this is a search signature, not a measured firmware value.",
            },
        },
        "candidate_only": True,
        "required_confirmation": [
            "Trace IC11 pin 92 (/CS1) to IC16 pin 20 and IC17 pin 20.",
            "Trace IC16 pin 22 (/OE) and IC17 pin 22 (/OE) to the CPU read signal.",
            "Trace IC16 pin 27 (/WE) to LWR and IC17 pin 27 (/WE) to HWR.",
            "Trace each SRAM DQ1-DQ8 group to the actual H8 D0-D7 or D8-D15 lane.",
            "Measure MD0-MD2 on IC11 before selecting Mode 3 or Mode 4.",
        ],
    }


def describe_h8_areas(mode: int) -> list[dict[str, object]]:
    """Describe H8/3002 area boundaries and the four external CS outputs."""
    spec = H8_3002_MODES[mode]
    area_size = spec["area_size_bytes"]
    windows: list[dict[str, object]] = []
    for area in range(8):
        start = area * area_size
        end = start + area_size - 1
        windows.append({
            "area": area,
            "start": f"0x{start:06X}",
            "end": f"0x{end:06X}",
            "chip_select_output": f"CS{area}" if area < 4 else None,
        })
    return windows


def decode_reset_vector(
    data: bytes,
    h8_mode: int | None = None,
    *,
    md0: int | None = None,
    md1: int | None = None,
    md2: int | None = None,
) -> dict[str, object]:
    """Report reset-vector interpretation for the four HD6413002 modes.

    The reset vector is four logical bytes at addresses 0x00000..0x00003.
    Modes 1/3 initially fetch on D15-D8; modes 2/4 initially fetch on D15-D0.
    Modes 1/2 expose a 1-MiB address space; modes 3/4 expose 16 MiB.

    ABWCR can later select 8- or 16-bit accesses independently per area, so
    the initial bus width is not a permanent bus-width limitation.

    Each area is 128 KiB in Modes 1/2 and 2 MiB in Modes 3/4. CS0-CS3
    are the hardware chip-select outputs for Areas 0-3. This is important
    when checking whether the CS1x 1-MiB IC15 can occupy a single CS0 area.
    """
    if len(data) < 4:
        raise ValueError("image is too short to contain the H8 reset vector")
    if h8_mode is not None and h8_mode not in H8_3002_MODES:
        raise ValueError("h8_mode must be one of 1, 2, 3 or 4")

    supplied_md = (md0, md1, md2)
    measured_md_pin_levels = None
    if any(value is not None for value in supplied_md):
        if not all(value is not None for value in supplied_md):
            raise ValueError("provide all three measured strap levels: --md0, --md1 and --md2")
        inferred_mode = infer_h8_mode_from_md_pins(md0, md1, md2)  # type: ignore[arg-type]
        if h8_mode is not None and h8_mode != inferred_mode:
            raise ValueError(
                f"--h8-mode {h8_mode} conflicts with measured MD pin levels (Mode {inferred_mode})"
            )
        h8_mode = inferred_mode
        measured_md_pin_levels = {
            "MD0": {"package_pin": 75, "level": md0},
            "MD1": {"package_pin": 76, "level": md1},
            "MD2": {"package_pin": 77, "level": md2},
            "conventional_code_md2_md1_md0": f"{md2}{md1}{md0}",
            "derived_mode": inferred_mode,
            "measurement_note": "Levels are supplied by the caller; this tool does not measure the hardware.",
        }

    raw = data[:4]
    value = int.from_bytes(raw, byteorder="big", signed=False)
    low_20 = value & 0xFFFFF
    low_24 = value & 0xFFFFFF

    mode_details: dict[str, object] = {}
    for mode, spec in H8_3002_MODES.items():
        details = dict(spec)
        md2_level, md1_level, md0_level = (int(bit) for bit in spec["md_pins"])
        details["md_pin_levels_at_ic11"] = {
            "MD0": {"package_pin": 75, "level": md0_level},
            "MD1": {"package_pin": 76, "level": md1_level},
            "MD2": {"package_pin": 77, "level": md2_level},
            "conventional_code_md2_md1_md0": spec["md_pins"],
        }
        details["address_space_hex"] = f"0x{spec['address_space_bytes']:X}"
        details["area_windows"] = describe_h8_areas(mode)
        details["chip_select_outputs"] = ["CS0", "CS1", "CS2", "CS3"]
        details["chip_select_pin_and_reset_direction"] = describe_h8_chip_selects()
        details["cs1x_cpu_memory_map_candidate"] = (
            describe_cs1x_candidate_cpu_memory_map(mode)
            if mode in (3, 4) else
            describe_cs1x_candidate_cpu_memory_map(mode)
        )
        details["main_rom_1mib_capacity_fits_one_cs0_area"] = (
            MAIN_ROM_SIZE <= spec["area_size_bytes"]
        )
        details["reset_pc_fits_address_space"] = low_24 < spec["address_space_bytes"]
        details["reset_vector_fetch_addresses"] = (
            ["0x00000", "0x00001", "0x00002", "0x00003"]
            if spec["initial_bus_width_bits"] == 8
            else ["0x00000", "0x00002"]
        )
        details["initial_active_data_lanes"] = (
            "D15-D8" if spec["initial_bus_width_bits"] == 8 else "D15-D0"
        )
        mode_details[str(mode)] = details

    selected_mode = None
    if h8_mode is not None:
        spec = H8_3002_MODES[h8_mode]
        selected_mode = {
            "mode": h8_mode,
            **spec,
            "address_space_hex": f"0x{spec['address_space_bytes']:X}",
            "area_windows": describe_h8_areas(h8_mode),
            "chip_select_outputs": ["CS0", "CS1", "CS2", "CS3"],
            "chip_select_pin_and_reset_direction": describe_h8_chip_selects(),
            "cs1x_cpu_memory_map_candidate": describe_cs1x_candidate_cpu_memory_map(h8_mode),
            "main_rom_1mib_capacity_fits_one_cs0_area": (
                MAIN_ROM_SIZE <= spec["area_size_bytes"]
            ),
            "reset_pc_fits_address_space": low_24 < spec["address_space_bytes"],
            "warning": (
                None if low_24 < spec["address_space_bytes"] else
                "Reset-vector candidate lies outside the selected H8/3002 address space; "
                "check dump byte order, EPROM lane wiring and MD2-MD0 strap."
            ),
        }

    return {
        "raw_bytes_hex": raw.hex().upper(),
        "h8_3002_package_pinout_cs1x": H8_3002_PACKAGE_PINS,
        "measured_md_pin_levels": measured_md_pin_levels,
        "big_endian_u32_candidate": f"0x{value:08X}",
        "h8_24bit_pc_candidate": f"0x{low_24:06X}",
        "low_20_bit_candidate": f"0x{low_20:05X}",
        "all_h8_3002_modes": mode_details,
        "selected_h8_mode": selected_mode,
        "cs1x_mode_strap": (
            f"Mode {h8_mode} derived from the caller-supplied MD0/MD1/MD2 pin levels."
            if measured_md_pin_levels is not None else
            (
                f"Mode {h8_mode} selected by caller; must be verified against actual MD2-MD0 board straps."
                if h8_mode is not None else
                "Unknown; report all four possibilities and measure IC11 pins 75/76/77 (MD0/MD1/MD2)."
            )
        ),
        "abwcr_note": (
            "Initial bus width follows the mode table. ABWCR can select 8-bit or 16-bit "
            "access independently for each external area after reset. H8/3002 areas are "
            "128 KiB in Modes 1/2 and 2 MiB in Modes 3/4; CS0-CS3 select Areas 0-3. "
            "CS0 is output after reset; CS1-CS3 require their Port 8 DDR bits to be set."
        ),
        "caution": (
            "The raw bytes and big-endian value are diagnostic candidates. This report "
            "does not establish CS1x MD2-MD0 strap, EPROM data-lane wiring, chip-select "
            "window or physical ROM offset."
        ),
    }


def audit_main_rom(
    path: pathlib.Path,
    reference_path: pathlib.Path | None = None,
    h8_mode: int | None = None,
    md0: int | None = None,
    md1: int | None = None,
    md2: int | None = None,
) -> dict[str, object]:
    if not path.is_file():
        raise FileNotFoundError(f"CS1x IC15 dump not found: {path}")

    image = path.read_bytes()
    actual = digest_bytes(image)
    if len(image) != MAIN_ROM_SIZE:
        raise ValueError(
            f"CS1x IC15 Main ROM must be exactly 0x{MAIN_ROM_SIZE:X} bytes "
            f"(1 MiB); got {len(image)} bytes"
        )

    swapped = swap_adjacent_bytes_in_16bit_words(image)
    zero_count = image.count(0x00)
    ff_count = image.count(0xFF)
    report: dict[str, object] = {
        "file": str(path),
        "chip": {
            "reference": "IC15",
            "yamaha_part_number": "XR725C00",
            "service_manual_marking": "272AV***",
            "capacity_bits": 8 * 1024 * 1024,
            "capacity_bytes": MAIN_ROM_SIZE,
            "role": "H8/3002 Main OS ROM; not SWP00 waveform ROM",
        },
        "actual_untouched_image": actual,
        "byte_distribution": {
            "zero_bytes": zero_count,
            "zero_fraction": zero_count / len(image),
            "ff_bytes": ff_count,
            "ff_fraction": ff_count / len(image),
            "distinct_byte_values": len(set(image)),
        },
        "h8_reset_vector": decode_reset_vector(
            image, h8_mode, md0=md0, md1=md1, md2=md2
        ),
        "diagnostic_16bit_word_byte_swap": {
            "digest": digest_bytes(swapped),
            "reset_vector": decode_reset_vector(
                swapped, h8_mode, md0=md0, md1=md1, md2=md2
            ),
            "transform": "swap each adjacent byte pair in memory only",
            "caution": (
                "Diagnostic layout hypothesis only. It does not establish "
                "the EPROM BYTE mode, CPU bus wiring or correct byte order."
            ),
        },
        "reference_comparison": None,
        "identity_status": "size-valid-content-not-yet-catalogued",
    }

    if reference_path is not None:
        if not reference_path.is_file():
            raise FileNotFoundError(f"Reference image not found: {reference_path}")
        reference = reference_path.read_bytes()
        if len(reference) != MAIN_ROM_SIZE:
            raise ValueError(
                f"Reference Main ROM must be exactly 0x{MAIN_ROM_SIZE:X} bytes; "
                f"got {len(reference)} bytes"
            )
        raw_match = image == reference
        swapped_match = swapped == reference
        report["reference_comparison"] = {
            "file": str(reference_path),
            "digest": digest_bytes(reference),
            "raw_byte_identical": raw_match,
            "diagnostic_word_byte_swap_identical": swapped_match,
        }
        report["identity_status"] = (
            "exact-local-reference-byte-match"
            if raw_match
            else (
                "matches-local-reference-after-diagnostic-word-byte-swap"
                if swapped_match
                else "differs-from-local-reference"
            )
        )
    return report


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rom", required=True, type=pathlib.Path,
                        help="local 1 MiB CS1x IC15 Main ROM dump")
    parser.add_argument("--reference", type=pathlib.Path,
                        help="optional local 1 MiB reference image")
    parser.add_argument("--h8-mode", type=int, choices=(1, 2, 3, 4),
                        help="measured HD6413002 mode; omit while MD2-MD0 are unknown")
    parser.add_argument("--md0", type=int, choices=(0, 1),
                        help="measured logic level at IC11 pin 75 (MD0)")
    parser.add_argument("--md1", type=int, choices=(0, 1),
                        help="measured logic level at IC11 pin 76 (MD1)")
    parser.add_argument("--md2", type=int, choices=(0, 1),
                        help="measured logic level at IC11 pin 77 (MD2)")
    parser.add_argument("--json", type=pathlib.Path,
                        help="optional path to write the JSON report")
    args = parser.parse_args()

    try:
        report = audit_main_rom(
            args.rom, args.reference, args.h8_mode,
            md0=args.md0, md1=args.md1, md2=args.md2
        )
    except (OSError, ValueError) as exc:
        parser.error(str(exc))

    rendered = json.dumps(report, indent=2)
    print(rendered)
    if args.json is not None:
        args.json.write_text(rendered + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
