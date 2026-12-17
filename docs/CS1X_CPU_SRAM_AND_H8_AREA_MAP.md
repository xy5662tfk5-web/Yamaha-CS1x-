# CS1x CPU SRAM pair and H8/3002 Area 1 investigation

**Date:** 2026-12-15  
**Scope:** Yamaha CS1x DM board, CPU IC11 (HD6413002FP16), Main ROM IC15, SRAM IC16/IC17 and SWP00 IC18.  
**Status:** strong candidate map with one critical CE continuity gap. This document is not a claim that the production memory map is fully proven.

## 1. CS1x-specific devices and bus signals

The CS1x service manual identifies:

| Reference | Fitted part | Organization | Role |
|---|---|---:|---|
| IC11 | HD6413002FP16 | H8/3002, 16 MHz | Main CPU |
| IC15 | Yamaha XR725C00 / 272AV*** | 8 Mbit = 1 MiB | Main OS ROM |
| IC16 | Mitsubishi M5M5256CFP-70LL | 32K x 8 = 32 KiB | SRAM byte lane |
| IC17 | Mitsubishi M5M5256CFP-70LL | 32K x 8 = 32 KiB | SRAM byte lane |
| IC18 | TC170C1205F-003 | SWP00 | Tone generator |

The DM schematic extraction records the CPU memory signals as CS0, LWR, HWR, RD, A0-A19 and D0-D15. IC15 uses CS0 and RD/OE. IC16 is associated with LWR and RD; IC17 is associated with HWR and RD. IC18 is selected by CS2 and uses HWR/RD on its 8-bit host interface.

Sources:
- Yamaha CS1x Service Manual, LSI pin table, DM sheet drawing 8811294 (printed p.62), IC parts list: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf
- Text-indexed DM circuit summary: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=52

## 2. Exact CPU chip-select package pins

The Yamaha CS1x LSI pin table gives these physical IC11 pins:

| Signal | IC11 pin | Port function | P8DDR bit |
|---|---:|---|---:|
| /CS0 | 93 | P8_4 | bit 4 |
| /CS1 | 92 | P8_3 | bit 3 |
| /CS2 | 91 | P8_2 | bit 2 |
| /CS3 | 90 | P8_1 | bit 1 |

These are the CS1x package pins and should take precedence over pin numbers copied from a different H8/3002 package table. H8/3002 documentation states that each CSn is active low; after reset CS0 is already an output, while CS1-CS3 remain inputs until their corresponding Port 8 DDR bits are set to one.

This has a firmware consequence: even if IC16/IC17 are connected to /CS1, their chip-select signal is not actively driven by the CPU immediately after reset. A booting firmware must configure P8DDR bit 3 before depending on that external SRAM pair. The reset vector and initial code can still execute from IC15/CS0.

Sources:
- Yamaha CS1x Service Manual, IC11 LSI pin table (printed p.16): https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf
- Renesas HD6413002 Hardware Manual, §6.3.2 and §9 Port 8: https://www.renesas.com/en/document/mah/microcomputer-h83002-hd6413002-hardware-manual

## 3. Exact M5M5256CFP device facts

The Mitsubishi M5M5256CFP family data book identifies the fitted CFP part family as a 28-pin 450-mil SOP SRAM organized as 32,768 words × 8 bits. Each device stores 32,768 bytes (0x8000). IC16 + IC17 therefore store 65,536 bytes (0x10000) in total.

The relevant 28-pin CFP pinout is:

| Pin | Signal | Pin | Signal |
|---:|---|---:|---|
| 1 | A14 | 15 | DQ4 |
| 2 | A12 | 16 | DQ5 |
| 3 | A7 | 17 | DQ6 |
| 4 | A6 | 18 | DQ7 |
| 5 | A5 | 19 | DQ8 |
| 6 | A4 | 20 | /CS |
| 7 | A3 | 21 | A10 |
| 8 | A2 | 22 | /OE |
| 9 | A1 | 23 | A11 |
| 10 | A0 | 24 | A9 |
| 11 | DQ1 | 25 | A8 |
| 12 | DQ2 | 26 | A13 |
| 13 | DQ3 | 27 | /WE |
| 14 | GND | 28 | VCC |

