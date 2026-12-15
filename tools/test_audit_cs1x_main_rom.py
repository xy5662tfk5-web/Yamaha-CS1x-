#!/usr/bin/env python3
from __future__ import annotations

import pathlib
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import audit_cs1x_main_rom as audit


class MainRomAuditTests(unittest.TestCase):
    def test_word_byte_swap(self) -> None:
        self.assertEqual(
            audit.swap_adjacent_bytes_in_16bit_words(b"\x01\x02\x03\x04"),
            b"\x02\x01\x04\x03",
        )

    def test_word_byte_swap_rejects_odd_length(self) -> None:
        with self.assertRaisesRegex(ValueError, "even-length"):
            audit.swap_adjacent_bytes_in_16bit_words(b"abc")

    def test_reset_vector_reports_all_four_h8_modes(self) -> None:
        result = audit.decode_reset_vector(b"\x00\x01\x23\x45")
        self.assertEqual(result["big_endian_u32_candidate"], "0x00012345")
        self.assertEqual(result["h8_24bit_pc_candidate"], "0x012345")
        self.assertEqual(result["low_20_bit_candidate"], "0x12345")
        modes = result["all_h8_3002_modes"]
        self.assertEqual(set(modes), {"1", "2", "3", "4"})
        self.assertTrue(modes["1"]["reset_pc_fits_address_space"])
        self.assertTrue(modes["2"]["reset_pc_fits_address_space"])
        self.assertTrue(modes["3"]["reset_pc_fits_address_space"])
        self.assertTrue(modes["4"]["reset_pc_fits_address_space"])
        self.assertEqual(modes["1"]["initial_bus_width_bits"], 8)
        self.assertEqual(modes["2"]["initial_bus_width_bits"], 16)
        self.assertEqual(modes["3"]["address_space_bytes"], 0x1000000)
        self.assertEqual(modes["4"]["address_space_bytes"], 0x1000000)
        self.assertEqual(modes["1"]["reset_vector_fetch_addresses"],
                         ["0x00000", "0x00001", "0x00002", "0x00003"])
        self.assertEqual(modes["2"]["reset_vector_fetch_addresses"],
                         ["0x00000", "0x00002"])
        self.assertIn("ABWCR can select", result["abwcr_note"])

    def test_chip_select_area_windows_follow_h8_mode(self) -> None:
        result = audit.decode_reset_vector(b"\\x00\\x00\\x12\\x34")
        modes = result["all_h8_3002_modes"]

        # In 1-MiB modes each area is 128 KiB.
        self.assertEqual(modes["1"]["area_size_bytes"], 0x20000)
        self.assertEqual(modes["1"]["area_windows"][0]["start"], "0x000000")
        self.assertEqual(modes["1"]["area_windows"][0]["end"], "0x01FFFF")
        self.assertEqual(modes["1"]["area_windows"][1]["start"], "0x020000")
        self.assertEqual(modes["1"]["area_windows"][2]["start"], "0x040000")
        self.assertEqual(modes["1"]["area_windows"][2]["chip_select_output"], "CS2")
        self.assertEqual(modes["1"]["area_windows"][4]["chip_select_output"], None)

        # In 16-MiB modes each area is 2 MiB: CS1 and CS2 start at
        # the common Yamaha-style 0x200000 and 0x400000 area boundaries.
        self.assertEqual(modes["3"]["area_size_bytes"], 0x200000)
        self.assertEqual(modes["3"]["area_windows"][0]["end"], "0x1FFFFF")
        self.assertEqual(modes["3"]["area_windows"][1]["start"], "0x200000")
        self.assertEqual(modes["3"]["area_windows"][1]["end"], "0x3FFFFF")
        self.assertEqual(modes["3"]["area_windows"][1]["chip_select_output"], "CS1")
        self.assertEqual(modes["3"]["area_windows"][2]["start"], "0x400000")
        self.assertEqual(modes["3"]["area_windows"][2]["end"], "0x5FFFFF")
        self.assertEqual(modes["3"]["area_windows"][2]["chip_select_output"], "CS2")
        self.assertEqual(modes["3"]["area_windows"][3]["start"], "0x600000")
        self.assertEqual(modes["3"]["area_windows"][3]["chip_select_output"], "CS3")

        # A 1-MiB IC15 fits inside one 2-MiB CS0 area, but not one 128-KiB
        # CS0 area. This favours Modes 3/4 when IC15 is selected solely by CS0.
        self.assertFalse(modes["1"]["main_rom_1mib_capacity_fits_one_cs0_area"])
        self.assertFalse(modes["2"]["main_rom_1mib_capacity_fits_one_cs0_area"])
        self.assertTrue(modes["3"]["main_rom_1mib_capacity_fits_one_cs0_area"])
        self.assertTrue(modes["4"]["main_rom_1mib_capacity_fits_one_cs0_area"])

        selected = audit.decode_reset_vector(b"\\x00\\x00\\x12\\x34", 4)
        self.assertEqual(selected["selected_h8_mode"]["area_windows"][2]["start"],
                         "0x400000")

    def test_chip_select_pins_are_gated_by_port8_ddr_after_reset(self) -> None:
        result = audit.decode_reset_vector(b"\\x00\\x00\\x12\\x34")
        modes = result["all_h8_3002_modes"]
        expected = {
            "CS0": ("P8_4", 93, "0x10", "output", True, False),
            "CS1": ("P8_3", 92, "0x08", "input", False, True),
            "CS2": ("P8_2", 91, "0x04", "input", False, True),
            "CS3": ("P8_1", 90, "0x02", "input", False, True),
        }
        for mode in modes.values():
            cs = mode["chip_select_pin_and_reset_direction"]
            self.assertEqual(set(cs), set(expected))
            for name, values in expected.items():
                port_pin, package_pin, ddr_mask, direction, enabled, ddr_write = values
                self.assertEqual(cs[name]["port_pin"], port_pin)
                self.assertEqual(cs[name]["package_pin"], package_pin)
                self.assertEqual(cs[name]["p8ddr_mask"], ddr_mask)
                self.assertEqual(cs[name]["direction_after_reset"], direction)
                self.assertEqual(cs[name]["enabled_after_reset"], enabled)
                self.assertEqual(cs[name]["ddr_write_required_after_reset"], ddr_write)
                self.assertEqual(cs[name]["p8ddr_address_low16"], "0xFFCD")
                self.assertEqual(cs[name]["p8ddr_address_mode1_2"], "0x0FFFCD")
                self.assertEqual(cs[name]["p8ddr_address_mode3_4"], "0xFFFFCD")
                self.assertEqual(cs[name]["p8ddr_reset_value"], "0xF0")
                expected_bit = {"CS0": 4, "CS1": 3, "CS2": 2, "CS3": 1}[name]
                expected_mask = {"CS0": "0x10", "CS1": "0x08", "CS2": "0x04", "CS3": "0x02"}[name]
                self.assertEqual(cs[name]["p8ddr_bit"], expected_bit)
                self.assertEqual(cs[name]["enable_mask"], expected_mask)

    def test_one_megabyte_modes_reject_pc_above_one_megabyte(self) -> None:
        # Reset vector candidate = 0x00123456; fits 16 MiB, not 1 MiB.
        vector = b"\x00\x12\x34\x56"
        mode1 = audit.decode_reset_vector(vector, 1)
        mode2 = audit.decode_reset_vector(vector, 2)
        mode3 = audit.decode_reset_vector(vector, 3)
        mode4 = audit.decode_reset_vector(vector, 4)
        self.assertFalse(mode1["selected_h8_mode"]["reset_pc_fits_address_space"])
        self.assertFalse(mode2["selected_h8_mode"]["reset_pc_fits_address_space"])
        self.assertTrue(mode3["selected_h8_mode"]["reset_pc_fits_address_space"])
        self.assertTrue(mode4["selected_h8_mode"]["reset_pc_fits_address_space"])
        self.assertIsNotNone(mode1["selected_h8_mode"]["warning"])
        self.assertIsNone(mode3["selected_h8_mode"]["warning"])

    def test_cs1x_physical_h8_package_pin_numbers(self) -> None:
        pins = audit.H8_3002_PACKAGE_PINS
        self.assertEqual(pins["MD0"]["pin"], 75)
        self.assertEqual(pins["MD1"]["pin"], 76)
        self.assertEqual(pins["MD2"]["pin"], 77)
        self.assertEqual(pins["A20"]["pin"], 2)
        self.assertEqual(pins["A21"]["pin"], 1)
        self.assertEqual(pins["A22"]["pin"], 100)
        self.assertEqual(pins["A23"]["pin"], 99)

    def test_measured_cs1x_md_pins_infer_modes_three_and_four(self) -> None:
        mode3 = audit.decode_reset_vector(
            b"\x00\x00\x12\x34", md0=1, md1=1, md2=0
        )
        self.assertEqual(mode3["selected_h8_mode"]["mode"], 3)
        self.assertEqual(
            mode3["measured_md_pin_levels"]["conventional_code_md2_md1_md0"],
            "011",
        )
        self.assertEqual(
            mode3["measured_md_pin_levels"]["MD0"],
            {"package_pin": 75, "level": 1},
        )
        self.assertEqual(mode3["selected_h8_mode"]["initial_bus_width_bits"], 8)

        mode4 = audit.decode_reset_vector(
            b"\x00\x00\x12\x34", md0=0, md1=0, md2=1
        )
        self.assertEqual(mode4["selected_h8_mode"]["mode"], 4)
        self.assertEqual(
            mode4["measured_md_pin_levels"]["conventional_code_md2_md1_md0"],
            "100",
        )
        self.assertEqual(
            mode4["measured_md_pin_levels"]["MD2"],
            {"package_pin": 77, "level": 1},
        )
        self.assertEqual(mode4["selected_h8_mode"]["initial_bus_width_bits"], 16)

    def test_partial_or_unsupported_md_pin_measurements_are_rejected(self) -> None:
        with self.assertRaisesRegex(ValueError, "provide all three"):
            audit.decode_reset_vector(b"\x00\x00\x00\x00", md0=1)
        with self.assertRaisesRegex(ValueError, "not one of the documented"):
            audit.decode_reset_vector(
                b"\x00\x00\x00\x00", md0=0, md1=0, md2=0
            )
        with self.assertRaisesRegex(ValueError, "conflicts with measured"):
            audit.decode_reset_vector(
                b"\x00\x00\x00\x00", 3, md0=0, md1=0, md2=1
            )

    def test_cs1x_sram_part_pinout_and_capacity(self) -> None:
        sram = audit.CS1X_M5M5256CFP
        self.assertEqual(sram["organization_words"], 32768)
        self.assertEqual(sram["organization_bits"], 8)
        self.assertEqual(sram["capacity_bytes"], 0x8000)
        self.assertEqual(sram["package"], "28-pin 450-mil SOP")
        pins = sram["pins"]
        self.assertEqual(pins["A14"], 1)
        self.assertEqual(pins["A0"], 10)
        self.assertEqual(pins["DQ1"], 11)
        self.assertEqual(pins["DQ8"], 19)
        self.assertEqual(pins["CS"], 20)
        self.assertEqual(pins["OE"], 22)
        self.assertEqual(pins["WE"], 27)
        self.assertEqual(pins["VCC"], 28)
        self.assertEqual(pins["GND"], 14)
        self.assertEqual(sram["control_active_levels"], {
            "CS": "low", "OE": "low", "WE": "low"
        })

    def test_cs1x_mode34_cpu_memory_map_is_evidence_gated(self) -> None:
        mode3 = audit.describe_cs1x_candidate_cpu_memory_map(3)
        mode4 = audit.describe_cs1x_candidate_cpu_memory_map(4)
        self.assertTrue(mode3["applicable"])
        self.assertTrue(mode4["applicable"])
        self.assertFalse(mode3["production_map_assigned"])
        self.assertFalse(mode4["production_map_assigned"])

        sram3 = mode3["devices"]["IC16_IC17_SRAM_PAIR"]
        sram4 = mode4["devices"]["IC16_IC17_SRAM_PAIR"]
        for sram in (sram3, sram4):
            self.assertEqual(sram["chip_select_candidate"], "CS1")
            self.assertEqual(sram["candidate_start"], "0x200000")
            self.assertEqual(sram["candidate_end"], "0x20FFFF")
            self.assertEqual(sram["aggregate_capacity_bytes"], 0x10000)
            self.assertEqual(sram["per_chip_capacity_bytes"], 0x8000)
            self.assertFalse(sram["cs1_ce_continuity_verified"])
            self.assertEqual(sram["write_lane_from_cs1x_schematic"]["IC16"].split()[0], "LWR")
            self.assertEqual(sram["write_lane_from_cs1x_schematic"]["IC17"].split()[0], "HWR")

        ic15 = mode3["devices"]["IC15_MAIN_ROM"]
        self.assertEqual(ic15["chip_select"], "CS0")
        self.assertEqual(ic15["physical_capacity_bytes"], 0x100000)
        self.assertIsNone(ic15["used_rom_offset_range"])

        self.assertEqual(sram3["area_bus_width_required"], "16-bit candidate for the even/odd byte-lane pair")
        self.assertEqual(sram3["abwcr_control"]["register_bit"], "ABW1")
        self.assertEqual(sram3["abwcr_control"]["value_for_16bit_access"], 0)
        self.assertTrue(sram3["abwcr_control"]["firmware_must_change_after_reset_in_mode3"])
        self.assertFalse(sram4["abwcr_control"]["firmware_must_change_after_reset_in_mode4"])

        swp = mode3["devices"]["IC18_SWP00"]
        self.assertEqual(swp["candidate_register_start"], "0x400000")
        self.assertEqual(swp["candidate_register_end"], "0x4007FF")
        self.assertEqual(swp["host_address_inputs"], "A0-A10")
        self.assertEqual(swp["data_bus_connection"], "H8 D8-D15 (upper byte lane)")
        self.assertEqual(swp["abwcr_control_candidate"]["register_bit"], "ABW2")
        self.assertEqual(swp["abwcr_control_candidate"]["value_for_8bit_access"], 1)
        self.assertTrue(swp["abwcr_control_candidate"]["firmware_must_change_after_reset_in_mode4"])
        self.assertEqual(swp["schematic_paths"]["CS2"], "confirmed")

        p8ddr = mode3["p8ddr_interpretation"]
        self.assertEqual(p8ddr["register_address_low16"], "0xFFCD")
        self.assertEqual(p8ddr["register_address_mode1_2"], "0x0FFFCD")
        self.assertEqual(p8ddr["register_address_mode3_4"], "0xFFFFCD")
        self.assertEqual(p8ddr["absolute_operand_values_that_reach_mode3_4_register"],
                         ["@0xFFCD:16", "@0xCD:8"])
        self.assertEqual(p8ddr["reset_value"], "0xF0")
        self.assertEqual(p8ddr["reset_outputs"], ["CS0"])
        self.assertEqual(p8ddr["reset_inputs"], ["CS1", "CS2", "CS3"])
        self.assertEqual(
            p8ddr["value_if_firmware_enables_cs1_cs2_cs3_and_leaves_cs0_enabled"],
            "0xFE",
        )
        self.assertEqual(sram3["cs1_enable_control"]["cpu_package_pin"], 92)
        self.assertEqual(sram3["cs1_enable_control"]["p8ddr_address_mode3_4"], "0xFFFFCD")
        self.assertEqual(sram3["cs1_enable_control"]["required_action"],
                         "write P8DDR bit 3 = 1 before external SRAM access")
        self.assertEqual(swp["cs2_enable_control"]["cpu_package_pin"], 91)
        self.assertEqual(swp["cs2_enable_control"]["required_action"],
                         "write P8DDR bit 2 = 1 before external SWP00 access")

        abwcr = mode3["abwcr_interpretation"]
        self.assertEqual(abwcr["register_address_low16"], "0xFFEC")
        self.assertEqual(abwcr["register_address_mode1_2"], "0x0FFFEC")
        self.assertEqual(abwcr["register_address_mode3_4"], "0xFFFFEC")
        self.assertEqual(abwcr["absolute_operand_values_that_reach_mode3_4_register"],
                         ["@0xFFEC:16", "@0xEC:8"])
        self.assertEqual(abwcr["minimum_candidate_value_if_area1_is_16bit_and_area2_is_8bit"]["mode3"]["after_area1_clear"], "0xFD")
        self.assertEqual(abwcr["minimum_candidate_value_if_area1_is_16bit_and_area2_is_8bit"]["mode4"]["after_area2_set"], "0x04")

        ic9 = mode3["devices"]["IC9_DECODER"]
        self.assertEqual(ic9["chip_select_input"], "CS3")
        self.assertEqual(ic9["additional_inputs"], ["RD", "A19"])
        self.assertEqual(ic9["downstream_output_nets"], "unresolved")

    def test_cs1x_cpu_candidate_map_is_not_promoted_in_modes_one_or_two(self) -> None:
        for mode in (1, 2):
            result = audit.describe_cs1x_candidate_cpu_memory_map(mode)
            self.assertFalse(result["applicable"])
            self.assertFalse(result["production_map_assigned"])

    def test_invalid_h8_mode_is_rejected(self) -> None:
        with self.assertRaisesRegex(ValueError, "one of 1, 2, 3 or 4"):
            audit.decode_reset_vector(b"\x00\x00\x00\x00", 0)

    def test_audit_requires_exact_one_mib_size(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            path = pathlib.Path(tmp) / "bad-main.bin"
            path.write_bytes(b"not-a-main-rom")
            with self.assertRaisesRegex(ValueError, "exactly 0x100000"):
                audit.audit_main_rom(path)

    def test_audit_hashes_raw_image_and_reports_reference_word_swap(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            candidate = root / "candidate.bin"
            reference = root / "reference.bin"
            image = bytearray(audit.MAIN_ROM_SIZE)
            image[:4] = b"\x00\x00\x12\x34"
            image[0x100:0x104] = b"\x11\x22\x33\x44"
            candidate.write_bytes(image)
            reference.write_bytes(
                audit.swap_adjacent_bytes_in_16bit_words(bytes(image))
            )

            result = audit.audit_main_rom(candidate, reference, h8_mode=4)
            self.assertEqual(result["actual_untouched_image"]["size_bytes"],
                             audit.MAIN_ROM_SIZE)
            self.assertEqual(result["actual_untouched_image"]["sha256"],
                             audit.digest_bytes(bytes(image))["sha256"])
            comparison = result["reference_comparison"]
            self.assertFalse(comparison["raw_byte_identical"])
            self.assertTrue(comparison["diagnostic_word_byte_swap_identical"])
            self.assertEqual(result["identity_status"],
                             "matches-local-reference-after-diagnostic-word-byte-swap")
            self.assertEqual(candidate.read_bytes(), bytes(image))

    def test_reference_must_also_be_one_mib(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            candidate = root / "candidate.bin"
            reference = root / "reference.bin"
            candidate.write_bytes(bytes(audit.MAIN_ROM_SIZE))
            reference.write_bytes(b"short")
            with self.assertRaisesRegex(ValueError, "Reference Main ROM"):
                audit.audit_main_rom(candidate, reference)


if __name__ == "__main__":
    unittest.main()
