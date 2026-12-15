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
- accepts optional `--h8-mode 1|2|3|4` or all three measured inputs `--md0`, `--md1`, `--md2` to check/derive the mode after the actual board's strap levels are known;
- distinguishes 1-MiB and 16-MiB reset-PC fit without silently truncating the candidate vector;
- keeps raw ROM bytes unchanged and hashes the original image.

The expanded 13-test suite passed in GitHub Actions run [49588917659](https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/49588917659), including physical MD0/MD1/MD2 pin mapping and Mode 3/4 inference tests.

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

## CS1x package-pin-level strap mapping (2026-12-15)

The Yamaha CS1x Service Manual LSI pin table identifies the exact HD6413002FP16 package pins used for the mode inputs:

| Signal | IC11 package pin | Role |
|---|---:|---|
| MD0 | 75 | Mode-select bit 0 |
| MD1 | 76 | Mode-select bit 1 |
| MD2 | 77 | Mode-select bit 2 |
| A20 | 2 | Address output |
| A21 | 1 | Address output |
| A22 | 100 | Address output |
| A23 | 99 | Address output |

The mode table is conventionally written MD2:MD1:MD0. For direct measurements on the CS1x package, the same values are:

| Mode | MD2, pin 77 | MD1, pin 76 | MD0, pin 75 | Initial address space | Initial bus |
|---:|---:|---:|---:|---:|---:|
| 1 | 0 | 0 | 1 | 1 MiB | 8 bit |
| 2 | 0 | 1 | 0 | 1 MiB | 16 bit |
| 3 | 0 | 1 | 1 | 16 MiB | 8 bit |
| 4 | 1 | 0 | 0 | 16 MiB | 16 bit |

The manual's pin table establishes the pin numbers, but does not state the actual voltage strapped to each pin on the DM board. The physical mode remains unmeasured. The presence of A20–A23 on the processor package is now explicit; seeing only A0–A19 labels in the simplified memory-block transcription must not be treated as evidence that the CPU is operating in a 1-MiB mode.

### IC15 organization is a separate unresolved discriminator

The CS1x service manual lists IC15 as XR725C00 / 272AV***, 8-Mbit MAIN ROM. Its electrical parts list also includes DICF-42CS-E 42-pin IC sockets (quantity 3), but it does not explicitly associate each socket with an IC reference designator or publish the IC15 manufacturer's full ROM pinout.

A representative 8-Mbit, 42-pin EPROM family, ST M27C800, supports either 1M × 8 byte-wide operation or 512K × 16 word-wide operation, selected by BYTEVPP. Its datasheet is useful as a *package-class comparison only*. It does **not** prove that the CS1x's custom 272AV*** mask ROM is an M27C800-compatible die, has the same BYTE pin, or is strapped in either organization.

Consequently:
- A confirmed 8-bit IC15 connection to the H8 upper byte lane and matching reset-vector bus cycles would support Mode 3.
- A confirmed 16-bit IC15 connection to D0–D15 and matching word-wide reset-vector cycles would support Mode 4.
- The 42-pin socket and 8-Mbit capacity alone do not distinguish these cases.
- Do not choose Mode 3 or Mode 4 from a guessed EPROM equivalent.

References:
- Yamaha CS1x Service Manual, LSI pin table, DM circuit diagram (drawing 8811294, printed p.62), and electrical parts list: https://medias.audiofanzine.com/files/yamaha-cs1x-service-manual-477994.pdf
- ST M27C800 datasheet, 8-Mbit byte-wide / word-wide reference family: https://arcarc.xmission.net/Tech/Datasheets/27C800.pdf

### Bench verification procedure

1. With the unit unpowered, identify IC11 orientation and confirm the pin-1 corner against the package marking. Do not infer pin numbers from a mirrored PCB view.
2. On a powered, stable board, use a high-impedance probe to observe IC11 pins 75, 76 and 77 through reset release. Record each logic level as MD0, MD1 and MD2, not in reversed bit order.
3. Interpret the measured values using the table above. The expected Mode 3 measurement is MD0=1, MD1=1, MD2=0; Mode 4 is MD0=0, MD1=0, MD2=1.
4. Separately trace the IC15 socket's data connections and any byte/word organization strap. Do not assume the EPROM replacement pinout is identical to the mask ROM.
5. If available, capture the first reset-vector cycles on AS/RD, address and both data lanes. Mode 3 performs four byte-wide fetches from the upper lane; Mode 4 performs two 16-bit word fetches.

The board has not yet been measured, so all four straps remain diagnostically available and Modes 3/4 remain the leading address-map candidates, not a confirmed hardware setting.

### Audit-tool change