The device function table confirms active-low chip select, output enable and write enable. A read uses /CS low, /WE high and /OE low. A write occurs when /CS and /WE are both low; /OE controls the output stage.

This is device-level confirmation of the endpoints that should be checked on the CS1x board:
- IC16 pin 20 and IC17 pin 20: /CS.
- IC16 pin 22 and IC17 pin 22: /OE.
- IC16 pin 27 and IC17 pin 27: /WE.

Source: Mitsubishi Memories SRAM Data Book, M5M5256CP/FP/KP/VP/RV-55LL/-55XL/-70LL/-70XL, pp. 2-27 to 2-28: https://www.bitsavers.org/components/mitsubishi/_dataBooks/1996_Mitsubishi_Memories_SRAM.pdf

## 4. Why Area 1 is now a strong CS1x candidate

The Renesas H8/3002 Hardware Manual includes a worked 16-MiB-mode interconnection example:
- a 16-bit EPROM in Area 0;
- two 32K x 8 SRAMs in Area 1, one servicing even byte addresses and one servicing odd byte addresses;
- the two SRAM devices use the 16-bit CPU data bus as two byte lanes;
- the example memory map places the pair at 0x200000-0x20FFFF;
- Area 1 begins at 0x200000 and its remaining address space is unused.

The CS1x has the same key device topology: two 32K x 8 SRAMs, separate low/high byte write strobes, common CPU read control and the H8/3002. In Modes 3/4, Area 1 is 2 MiB and starts at 0x200000. A 64-KiB pair therefore fits at the same candidate byte window:

| Candidate item | Address / signal |
|---|---|
| Area 1 start | 0x200000 |
| SRAM pair capacity | 0x10000 bytes |
| Candidate used window | 0x200000-0x20FFFF |
| Remaining Area 1 region | 0x210000-0x3FFFFF |
| Candidate chip select | /CS1 (IC11 pin 92) |
| Candidate shared read enable | /RD to both /OE pins |
| IC16 write control in CS1x schematic | /LWR |
| IC17 write control in CS1x schematic | /HWR |

The H8 reference schematic's even/odd labeling is a topology reference, not direct evidence of which CS1x chip is physically wired to the even or odd lane. Because the CS1x schematic associates IC16 with /LWR and IC17 with /HWR, the expected byte-lane interpretation is lower-byte / odd-address traffic for IC16 and upper-byte / even-address traffic for IC17, subject to direct DQ-to-D-bus continuity verification.

Sources:
- Renesas HD6413002 Hardware Manual, §6.3.6, Figures 6-17 and 6-18: https://www.renesas.com/en/document/mah/microcomputer-h83002-hd6413002-hardware-manual
- Yamaha CS1x Service Manual, DM sheet and IC11 pin table: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf

## 5. Candidate CS1x CPU map for Modes 3/4

| Device | H8 area | Candidate base | Candidate extent | Evidence state |
|---|---:|---:|---:|---|
| IC15 Main ROM | Area 0 / /CS0 | 0x000000 | Physical 1 MiB inside 2-MiB area | CS0 connection and capacity confirmed; ROM organization and exact address offset unresolved |
| IC16/IC17 SRAM | Area 1 / /CS1 | 0x200000 | 0x200000-0x20FFFF | Strong topology match; /CS1-to-chip pin-20 continuity not yet confirmed |
| IC18 SWP00 | Area 2 / /CS2 | 0x400000 | 0x400000-0x4007FF first window | CS2 and 11 host address inputs shown; mirror behavior unresolved |
| IC9 decode network | Area 3 / /CS3 | 0x600000 | Entire 2-MiB Area 3 before downstream decode | CS3/RD/A19 inputs recorded; decoder output destinations unresolved |

This is deliberately a candidate map. It may guide instrumented bring-up, but it must not be registered as a verified MAME address map until the /CS1-to-CE wires, SRAM lane data nets, MD2-MD0 straps and IC15 organization are checked.

Modes 1/2 have only 128-KiB CS areas. They do not naturally accommodate the CS1x 1-MiB IC15 and the paired SRAM layout under direct CS0/CS1 area selection. Modes 3/4 remain substantially better aligned with the board topology, but the physical straps are still unmeasured.

