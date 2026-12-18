# CS1x MAME host-driver plan (evidence-gated)

This note evaluates the proposed `ymcs1x.cpp` MAME driver against the CS1x service manual and existing MAME Yamaha machine drivers. It is a host-machine research plan, not a claim that the CS1x driver is implemented or bootable.

## 1. Correct CPU target

The CS1x DM board uses Hitachi **HD6413002FP16 (H8/3002)**, not the MU50's HD6413003TF12 (H8/3003). Configure the host as `H83002` at the documented 16 MHz. The MAME AN1x driver is a useful H8/3002 example, while MU10 is the closer sound-family example because it combines H8/3002 and SWP00.

Do not copy MU50's H8/3003 CPU declaration or CPU-side firmware assumptions.

## 2. Main CPU memories: capacities and provisional map

The CS1x service manual's DM parts list identifies:
- IC15: 272AV*** / XR725C00, MAIN ROM, **8 Mbit** (nominally 1 MiB, not 512 KiB).
- IC16 and IC17: M5M5256CFP-70LL SRAM, **256 Kbit each**. The M5M5256 family is 32K x 8; two devices on the 16-bit CPU data bus provide 32K words / 64 KiB total byte capacity.
- IC18: SWP00.

This means the Google suggestion's 512-KiB main-ROM size is inconsistent with the service-manual 8-Mbit part designation. Do not truncate an 8-Mbit ROM image to 512 KiB.

**The complete CS1x CPU map is not yet final, but the H8 area decoder now gives a strong model-specific candidate.** The HD6413002 has eight external areas. In Modes 3/4 each area is 2 MiB; its CS0–CS3 pins can output select strobes for Areas 0–3:

| H8 area / select | Mode 3/4 address range | CS1x device path | Current interpretation |
|---|---:|---|---|
| Area 0 / CS0 | `0x000000-0x1FFFFF` | IC15 MAIN ROM | Direct CS0/RD connection confirmed; 1-MiB IC15 capacity fits within this 2-MiB area. Exact unused half / aliasing not yet traced. |
| Area 1 / CS1 | `0x200000-0x3FFFFF` | IC16/IC17 SRAM | Strong candidate for the two 32-KiB byte-lane SRAMs; exact CE path and local window still need pin-to-net confirmation. |
| Area 2 / CS2 | `0x400000-0x5FFFFF` | IC18 SWP00 | Direct CS2 connection confirmed. With CA0–CA10, the device-local register window is a strong candidate at `0x400000-0x4007FF`; upper-area mirror behavior is unresolved. |
| Area 3 / CS3 | `0x600000-0x7FFFFF` | IC9 decode network | CS3, RD and A19 are IC9 inputs; exact output-to-device routing remains open. |

This is materially stronger than copying a MU10 map: it follows the CS1x schematic's own CS0/CS2 connections and the H8/3002 hardware manual's area sizes. It is still a **candidate Mode 3/4 map**, not a verified final decode.

In Modes 1/2 each area is only 128 KiB: CS0 area0 is `0x00000-0x1FFFF`, CS1 area1 `0x20000-0x3FFFF`, CS2 area2 `0x40000-0x5FFFF`, and CS3 area3 `0x60000-0x7FFFF`. A 1-MiB IC15 selected by CS0 cannot occupy a single 128-KiB area in those modes without additional external decoding or combining select logic, neither of which is apparent in the current CS0-to-IC15 transcription. This makes Modes 3/4 substantially more likely. The actual MD2–MD0 levels still must be traced before choosing between Mode 3 (8-bit reset bus) and Mode 4 (16-bit reset bus).

In Modes 3/4, A20 is an address output; A21–A23 become valid when BRCR bits 7–5 are cleared. Record the firmware's BRCR setup and the actual board pin connections rather than assuming the upper address pins are active from reset. The H8 internal area decoder produces the CSn area selects; that is distinct from each memory chip's smaller local address pins.

The current CS1x signal facts remain:
- IC15 is selected by CS0/RD at the reset-vector region.
- IC16 and IC17 are separate SRAM byte lanes controlled by LWR/HWR plus RD; the CS1 CE path must be verified.
- IC18 SWP00 is selected by CS2 and uses HWR/RD plus A0–A10/D8–D15.
- IC9 receives CS3, RD and A19.
- Do not copy AN1x's NVRAM layout or MU10's device population.

## 3. SWP00 host interface

