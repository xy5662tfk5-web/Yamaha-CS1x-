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

The service manual identifies IC15 as an 8-Mbit / 1-MiB MAIN ROM. Earlier Google-derived candidate windows included:
- IC15: 0x000000-0x0FFFFF (candidate, capacity-aligned; exact decode still needs CS0 trace).
- IC16/IC17 SRAM: 0x200000-0x20FFFF (unconfirmed candidate).
- SWP00: 0x400000-0x4007FF is the MU10 MAME window, **not** a confirmed CS1x address.

A conditional deduction follows: if a CS1x schematic trace proves that SRAM really occupies CPU addresses beginning at 0x200000, or SWP00 really occupies 0x400000, H8/3002 modes 1 and 2 are impossible because they expose only a 1-MiB external address space. The CPU would have to be in mode 3 or 4. This is not yet proof that CS1x uses either candidate address window; address overlays, decoder aliases or a different mapping must be excluded first.

The fact that CS1x has two 256-Kbit SRAM devices does not alone determine Mode 2 or 4. Those devices may form 8-bit byte lanes or an area whose width is configured by ABWCR after reset.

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