## 6. Exact next pin-to-net checks

1. Confirm IC11 orientation and check IC11 pin 92 (/CS1) to IC16 pin 20 and IC17 pin 20.
2. Check IC11 /RD to IC16 pin 22 and IC17 pin 22.
3. Check IC11 pin 74 (/LWR) to IC16 pin 27 (/WE), and IC11 pin 73 (/HWR) to IC17 pin 27 (/WE).
4. Check each memory DQ1-DQ8 bank to the CPU D0-D7 or D8-D15 group. This will resolve the lane identity without inferring it from component numbers.
5. Check CPU A1-A15 to each SRAM A0-A14; confirm there is no address-bit swap or extra gate.
6. Measure IC11 pins 75/76/77 (MD0/MD1/MD2) during reset release to distinguish Mode 3 from Mode 4.

Do not power-probe an unknown pin by trial and error. Use the package orientation and manufacturer pinout, and use a high-impedance logic probe or oscilloscope.

## 7. Repository tooling

The IC15 audit script now reports:
- physical IC11 package pin numbers for /CS0-/CS3 (pins 93/92/91/90);
- P8DDR masks and reset output/input states;
- the exact 28-pin M5M5256CFP device organization and control pinout;
- a Mode 3/4 candidate CPU map including the 0x200000-0x20FFFF SRAM window;
- explicit cs1_ce_continuity_verified = false and other unresolved trace fields.

The report never promotes this candidate to a production address map. Tests cover the SRAM capacity/pinout, candidate boundaries, lane write strobes, exact CS1x package pin numbers and the fact that Modes 1/2 do not use this candidate topology.


## 8. ABWCR access-width requirements and firmware search signatures

The H8/3002 ABWCR register is at low address 0xFFEC. ABW7..ABW0 correspond to Areas 7..0. A bit value of 0 selects 16-bit access; a bit value of 1 selects 8-bit access. Reset initializes ABWCR to 0xFF in Modes 1/3 and 0x00 in Modes 2/4.

For the candidate hardware:
- Area 1 (IC16/IC17) is expected to be 16-bit so the two 32Kx8 SRAMs can form a 32K-word x 16-bit even/odd byte pair. This requires ABW1 = 0.
- Area 2 (IC18 SWP00) is an 8-bit host device connected to H8 D8-D15. An 8-bit Area 2 is a strong bus-width hypothesis, requiring ABW2 = 1. Confirm this by examining firmware or capturing actual bus cycles.

If the firmware changes only ABW1 and ABW2 and leaves all other bits at their reset values, the expected ABWCR candidates are:

| Mode | Reset ABWCR | Changes needed | Candidate value |
|---:|---:|---|---:|
| 3 | 0xFF | Clear ABW1; Area 2 already 8-bit | 0xFD |
| 4 | 0x00 | Area 1 already 16-bit; set ABW2 | 0x04 |

These are **search signatures, not asserted CS1x firmware constants**. In the 1-MiB IC15 dump, look for a write to low address 0xFFEC, track the value and timing, and check for later modifications. ABWCR writes take effect from the next bus cycle, so code can program a new area width and then access that area.

The updated audit tool includes these values under its ABWCR interpretation block, and the tests assert the Area 1 and Area 2 bit requirements.



## 9. P8DDR is the gate that enables CS1/CS2/CS3

The H8/3002 Port 8 register block is a key part of this CPU map:

| Register | Low 16-bit address | Reset value | Access |
|---|---:|---:|---|
| P8DDR | 0xFFCD | 0xF0 | Write-only |
| P8DR | 0xFFCF | 0xE0 | Read/write |

P8DDR bits 4..0 correspond to P8_4..P8_0. Setting bit 4 selects /CS0 output; bit 3 selects /CS1; bit 2 selects /CS2; bit 1 selects /CS3. The reset value 0xF0 means:
- /CS0 (IC11 pin 93) is already enabled as an output, allowing reset-vector fetches from IC15.
- /CS1 (IC11 pin 92) is still an input.
- /CS2 (IC11 pin 91) is still an input.
- /CS3 (IC11 pin 90) is still an input.