CS1x IC18 is SWP00 at 33.8688 MHz. The service manual identifies its host-side control signals as CS2, HWR, and RD, plus A0-A10 and D8-D15. This is strong evidence for the device and bus interface, but it does **not** by itself establish the CPU address range or prove that the MU10 register map can be copied unchanged.

Use the MAME MU10 SWP00 integration as the first code reference. Derive the CS1x address decode from the actual CS2/decoder nets on the DM schematic; keep any provisional register window explicitly marked as provisional. Do not confuse the SWP00's waveform-ROM MA/MD bus with the H8 host register bus.

## 4. Panel, keyboard and auxiliary controller

The CS1x service manual identifies an HD63B05V0-family controller on the separate MKS2 board (keyboard subsystem). The H8/3002 pin table labels RXD1 as keyboard receive. Therefore:
- the separate MCU should be treated as the keyboard-side controller, not casually described as a generic panel CPU;
- the front-panel switches/LEDs and analog controls are also connected through the DM board's shift register, decoders, analog multiplexer and H8 I/O/ADC paths;
- six sound-control knobs are analog inputs, not necessarily serial data from the MKS2 MCU.

A temporary stub may be enough to test reset-vector execution, but it is not a faithful keyboard/panel model and may cause firmware startup to stall or report a test failure. Log every H8 port, ADC and SCI access before inventing return values.

## 5. Recommended implementation order

1. Add a new `ymcs1x.cpp` skeleton using `H83002` at 16 MHz.
2. Load only the user-supplied CS1x IC15 image in a 1-MiB main-ROM region after validating its actual size and hash. Do not rename a MU50 image as CS1x firmware.
3. Implement only the memory windows supported by the schematic; keep uncertain decodes as TODOs, not fabricated mappings.
4. Add reset, CPU port and ADC logging; run with MAME debugger and capture the first unmapped accesses.
5. Implement CS2/SWP00 host register window from schematic tracing, then connect the already researched SWP00 sound device and its Wave Row ROMs.
6. Add the HD63B05V0 keyboard MCU and DM shift-register/ADC paths incrementally, using logs and test-mode behavior to guide the work.
7. Add the source to `scripts/target/mame/yamaha.lua` and register the system with `SYST` only after the skeleton compiles.

## 6. Claims that must not be treated as established

- CPU ROM map end address based only on the Google text.
- SRAM base address and mirror behavior.
- SWP00 CPU register base address copied from MU50/MU10.
- A direct serial link from the front panel to a generic PKS/PNL MCU.
- A 512-KiB IC15 dump being complete when the service manual lists an 8-Mbit main ROM.
- IC20/IC21 Wave Row chip-select and address wiring inferred from the MU50 ROM layout.

## References

- Yamaha CS1x Service Manual, DM board component list, CPU pin description and DM circuit diagram.
- MAME `src/mame/yamaha/yman1x.cpp`: H8/3002, 16-MHz clock, ROM/NVRAM skeleton and HD6305V0 auxiliary CPU example.
- MAME `src/mame/yamaha/ymmu10.cpp`: closest H8/3002 + SWP00 machine reference.
- MAME `src/mame/yamaha/ymmu50.cpp`: useful SWP00-family comparison, but uses the different H8/3003 host.


## 7. Schematic trace update (DM sheet / printed page 62)

The DM circuit diagram has now been inspected as a full-page schematic (service-manual PDF page corresponding to printed sheet 62). The following net relationships are supported by the drawing and its pin/parts tables:

- IC15 MAIN ROM is on the H8 data/address bus and uses **CS0** plus read control.
- IC16 and IC17 are separate SRAM byte lanes: IC16 is associated with **LWR**, IC17 with **HWR**, and both use the read path. Their CE/OE/WE wiring must be traced as separate nets; do not model them as two independent 32-KiB devices on separate address spaces.
- IC18 SWP00 has **CS2**, **HWR**, **RD**, A0–A10 and D8–D15 on its host interface.
- IC9 is the **TC74HC139 dual 2-to-4 decoder** (parts list); the schematic signal extraction identifies its relevant select inputs as **CS3, RD and A19**. It is not the panel decoder.
- IC12 is the **SN74HC138 3-to-8 decoder** used for panel switch/control scanning. Do not assign IC12 a CPU memory-window role.
- IC22 is an inverter in the Wave Row interface. The Wave Row ROM bus is distinct from the SWP00 host-register bus.

