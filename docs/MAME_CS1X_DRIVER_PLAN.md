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

**No production CPU address map is assigned yet.** The CS1x DM schematic shows the CPU-side memory bus as A0–A19, with IC15 selected by CS0 and the SRAM byte lanes controlled by LWR/HWR plus RD. IC9 uses CS3, RD and A19 in its decode input set. Those observations do not identify the exact area boundaries, chip-enable equations, mirrors or the H8 operating mode.

Do not use the Google-derived `0x200000-0x20ffff` SRAM window or MU10's `0x400000-0x4007ff` SWP00 window as CS1x candidates. Both numbers are unverified cross-model guesses. A0–A19 is consistent with a 1-MiB external address space, while H8/3002 modes 3/4 add A20–A23 address functions on pins that are ports in modes 1/2. The schematic transcription has not yet shown those upper address nets leaving the CPU. This favours investigating modes 1/2 first, but the actual MD2–MD0 strap must be read from the board before setting it.

- IC15 is connected to the reset-address region through CS0/RD; base address zero is expected for reset-vector fetch, but the complete 1-MiB window/overlay behaviour remains unverified.
- IC16 and IC17 are separate SRAM byte lanes (LWR and HWR) and must be decoded together; their CPU window and mirrors remain unknown.
- IC18 SWP00 is selected by CS2 and uses HWR/RD plus A0–A10/D8–D15; its CPU-side base and mirrors remain unknown.
- Do not copy AN1x's NVRAM window or MU10's SWP00 window.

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

## 11. H8/3002 operating-mode constraint

The Renesas HD6413002 hardware manual confirms four external modes: Mode 1 = 1 MiB / 8-bit initial bus; Mode 2 = 1 MiB / 16-bit; Mode 3 = 16 MiB / 8-bit; Mode 4 = 16 MiB / 16-bit. A20–A23 are multiplexed with PA4–PA7 and become address outputs only in Modes 3/4. The initial ABWCR values are FFh in Modes 1/3 and 00h in Modes 2/4; ABWCR can subsequently select 8- or 16-bit access independently per area.

The CS1x DM drawing explicitly shows A0–A19 in its CPU/main-memory section and A19 at IC9. It does not yet show the upper A20–A23 nets leaving the CPU. This is evidence to investigate Modes 1/2 first, but it does not establish the actual MD2–MD0 strap or whether PA4–PA7 are used as upper address lines elsewhere. Read the strap from the real board before selecting a mode.

The earlier 0x200000 SRAM and 0x400000 SWP00 values have been withdrawn as CS1x hypotheses. The latter is the MAME MU10 window; neither value is supported by a CS1x pin-to-net trace. The ROM audit tool reports all four H8/3002 modes and accepts optional `--h8-mode` only after the actual straps are measured. Full analysis: [CS1x H8/3002 mode and reset analysis](CS1X_H8_3002_MODE_AND_RESET_ANALYSIS.md).


## 12. Corrected interpretation of external address pins

The CS1x service-manual CPU/memory section labels the external main memory bus A0–A19. The H8/3002 pin-mode table clarifies that A20, A21, A22 and A23 are multiplexed with PA7, PA6, PA5 and PA4 respectively, and become address outputs only in Modes 3/4. In Modes 1/2 those pins retain the PA port functions. The currently transcribed DM schematic has not shown A20–A23 as routed external address nets; it explicitly names A0–A19 for IC15/SRAM and uses A19 at IC9.

This is positive evidence to investigate 1-MiB modes 1/2, not enough to conclude which of Mode 1 (8-bit reset bus) or Mode 2 (16-bit reset bus) is fitted. Trace MD0/MD1/MD2 and the CPU's A20–A23/PA4–PA7 pins on the actual board before determining the mode. The 0x200000 SRAM and 0x400000 SWP00 values are therefore removed from the CS1x map candidate list; they were not based on CS1x net evidence.

References:
- CS1x Service Manual, DM drawing 8811294 printed p.62: CPU/memory block labels A0–A19, IC15/IC16/IC17 and CS0/CS1/CS2/CS3; IC9 decode input set includes CS3/RD/A19.
- HD6413002 Hardware Manual, Table 1-2, pin assignments: A23/A22/A21/A20 functions are multiplexed on PA4/PA5/PA6/PA7 and active as address signals in Modes 3/4.
- HD6413002 Hardware Manual, Table 3-1: Modes 1/2 = 1 MiB; Modes 3/4 = 16 MiB.