The candidate memory topology therefore predicts explicit startup configuration:
- Before IC16/IC17 accesses, set P8DDR bit 3 (mask 0x08).
- Before SWP00 register accesses, set P8DDR bit 2 (mask 0x04).
- If the IC9/Area 3 decode is used as a select, set P8DDR bit 1 (mask 0x02).

If all three chip-selects are enabled and /CS0 remains enabled, the expected P8DDR value is 0xFE. Treat 0xFE as an optional firmware search signature only, not a recovered constant. P8DDR is write-only and reads as all ones, so a real program should use a direct write or a maintained software shadow rather than rely on reading the register back.

This startup detail changes the future machine-driver requirements: /CS1, /CS2 and /CS3 must not be driven as area strobes until their P8DDR direction bits are programmed. /CS0 is enabled from reset.

Source: Renesas HD6413002 Hardware Manual, §9.5 Port 8, Tables 9-7 and 9-8: https://manuals.plus/m/f8c019dc08cc886f8870980ada947827a74c095cef554faf8bcdfc85c7695600



## 10. SWP00 host-window byte-lane stride — revised diagnostic model (2026-12-17)

The H8/3002 Hardware Manual §6.3.3 and Table 6-4 make the Area-2 access-width distinction explicit:

- An **8-bit-access area** uses the upper data bus D15–D8 for every byte address. Consecutive SWP00 registers therefore use consecutive H8 byte addresses (register stride 1).
- A **16-bit-access area** uses both data lanes. On a byte read, an even address makes D15–D8 valid and an odd address makes D7–D0 valid. Because the CS1x DM trace places the SWP00 8-bit host interface on the upper data lane and uses HWR/RD, the SWP00 registers would be at even H8 byte addresses (register stride 2) if Area 2 were left 16-bit.

This resolves an implementation ambiguity, but not the physical setting. The service-manual topology and H8 manual make **ABW2=1 / 8-bit Area 2** the strong hypothesis for SWP00. In Mode 3 it is the reset setting (ABWCR starts at 0xFF); in Mode 4 it would need to be configured by firmware (candidate ABWCR 0x04 if only ABW2 is set and ABW1 remains clear for the SRAM pair). Neither actual mode straps nor the running ABWCR value have been read from a physical CS1x.

| CS1x Area-2 candidate | ABW2 | Data lane | Consecutive SWP00 register CPU addresses |
|---|---:|---|---|
| 8-bit area (strong hypothesis) | 1 | D15–D8 | `0x400000 + register_offset` |
| 16-bit area, upper lane | 0 | D15–D8 on even byte addresses | `0x400000 + 2 * register_offset` |

The host bus model now exposes both as separate, hypothesis-gated profiles:
- `Cs1xMainCpu8BitAreaHypothesis` — stride 1.
- `Cs1xMainCpu16BitUpperLaneHypothesis` — stride 2.

The old `Cs1xMainCpuHypothesis` spelling remains a compatibility alias for the stride-1 candidate; it is not promoted to verified status. The MAME QS300 profile remains its own source-verified 0x200000/stride-1 map.

Source: Renesas/Hitachi HD6413002 Hardware Manual §6.3.3, Table 6-4 and Figures 6-4/6-5:
https://www.renesas.com/en/document/mah/microcomputer-h83002-hd6413002-hardware-manual#page=132

The expanded `cs1x_swp00_host_bus_test` now exercises the full read-port sequence through both stride profiles: address-register write/readback, status read without writing the undocumented access latch, Wave1 byte reads at 0x000000 and 0x3FFFFF, and the transition to an unmapped 0x400000 address. This is emulator/core regression coverage only; it does not measure the fitted board.

### Full effective I/O-register addresses

The P8DDR and P8DR register table values are low-16-bit offsets. In Modes 1/2 the effective register addresses are 0x0FFFCD and 0x0FFFCF. In Modes 3/4 they are 0xFFFFCD and 0xFFFFCF. ABWCR is 0x0FFFEC in Modes 1/2 and 0xFFFFEC in Modes 3/4. The instruction stream may carry the low-16 values FFCD/FFCF/FFEC as signed short-absolute operands; the CPU mode determines the full effective address.