The screenshot confirms the broad topology but not every individual IC9 output-to-CE/OE connection at sufficient resolution for a final Boolean decode. Therefore the exact address window and mirror behavior remain **unresolved** pending a pin-to-net trace of the decoder outputs and H8 bus-control configuration.

## 8. MAME MU10 source comparison: exact code, not a CS1x map

Current MAME `src/mame/yamaha/ymmu10.cpp` provides this MU10 map:

- Main ROM: `0x000000-0x07ffff`
- SWP00 host registers: `0x400000-0x4007ff`
- Work RAM: `0x600000-0x607fff` (32 KiB)
- H8/3002 clock: 12 MHz in that driver
- SWP00 clock: device default 33.8688 MHz
- SWP00 wave ROM window: `0x000000-0x3fffff`

This is useful as a proven MAME integration pattern for the H8/3002 + SWP00 combination, but it is **not** a valid CS1x memory map: the CS1x service manual specifies a 16-MHz H8/3002, an 8-Mbit IC15 main ROM, and two 256-Kbit SRAMs. The MU10 512-KiB ROM, 32-KiB RAM and 12-MHz clock must not be copied into the CS1x driver.

The MU10 source also confirms that MAME's SWP00 device can be mapped as an H8 sub-device and given a separate 24-bit Wave Row ROM address space. That device-level integration is reusable; only the CS1x host-side decode and its physical Wave Row population need to be established independently.

## 9. Next evidence needed before writing the map

1. Trace the two IC9 decoder sections pin-by-pin from CS3/RD/A19 to their output nets, then follow those nets to the CE/OE pins of IC16/IC17 and any other selected devices.
2. Identify whether CS1 directly selects SRAM and whether CS3/IC9 selects peripheral or upper-address aliases.
3. Read the H8/3002 bus-controller initialization from a genuine CS1x IC15 ROM dump (not the MU50/MU10 ROM) to establish the programmed CS area boundaries.
4. Only then declare the CPU address map and add the corresponding MAME `address_map` entries.


## 10. IC15 firmware availability check

The CS1x v1.05 OS EPROM listing describes a **single physical EPROM** and documents the front-panel boot chord [0, -, ENTER] for displaying the installed OS version. It does not offer a downloadable BIN/HEX image. A public Gearspace thread dated 2026-09-26 specifically asks for any CS1x IC15 firmware dump and has zero replies in the page currently indexed. This is evidence that a public dump was not located in these checks, not proof that no dump exists elsewhere.

The user's inspected uploaded archive audit also contains no CS1x IC15 image: its identified CPU firmware files are MU50 BIOS alternatives, not CS1x firmware. Do not use any of those MU50 BIOS images as the CS1x main ROM.

Practical consequence: without a genuine IC15 dump, firmware-driven discovery of the H8 bus-controller registers and startup access sequence cannot be completed from the current files. The remaining route is either (a) obtain a readout from a real CS1x IC15 / v1.05 EPROM, or (b) finish a fully manual schematic net trace and keep uncertain H8 chip-select area boundaries provisional.

## 11. H8/3002 operating modes and the CS1x chip-select areas

The Renesas HD6413002 manual defines:
- Modes 1/2: 1-MiB external space; each area is 128 KiB.
- Modes 3/4: 16-MiB external space; each area is 2 MiB.
- The H8 bus controller can drive CS0–CS3 for Areas 0–3. These are area-select strobes, not arbitrary model-specific register addresses.
- Mode 1/3 starts with an 8-bit bus (ABWCR FFh); Mode 2/4 starts with a 16-bit bus (ABWCR 00h). ABWCR can subsequently select 8/16-bit access per area.
- In Modes 3/4 A20 is an address output; A21–A23 become valid when BRCR bits 7–5 are cleared.

This produces the most coherent CS1x candidate map from the actual device wiring: IC15/CS0 -> Area 0 at 0x000000; IC18/SWP00/CS2 -> Area 2 at 0x400000; and likely IC16/IC17 SRAM through CS1 -> Area 1 at 0x200000. IC9's CS3/RD/A19 inputs are consistent with additional decode in Area 3 at 0x600000. The ROM capacity (8 Mbit = 1 MiB) also fits inside a single 2-MiB CS0 area in Modes 3/4, while it does not fit inside the 128-KiB CS0 area in Modes 1/2 without additional external decode.

