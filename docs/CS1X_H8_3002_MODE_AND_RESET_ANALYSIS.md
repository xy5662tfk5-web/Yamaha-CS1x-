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

The service manual identifies IC15 as an 8-Mbit / 1-MiB MAIN ROM. The CS1x DM drawing directly shows IC15 selected by CS0 and IC18 SWP00 selected by CS2. The H8/3002 hardware manual defines eight external address areas; CS0–CS3 select Areas 0–3.

| Mode | Area size | CS0 / Area 0 | CS1 / Area 1 | CS2 / Area 2 | CS3 / Area 3 |
|---|---:|---|---|---|---|
| 1 or 2 | 128 KiB | 0x00000–0x1FFFF | 0x20000–0x3FFFF | 0x40000–0x5FFFF | 0x60000–0x7FFFF |
| 3 or 4 | 2 MiB | 0x000000–0x1FFFFF | 0x200000–0x3FFFFF | 0x400000–0x5FFFFF | 0x600000–0x7FFFFF |

### Candidate CS1x map in Modes 3/4

- **IC15 Main ROM / CS0:** a 1-MiB ROM fits inside the 2-MiB CS0 Area 0. The reset-vector region begins at address zero. The exact ROM organization, upper half of the area and any alias remain untraced.
- **IC16/IC17 SRAM / possible CS1:** the pair of 256-Kbit devices provides 64 KiB across two byte lanes. If their CE path is CS1, the likely byte-addressed window is 0x200000–0x20FFFF. The actual CS1-to-CE connection still needs pin-to-net confirmation.
- **IC18 SWP00 / CS2:** CS2 selects Area 2, based at 0x400000 in Modes 3/4. SWP00 receives local A0–A10, making 0x400000–0x4007FF the first register-window candidate. Because only 11 local address bits are shown, the register window may mirror inside the larger 2-MiB area unless additional gating is present; mirror behavior remains unverified.
- **IC9 / CS3:** IC9 receives CS3, RD and A19. In Modes 3/4 CS3 selects Area 3 beginning at 0x600000; the downstream output-to-device nets are not fully traced.

### Why Modes 3/4 are strongly favoured

A single CS0 area is only 128 KiB in Modes 1/2. The 1-MiB IC15 Main ROM cannot fit in that area if it is selected directly by CS0, as the DM drawing indicates, unless external logic combines multiple areas. No such multi-area combine has been identified in the current schematic trace.

In Modes 3/4 the CS0 area is 2 MiB and can contain the 1-MiB IC15. The direct CS2-to-SWP00 path also naturally places SWP00 in Area 2 at 0x400000. This is a CS1x-specific deduction from the service-manual wiring and H8 area decoder, not a copied MU10 memory map.

Therefore **Modes 3/4 are strongly favoured but not confirmed**. The actual MD2–MD0 logic levels on IC11 must still be traced before selecting the mode. Mode 3 starts with an 8-bit bus (ABWCR FFh); Mode 4 starts with a 16-bit bus (ABWCR 00h). The LWR/HWR byte lanes and D0–D15 wiring show a 16-bit-capable memory interface but do not, on their own, prove the reset strap: firmware may change ABWCR after reset.

In Modes 3/4, A20 is an address output. A21–A23 become valid when BRCR bits 7–5 are cleared. Capture the firmware's BRCR setup when an IC15 dump becomes available. The H8 internal area decoder generates CSn strobes; upper address-pin functions and CS-area decoding must not be conflated.

The earlier statement that the visible A0–A19 labels favoured Modes 1/2 was an over-interpretation. Those labels describe the local memory address wiring in the schematic transcription; the H8's internal area decoder supplies the higher-level CS area selection.

## Repository tool changes

`tools/audit_cs1x_main_rom.py` now:
- reports all four mode strap possibilities by default;
- reports the mode pin code, address-space size, initial bus width and reset-vector fetch pattern;
- accepts optional `--h8-mode 1|2|3|4` to check a mode only after the actual board's MD2-MD0 straps have been measured;
- distinguishes 1-MiB and 16-MiB reset-PC fit without silently truncating the candidate vector;
- keeps raw ROM bytes unchanged and hashes the original image.

Nine regression tests pass in GitHub Actions, including tests that a 0x123456 reset vector does not fit Modes 1/2 but does fit Modes 3/4.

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

1. Trace MD2, MD1 and MD0 logic levels at reset on the actual DM board to distinguish Mode 3 from Mode 4.
2. Trace CS0 from IC11 to IC15 CE; determine how the 1-MiB Main ROM is connected inside the 2-MiB Area 0 and whether any aliasing exists.
3. Trace CS1 to the CE pins of IC16/IC17 to confirm or reject the candidate SRAM window 0x200000–0x20FFFF.
4. Trace CS2 and A0–A10 at IC18 to confirm the first SWP00 window 0x400000–0x4007FF and any mirrors/gating.
5. Trace CS3/RD/A19 through IC9 and identify every downstream select.
6. Trace IC15 data lanes and its BYTE/word organization to establish Mode 3 versus Mode 4 and raw dump ordering.
7. Record BRCR configuration for A21–A23 when a real IC15 dump becomes available, then freeze the verified map for MAME `ymcs1x.cpp`.

Do not select Mode 3 or 4 solely from the candidate area map. The strap must be measured on the CS1x board.


## CS1x-specific schematic cross-check (2026-12-15)

The CS1x Service Manual DM sheet (printed p.62, drawing 8811294) explicitly connects IC15 Main ROM to CS0 and IC18 SWP00 to CS2; IC9 receives CS3/RD/A19. H8/3002 CS-area decode gives Areas 0–3 base addresses 0x000000, 0x200000, 0x400000 and 0x600000 in Modes 3/4, with each area 2 MiB. The 1-MiB IC15 therefore fits in CS0 Area 0, while SWP00 occupies CS2 Area 2. These connections strongly favour Modes 3/4 over Modes 1/2, where each CS area is only 128 KiB.

The actual MD2/MD1/MD0 levels at IC11 (CPU pins 75/76/77 in the CS1x pin table) have not yet been established. The remaining choice between Mode 3 (8-bit reset bus) and Mode 4 (16-bit reset bus) must be resolved by tracing the strap and data-lane wiring on the real board. The A0–A19 names in the memory block are local address nets and do not, by themselves, rule out the H8 internal CS area decoding.