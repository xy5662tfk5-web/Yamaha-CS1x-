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

Candidate CPU map for an initial MAME skeleton, still requiring confirmation against the DM schematic's CS0/CS1/CS2/CS3 and decoder logic:
- `0x000000-0x0fffff`: 1-MiB main ROM (consistent with the 8-Mbit device and the nearby AN1x H8/3002 driver).
- `0x200000-0x20ffff`: 64-KiB combined SRAM window is a plausible candidate from the two 32Kx8 devices, but the exact base, mirroring, and byte-lane wiring must be verified from the CS1x schematic before calling it final.
- Do not substitute AN1x's `0x200000-0x23ffff` NVRAM window: AN1x has a different memory population (two 128Kx8 SRAMs).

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