Therefore Modes 3/4 are now **strongly favoured**, but not yet confirmed. The remaining decisive check is the physical MD2–MD0 strap on IC11 (and, to select Mode 3 vs 4, the initial bus width/data-lane wiring). The ROM audit tool reports all four modes and their CS area windows; do not pass `--h8-mode` until the actual straps have been measured. Full analysis: [CS1x H8/3002 mode and reset analysis](CS1X_H8_3002_MODE_AND_RESET_ANALYSIS.md).


## 12. Address-pin transcription versus internal CS-area decode

The CS1x DM schematic transcription names A0–A19 in the CPU/memory block; that does not, by itself, prove that the CPU is in a 1-MiB mode. The H8/3002 has an internal area decoder that generates CS0–CS3 from the CPU's address and mode configuration. In Modes 3/4 the areas are 2 MiB each, so a CS2 connection to SWP00 corresponds to Area 2 at 0x400000 even though SWP00 itself only receives the local A0–A10 register address bus. Similarly, a CS0-connected 1-MiB main ROM fits inside the 2-MiB Area 0.

The absence of A20–A23 in a text summary of the chip-to-memory local wiring is not proof that Modes 1/2 are used. The CPU's upper-address functions are mode-dependent; the exact MD2–MD0 strap and BRCR setup remain to be read from the board/firmware. The earlier claim that visible A0–A19 favoured Modes 1/2 is withdrawn.

References:
- CS1x Service Manual, DM drawing 8811294 printed p.62: IC15 connected to CS0, IC18 SWP00 to CS2, IC9 inputs include CS3/RD/A19.
- HD6413002 Hardware Manual, Section 6.3.1/Figure 6-2: area sizes 128 KiB in Modes 1/2 and 2 MiB in Modes 3/4.
- HD6413002 Hardware Manual, Section 6.3.2: CS0–CS3 select Areas 0–3.
- HD6413002 Hardware Manual, Sections 3.4.3–3.4.4 and Table 3-3: upper address pins and BRCR behavior in Modes 3/4.


## 13. MAME H8/3002 and SWP00 API cross-check (MAME master, 2026-12-15)

The current MAME source was inspected directly:

- `src/devices/cpu/h8/h83002.h` exposes `set_mode_a20()` and `set_mode_a24()`.
- `src/devices/cpu/h8/h8.cpp` sets advanced H8 mode for H8H-derived CPUs and defaults `m_mode_a20 = false`; this yields a 24-bit program address space. The H8/3002 constructor can explicitly call `set_mode_a24()` to make the intended Mode 3/4 address width clear in the CS1x driver. `set_mode_a20()` would instead restrict the program space to 20 bits and must not be used for the current Mode 3/4 candidate.
- `src/devices/sound/swp00.h` defines `swp00_device` as a 24-bit Wave ROM interface and provides `map(address_map &map)` for the 11-bit host register interface.
- `src/devices/sound/swp00.cpp` maps the host register block as `0x000-0x7ff`; the Wave ROM address space is the separate 24-bit `device_rom_interface`.
- MAME `src/mame/yamaha/ymmu10.cpp` maps SWP00 host registers to 0x400000-0x4007FF. The H8 area decoder explains why that base is Area 2 in Modes 3/4. This remains a code-level comparator; the CS1x gets its own Area2/CS2 connection from its service-manual DM drawing.
- MAME `src/mame/yamaha/yman1x.cpp` uses `H83002(config, ..., 16_MHz_XTAL)`, confirming the correct CPU device type and clock pattern for the CS1x. Its own memory population/map is different and must not be copied.

Recommended CS1x machine-config pattern once the physical strap is confirmed:
```cpp
H83002(config, m_maincpu, 16_MHz_XTAL);
m_maincpu->set_mode_a24(); // H8/3002 Modes 3/4: 24-bit external area map
m_maincpu->set_addrmap(AS_PROGRAM, &cs1x_state::cs1x_map);

SWP00(config, m_swp00);
m_swp00->set_addrmap(0, &cs1x_state::swp00_wave_map);
```

The snippet intentionally does not include a finalized `cs1x_map` or SWP00 Wave ROM map. The current evidence favours 24-bit Modes 3/4 and the CS2 Area 2 base, but:
- MD2–MD0 still must establish Mode3 vs Mode4.
- CS1-to-IC16/IC17 CE wiring remains unverified.
- the CS2 register window's mirroring/gating and IC9 Area3 outputs remain to be traced.
- IC20 BYTE/data-lane wiring, IC21 address/CE/OE wiring and IC22 signal inversion remain open.