\`tools/audit_cs1x_main_rom.py\` now reports the CS1x H8 package pin numbers and the mode-specific MD pin levels. After measuring the actual board, the three physical pin levels can be passed directly:

\`\`\`sh
# Example only: use these values only if measured on IC11.
python3 tools/audit_cs1x_main_rom.py --rom CS1x_IC15.bin \\
  --md0 1 --md1 1 --md2 0 --json ic15-audit.json
\`\`\`

That example derives Mode 3 from MD0 pin 75 = 1, MD1 pin 76 = 1, MD2 pin 77 = 0. Mode 4 is entered as \`--md0 0 --md1 0 --md2 1\`. Partial measurements, unsupported codes and disagreement with an explicitly supplied \`--h8-mode\` are rejected rather than silently accepted.



## H8 chip-select package pins and CS1x SRAM-pair cross-reference (2026-12-15)

The CS1x-specific IC11 pin table gives the physical package pins for the four active-low area-select outputs:

| Signal | IC11 package pin | Port 8 function | P8DDR bit |
|---|---:|---|---:|
| /CS0 | 93 | P8_4 | 4 |
| /CS1 | 92 | P8_3 | 3 |
| /CS2 | 91 | P8_2 | 2 |
| /CS3 | 90 | P8_1 | 1 |

The H8/3002 hardware manual states that /CS0 is already configured as an output after reset; /CS1-/CS3 start as inputs and become chip-select outputs only after the corresponding Port 8 DDR bit is set. For the CS1x SRAM hypothesis this matters: software must enable P8DDR bit 3 before reading or writing SRAM through /CS1.

### New Area 1 cross-reference

The H8/3002 manual's own 16-MiB-mode external-memory example connects two 32K x 8 SRAM chips as even- and odd-byte banks on Area 1. Its example memory map places their combined 64-KiB window at 0x200000-0x20FFFF. This is now a strong topology reference for CS1x because the Yamaha parts list identifies IC16 and IC17 as exactly two M5M5256CFP-70LL 32K x 8 devices and the CS1x DM sheet associates their writes with separate /LWR and /HWR strobes.

The CS1x-specific service-manual transcription additionally gives:
- IC16 /WE path: /LWR.
- IC17 /WE path: /HWR.
- Both SRAMs have a read-enable path associated with /RD.
- The physical M5M5256CFP package has /CS at pin 20, /OE at pin 22, /WE at pin 27, A0-A14, and DQ1-DQ8.

This produces the following candidate mapping for Modes 3/4:

| Device | Candidate H8 area | Candidate byte-address window | Confidence |
|---|---:|---|---|
| IC15 Main ROM | Area 0 / /CS0 | Within 0x000000-0x1FFFFF | CS0 and 1-MiB capacity confirmed; exact ROM organization/offset unresolved |
| IC16 + IC17 SRAM | Area 1 / /CS1 | 0x200000-0x20FFFF | Very strong topology match; /CS1-to-CE continuity still unverified |
| IC18 SWP00 | Area 2 / /CS2 | First register candidate 0x400000-0x4007FF | CS2 and A0-A10 host interface confirmed; aliasing unresolved |
| IC9 downstream decode | Area 3 / /CS3 | 0x600000 area base | Inputs CS3/RD/A19 recorded; output destinations unresolved |

Do not assign IC16 to odd or even byte addresses based on its reference number. The schematic's /LWR versus /HWR association predicts lower-byte versus upper-byte operation; direct DQ-to-D0-D15 continuity is still needed to confirm physical lane identity.

Sources:
- Yamaha CS1x Service Manual, IC11 LSI pin table and DM drawing 8811294: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf
- Renesas HD6413002 Hardware Manual, §6.3.2, §6.3.6, Figures 6-17 and 6-18: https://www.renesas.com/en/document/mah/microcomputer-h83002-hd6413002-hardware-manual
- Mitsubishi Memories SRAM Data Book, M5M5256CP/FP family, pp. 2-27/2-28: https://www.bitsavers.org/components/mitsubishi/_dataBooks/1996_Mitsubishi_Memories_SRAM.pdf

Detailed pin and map ledger: [CS1x CPU SRAM and H8 Area Map](CS1X_CPU_SRAM_AND_H8_AREA_MAP.md). The new tools/audit_cs1x_main_rom.py report includes this topology as candidate-only data and explicitly leaves cs1_ce_continuity_verified false.



### ABWCR signatures to look for in the future IC15 firmware dump

The H8/3002 hardware manual defines ABWCR at low address 0xFFEC. ABW7..ABW0 correspond to Areas 7..0; a bit value of 0 selects 16-bit access for that area and 1 selects 8-bit access. Reset values are FF in Modes 1/3 and 00 in Modes 2/4.

For the candidate CS1x topology:
- The IC16/IC17 pair is a two-byte-lane SRAM bank, so Area 1 is expected to need 16-bit access: ABW1 = 0.
- SWP00 exposes an 8-bit host interface connected to H8 D8-D15, so Area 2 is an 8-bit upper-lane candidate: ABW2 = 1. This needs confirmation from firmware or bus traces.

If firmware changes only these two bits and leaves all other ABWCR bits at their reset values, the resulting byte signatures are:

| Mode | ABWCR after reset | Area 1 SRAM setting | Area 2 SWP00 candidate | Candidate ABWCR |
|---:|---:|---|---|---:|
| 3 | 0xFF | Clear ABW1 | ABW2 remains 1 | 0xFD |
| 4 | 0x00 | ABW1 already 0 | Set ABW2 | 0x04 |

These values are **search signatures only**, not recovered CS1x firmware settings. A firmware write of 0xFD or 0x04 near the beginning of the IC15 program would support the two-area width hypothesis, but must be interpreted in execution order and checked against any later ABWCR writes.

The H8 manual also says the ABWCR change takes effect from the next bus cycle. The CPU can therefore execute the instruction that programs ABWCR from the currently configured Area 0 and then access the newly configured Area 1/2 on subsequent cycles.

Source: Renesas HD6413002 Hardware Manual, §6.2.1, ABWCR register table and bit definitions: https://www.renesas.com/en/document/mah/microcomputer-h83002-hd6413002-hardware-manual



### Port 8 reset and chip-select enable sequence

The full HD6413002 hardware manual gives:
- P8DDR at low address 0xFFCD, write-only.
- P8DR at low address 0xFFCF.
- P8DDR reset value 0xF0; P8DR reset value 0xE0.
- P8DDR bits 4..0 control P8_4..P8_0; a set bit selects output function.

Because P8_4 is /CS0, bit 4 = 1 at reset means /CS0 is already an active-low chip-select output. P8_3, P8_2 and P8_1 are /CS1, /CS2 and /CS3, with bits 3, 2 and 1 reset to zero. Those pins are generic inputs until firmware enables the corresponding chip-select function.

For the CS1x candidate hardware:
- IC16/IC17 /CS1 candidate: firmware must set P8DDR bit 3 (mask 0x08) before the SRAM pair can be selected.
- SWP00 /CS2: firmware must set P8DDR bit 2 (mask 0x04) before SWP00 host-register accesses.
- IC9's /CS3 decode path: if used as a chip-select output, firmware must set P8DDR bit 1 (mask 0x02).

If firmware enables all three /CS1-/CS3 outputs and leaves /CS0 enabled, the resulting P8DDR write would be 0xFE. This is a search signature, not a known CS1x firmware value. Since P8DDR is write-only and reads as all ones, search for direct writes to low address 0xFFCD rather than read-modify-write code.

This corrects an easy emulator mistake: do not hard-wire /CS1, /CS2 and /CS3 as outputs from reset. /CS0 alone is enabled on reset; the other area-select lines become outputs only after P8DDR is programmed.

Source: Renesas / Hitachi, HD6413002 Hardware Manual, §9.5 Port 8, Table 9-7, P8DDR bit description and Table 9-8 pin function selection: https://manuals.plus/m/f8c019dc08cc886f8870980ada947827a74c095cef554faf8bcdfc85c7695600



## Full H8 internal-register addresses by operating mode (2026-12-15 correction)

The register tables quote the low 16 address bits, but Figure 3-1 places the on-chip register block at the top of each H8/3002 address space. Therefore the full effective addresses differ by mode:

| Register | Register-table low 16 bits | Modes 1/2 effective address | Modes 3/4 effective address |
|---|---:|---:|---:|
| P8DDR | 0xFFCD | 0x0FFFCD | 0xFFFFCD |
| P8DR | 0xFFCF | 0x0FFFCF | 0xFFFFCF |
| ABWCR | 0xFFEC | 0x0FFFEC | 0xFFFFEC |

In Modes 3/4, H8 short absolute operands can reach these same registers:
- P8DDR: an absolute-16 operand of 0xFFCD or absolute-8 operand 0xCD resolves to 0xFFFFCD.
- ABWCR: an absolute-16 operand of 0xFFEC or absolute-8 operand 0xEC resolves to 0xFFFFEC.

Thus the bytes embedded in an instruction may contain FFCD/FFEC even though the full 24-bit effective address is FFFFCD/FFFFEC. Do not confuse the encoded address field with the full external address. This distinction is important when searching IC15 machine code and when implementing H8 memory/register regions.

The IC15 audit utility now emits both the low-16 value and the effective address for Modes 1/2 and Modes 3/4. The H8 firmware disassembler's new CS1x init report resolves absolute-8, absolute-16 and absolute-24 operand forms according to the selected H8 mode.

Source: Renesas/Hitachi HD6413002 Hardware Manual, Figure 3-1 (address space and internal register placement), §9.5 (P8 registers), and §6.2.1 (ABWCR): https://manuals.plus/m/f8c019dc08cc886f8870980ada947827a74c095cef554faf8bcdfc85c7695600

