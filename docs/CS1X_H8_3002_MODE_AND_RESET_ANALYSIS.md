# CS1x H8/3002 operating mode and reset-vector analysis

## Confirmed by the HD6413002 hardware manual

The CS1x uses HD6413002FP16 (H8/3002). The Renesas HD6413002 hardware manual defines four externally expanded operating modes, selected by MD2-MD0:

| Mode | MD2:MD1:MD0 | Address space | Initial bus width | Initial ABWCR |
|---:|---|---:|---:|---:|
| 1 | 001 | 1 MiB (A0-A19) | 8 bit | FFh |
| 2 | 010 | 1 MiB (A0-A19) | 16 bit | 00h |
| 3 | 011 | 16 MiB (A0-A23) | 8 bit | FFh |
| 4 | 100 | 16 MiB (A0-A23) | 16 bit | 00h |

The manual states that ABWCR can subsequently choose 8-bit or 16-bit access independently for each external area. The reset-time bus width is therefore not a permanent restriction on every memory/device area.

During reset vector fetch:
- Modes 1 and 3 initially use the upper data lane D15-D8 and perform byte-wide fetches at 0x00000, 0x00001, 0x00002 and 0x00003.
- Modes 2 and 4 initially use D15-D0 and fetch two 16-bit words at 0x00000 and 0x00002.
- The logical reset vector is four bytes. The CS1x board's actual mode straps and IC15 data-lane wiring still need direct verification.

Primary reference: Renesas / Hitachi, *Microcomputer H8/3002 HD6413002 Hardware Manual*, §3.1.1 “Operating Mode Selection”, §6.2.1 “Bus Width Control Register (ABWCR)”, and Figure 4-2 “Reset Sequence (Modes 1 and 3)”. Public copies:
- https://www.renesas.com/en/document/mah/microcomputer-h83002-hd6413002-hardware-manual
- https://datasheet.octopart.com/HD6413002F16-Renesas-datasheet-11774324.pdf

## What this means for the CS1x address-map investigation

The service manual identifies IC15 as an 8-Mbit / 1-MiB MAIN ROM. The CS1x DM drawing and the service-manual CPU/memory description label the board's external memory buses as A0–A19; IC9 uses A19 in its decoder inputs. They do not establish numeric chip windows or mirrors.

Earlier Google-derived guesses included SRAM at 0x200000-0x20FFFF and SWP00 at 0x400000-0x4007FF. **Both are withdrawn as CS1x map candidates.** The 0x400000 value is taken from MAME MU10; the SRAM value has no verified CS1x net trace. Neither should appear in the CS1x MAME address map.

The H8/3002 hardware manual's Table 1-2 states that A20/A21/A22/A23 are multiplexed with PA7/PA6/PA5/PA4 and are address outputs only in Modes 3/4. In Modes 1/2 those pins are PA ports, and the external address space is 1 MiB. Since the CS1x schematic transcription names A0–A19 in the CPU memory block but has not shown A20–A23 leaving the CPU, **Modes 1/2 are now the first modes to investigate**. This is not yet a confirmed strap result; inspect the actual MD2/MD1/MD0 levels and the A20–A23/PA pin connections on the DM board.

IC15 is selected by CS0 and must be readable at the reset-vector address. Its exact range/area configuration and whether the full 1-MiB capacity is directly visible remain to be established from the H8 chip-select and ABWCR initialization. IC16/IC17 form separate LWR/HWR byte lanes with RD; their base and mirrors are still unknown. IC18 SWP00 is selected through CS2 with HWR/RD and A0–A10/D8–D15; its CPU host-register base is also unknown.

The fact that CS1x has two 256-Kbit SRAM devices does not determine Mode 1 vs Mode 2. Their lane wiring and later ABWCR configuration are separate from the reset strap.

## Repository tool changes

`tools/audit_cs1x_main_rom.py` now:
- reports all four mode strap possibilities by default;
- reports the mode pin code, address-space size, initial bus width and reset-vector fetch pattern;
- accepts optional `--h8-mode 1|2|3|4` to check a mode only after the actual board's MD2-MD0 straps have been measured;
- distinguishes 1-MiB and 16-MiB reset-PC fit without silently truncating the candidate vector;
- keeps raw ROM bytes unchanged and hashes the original image.

Eight regression tests pass in GitHub Actions, including tests that a 0x123456 reset vector does not fit Modes 1/2 but does fit Modes 3/4.

Example with unknown board straps (preferred until measured):

```sh
python3 tools/audit_cs1x_main_rom.py --rom CS1x_IC15.bin --json ic15-audit.json
```

Example only after independently measuring MD2-MD0 as Mode 3:

```sh
python3 tools/audit_cs1x_main_rom.py --rom CS1x_IC15.bin --h8-mode 3 --json ic15-audit.json
```

The Rust H8 firmware disassembler continues to use the H8/300H Advanced decoder, which covers the H8/3002 instruction profile being targeted here. Its strict MU50 profile remains H8/3003-specific. The explicit CLI alias `--generic-h8-3002` makes the CS1x generic profile clear; the old `--generic-h8-300h` flag remains supported for compatibility. Neither decoder option proves the CS1x reset bus mode.

## Board measurement still required

1. Establish MD2, MD1 and MD0 logic levels at reset on the actual DM board, or trace their pull-up/pull-down straps from the schematic.
2. Identify the selected 1-MiB vs 16-MiB address mode.
3. Trace IC15 data outputs to H8 D15-D8 or D15-D0 and determine whether the raw EPROM read is lane-ordered or needs diagnostic byte-pair swapping.
4. Trace CS0 and IC15 CE/OE, then IC16/IC17 SRAM selects and SWP00 CS2 through the actual decoder outputs.
5. Only after those checks, record the CS1x CPU address map and use it in MAME `ymcs1x.cpp`.

Do not set `--h8-mode 3` merely because a MU10 address or an unverified CS1x map uses a 0x2xxxxx/0x4xxxxx address. The strap must be a measured CS1x fact.


## CS1x-specific schematic cross-check (2026-12-15)

The CS1x Service Manual DM sheet (printed p.62, drawing 8811294) explicitly names the H8/3002 memory address bus A0–A19 in the CPU/ROM/SRAM block. The ROM/SRAM section identifies CS0, LWR, HWR and RD; the SWP00 host block identifies CS2, HWR, RD, A0–A10 and D8–D15; IC9 receives CS3/RD/A19. The manual's CPU pin table also shows MD0/MD1/MD2 as mode-select inputs (CPU pins 75/76/77 in its CS1x pin table). The actual levels at these strap pins have not been transcribed from the schematic.

H8/3002 Table 1-2 (Renesas hardware manual) shows:
- Mode 1/2: PA4–PA7 remain port/timer functions; the externally available address bus is A0–A19.
- Mode 3/4: PA4–PA7 become A23–A20.
- Modes 1/2 provide 1 MiB external address space; Modes 3/4 provide 16 MiB.

Thus the visible CS1x A0–A19 bus is consistent with Modes 1/2 and gives us no evidence to invent >1-MiB windows. The correct next measurement is to trace MD2, MD1 and MD0 to pull-ups/pull-downs and also inspect CPU pins carrying PA4–PA7/A20–A23. Do not select an H8 mode in audit output until this has been measured.

The earlier conditional statement about a proven 0x2xxxxx/0x4xxxxx address window remains mathematically true, but those windows are now explicitly rejected as CS1x hypotheses because they were not found in the CS1x schematic.