## 13. SRAM byte-lane and ABWCR initialization hypothesis (2026-12-15)

The CS1x-specific H8 package pins are now recorded:
- /CS0 = IC11 pin 93 / P8_4 / P8DDR bit 4
- /CS1 = IC11 pin 92 / P8_3 / P8DDR bit 3
- /CS2 = IC11 pin 91 / P8_2 / P8DDR bit 2
- /CS3 = IC11 pin 90 / P8_1 / P8DDR bit 1

H8/3002 reset leaves /CS0 as an output and /CS1-/CS3 as inputs. If IC16/IC17 use /CS1, the CPU must set P8DDR bit 3 before relying on their SRAM contents.

IC16 and IC17 are each Mitsubishi M5M5256CFP-70LL, 32K x 8. The Yamaha DM sheet associates IC16's write input with /LWR and IC17's with /HWR; both are associated with /RD. The Renesas H8/3002 reference circuit shows two 32K x 8 chips as even/odd byte banks in Area 1 and maps the pair to 0x200000-0x20FFFF in Modes 3/4. This is now a strong candidate for the CS1x pair, but the actual /CS1-to-IC16/17 /CS-pin-20 and DQ-to-data-bus connections remain unverified.

The candidate byte-lane arrangement requires a 16-bit Area 1 access setting: ABWCR bit ABW1 (bit 1) = 0. SWP00 is an 8-bit host interface connected to H8 D8-D15, making 8-bit Area 2 access (ABWCR ABW2, bit 2 = 1) a strong but still firmware-checkable hypothesis.

ABWCR is at low address 0xFFEC. A zero selects 16-bit area access; a one selects 8-bit area access. Reset is FF in Modes 1/3 and 00 in Modes 2/4. If firmware changes only these two area bits, leaving all other bits at reset values, the expected search signatures are:
- Mode 3: FF -> FD (clear ABW1; Area 2 remains 8-bit).
- Mode 4: 00 -> 04 (Area 1 remains 16-bit; set ABW2 to 8-bit).

These values are not confirmed firmware constants. They are specific byte patterns to look for when a genuine IC15 dump becomes available. Do not hard-code them into a MAME driver until the firmware or bus capture verifies the writes.

See [CS1x CPU SRAM and H8 Area Map](CS1X_CPU_SRAM_AND_H8_AREA_MAP.md) for the pin-level ledger and explicit unresolved connections.



## 14. Port 8 reset state must be modeled before the external map is active

The H8/3002 hardware manual identifies P8DDR at 0xFFCD with reset value 0xF0. This means P8_4 /CS0 is already an output after reset, but P8_3 /CS1, P8_2 /CS2 and P8_1 /CS3 start as inputs.

For CS1x this yields a deterministic early-boot sequence:
1. Fetch reset vector and initial instructions through IC15 /CS0. This path is live at reset.
2. Firmware writes P8DDR to enable /CS1 before using the IC16/IC17 SRAM candidate.
3. Firmware enables /CS2 before SWP00 host register accesses.
4. Firmware enables /CS3 if its Area 3 decoder network is used.

P8DDR is a write-only register at 0xFFCD; its reset value is 0xF0. If firmware enables all three additional chip-selects while leaving /CS0 on, 0xFE is a useful but unverified value to search for in the future IC15 ROM dump. A read from P8DDR cannot be used to recover the current setting because the register reads as all ones.

The machine driver should model the P8DDR pin mux and the output enable state, not emit CS1-CS3 strobes from reset. The latest audit utility reports this reset state and the physical pins. See the CPU SRAM dossier for the pin table and tests.

Source: Renesas HD6413002 Hardware Manual, §9.5 Port 8: https://manuals.plus/m/f8c019dc08cc886f8870980ada947827a74c095cef554faf8bcdfc85c7695600



### Full address form for on-chip registers

The P8DDR register's low-16 table address is FFCD, but the effective address in Modes 3/4 is FFFFCD (Mode 1/2: 0FFFCD). ABWCR's low-16 table address is FFEC, but its effective address in Modes 3/4 is FFFFEC (Mode 1/2: 0FFFEC). A short absolute instruction may encode FFCD/FFEC and rely on sign extension. The MAME program map must use the mode-correct effective address, not blindly map a 16-bit offset into the bottom of the 16-MiB address space.

