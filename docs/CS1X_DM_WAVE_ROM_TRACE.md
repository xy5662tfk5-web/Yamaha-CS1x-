# CS1x DM board: Wave ROM and Main ROM trace ledger

**Scope:** Yamaha CS1x, DM board, service-manual circuit diagram 1/2 (DM), drawing 8811294, printed page 62.  
**Board identification in the service manual:** DM, VU395100, board artwork/revision XR669B0.  
**Status:** evidence ledger only. This document deliberately does not invent SWP00 chip-select windows or ROM offsets.

## 1. Confirmed devices

| RefDes | Service-manual identity | Function | Capacity / interface | Evidence |
|---|---|---|---|---|
| IC11 | HD6413002FP16, Yamaha XQ375A00 | Main H8/3002 host CPU | 16-bit CPU data bus, 20-bit external address bus as used by the board | Service-manual parts list, LSI pin table and DM schematic |
| IC15 | 272AV***, Yamaha XR725C00 | Main program ROM for IC11 | 8 Mbit = 1 MiB | Parts list and DM schematic |
| IC18 | TC170C120SF-003, Yamaha XQ036A00 | SWP00 tone generator | Separate CPU-control interface and waveform-memory interface | SWP00 LSI pin table and DM schematic |
| IC20 | MX23C3210MC-12, Yamaha XR709A00 | Wave ROM 1 | 32 Mbit; Macronix part supports 4M x 8 byte mode or 2M x 16 word mode | Parts list and Macronix MX23C3210 datasheet |
| IC21 | MSM534021B, Yamaha XS291A00 | Wave ROM 2 | 4 Mbit (512 KiB) | Parts list |
| IC22 | SC7SU04FEL, Yamaha X1348A00 | Single inverter gate | One logic input and one inverted output | Parts list and IC block diagram |
| IC9 | TC74HC139AF-TP1, Yamaha XE462A00 | Dual 2-to-4 decoder | Two independent decoder sections | Parts list and IC block diagram |
| IC12 | SN74HC138NSR, Yamaha XD835A00 | 3-to-8 decoder | Three select inputs, three enables, eight active-low outputs | Parts list and IC block diagram |

**Important distinction:** IC15 is the H8 main-program ROM. It is not the AWM2 waveform store. Audio sample bytes are held in IC20 and IC21 and are read by IC18.

## 2. Two different buses at IC18

The CS1x SWP00 pin table defines two electrically distinct interfaces:

### Host/CPU control interface
- CA0–CA10: CPU address inputs.
- CD0–CD7: CPU data interface.
- CSN: chip-select input.
- WRN and RDN: host write/read strobes.

### Waveform-memory interface
- MA0–MA23: 24-bit waveform address bus, outputs from SWP00.
- MD0–MD7: 8-bit waveform data bus, inputs to SWP00.

Do not connect the H8 A0–A19/D0–D15 memory bus directly to the SWP00 MA/MD bus in the software model. The SWP00 MA/MD interface is the bus used to read IC20/IC21 sample data.

## 2.0.1 Do not transfer IC20 pin numbering to the IC15 EPROM candidate

The next subsection's pin 33 BYTE / pin 31 D15/A−1 values refer only to the fitted Macronix MX23C3210MC-12 **SOP-44 Wave ROM IC20**. They are not M27C800 pin numbers. The ST M27C800 **PDIP-42 IC15 candidate** uses pin 32 BYTE/VPP, pin 30 Q15/A−1 and pin 31 VSS. Keep the IC15 CPU Main ROM and IC20 SWP00 Wave ROM pin maps separate.

## 2.1 ROM-side IC20 mode pins now identified

The exact fitted IC20 part in the CS1x parts list is `MX23C3210MC-12`; the Macronix datasheet identifies the `MC` variant as a 44-pin SOP. Its mode pins are now identified at package level:

| IC20 pin | Signal | Meaning |
|---:|---|---|
| 33 | BYTE | Selects 8-bit byte mode or 16-bit word mode |
| 31 | D15/A-1 | D15 data output in word mode; least-significant address input in byte mode |

Macronix mode table:
- `BYTE = H`: 2M × 16 word mode; `D0–D15` are active data outputs.
- `BYTE = L`: 4M × 8 byte mode; `D0–D7` are active data outputs, `D8–D14` are high impedance, and pin 31 becomes address input A-1.

This is a confirmed **device pin-function** result, not yet a confirmed CS1x board strap result. The current scan transcription labels Wave Row nets `WD0–WD15`, but those names alone do not prove that IC20 is strapped high or that all 16 output pins are connected as assumed. The remaining decisive checks are: trace IC20 pin 33 to its actual rail/net, trace pin 31 to its destination, and continuity-map IC20 D0–D15 against the named WD nets and SWP00 MD0–MD7 pins. Until then the production mode and address transform stay unresolved.

Datasheet: Macronix MX23C3210, P/N PM0247, 44-pin SOP pin configuration and byte/word mode table: https://www.datasheetq.com/en/pdf-html/61716/Macronix/1page/MX23C3210.html

## 2.2 Independent SWP00/32-Mbit ROM comparison: Yamaha QY700

The QY700 service manual provides a second Yamaha board-level reference for the same SWP00 family and the exact Wave ROM 1 OEM part identity:

- QY700 DM parts list, printed page 76, identifies IC30 as TC170C120SF-003 / Yamaha XQ036A00 (SWP00) and IC32 as Yamaha XR709A00 / Macronix MX23C3210MC-12, ROM 32M (WAVE). The Yamaha XR709A00 and physical MX23C3210MC-12 marking therefore match the CS1x IC20 listing; this is stronger than a generic same-capacity comparison.
- QY700 DM circuit sheet, printed page 76, labels the sound-memory block `ROM-32M (8/16)` alongside SWP00 and DRAM-1M.
- QY700's SWP00 pin-assignment table (printed page 19) independently gives MD0–MD7 as the 8-bit waveform-memory data input and MA0–MA23 as the 24-bit waveform-memory address output, on the same pin numbers as the CS1x SWP00 table.
- QY700 uses only a 32-Mbit Wave ROM in its published parts list. It does not include the CS1x's separate 4-Mbit IC21 / XS291A00, so it is a comparator for IC20 and SWP00 only.

**What this comparison does not prove:** the QY700 schematic transcription's `8/16` annotation states the ROM's selectable organization, not which BYTE level is actually strapped on QY700 or CS1x. The available text extraction has not established the QY700 pin-33 BYTE strap either. No QY700 CE/OE, address-lane or BYTE wiring is copied into the CS1x model. This remains a useful reference to guide a future line-by-line visual trace, not a substitute for tracing CS1x DM drawing 8811294 or measuring the CS1x PCB.

Sources:
- Yamaha QY700 Service Manual, DM circuit sheet printed p.76: https://medias.audiofanzine.com/files/qy700-service-manual-481770.pdf#page=75
- Yamaha QY700 Service Manual, IC30/IC32 parts list: same PDF, DM parts list.
- Yamaha QY700 Service Manual, SWP00 pin assignment table printed p.19: same PDF, LSI PIN DESCRIPTION.
- The CS1x-specific IC20/IC21 mapping remains governed by the CS1x Service Manual, not the QY700 manual.

## 3. IC20 device-level facts

The Macronix MX23C3210 datasheet specifies:
- 32-Mbit mask ROM.
- 4M x 8 in byte mode, or 2M x 16 in word mode.
- Address inputs A0–A20 plus a dual-purpose D15/A-1 pin.
- Separate CE and OE control inputs.
- BYTE pin selects byte/word organisation.

Consequently the IC20 physical mode must be read from the board wiring, especially the BYTE strap and the route of D15/A-1. The service-manual IC18 pin table confirms an 8-bit MD0–MD7 input bus, but that fact alone does not prove the electrical mode or every address connection at IC20.

## 4. IC21 device-level facts and limitation

The service-manual parts list identifies IC21 as MSM534021B, a 4-Mbit Wave ROM. The resulting physical capacity is 524,288 bytes when represented as an 8-bit ROM image.

An exact-part Datasheet Archive OCR entry identifies MSM534021B as a 524,288-word × 8-bit mask ROM, consistent with the 4-Mbit / 512-KiB capacity. The searchable entry is here: https://www.datasheetarchive.com/?q=msm534021b288-wordb724240 . However, a readable manufacturer-origin pin table for this exact suffix has not yet been recovered. Therefore do not publish an exact pin-to-MA mapping, CE/OE polarity, or full board address wiring for IC21 from this OCR summary alone.

## 5. Logic around the Wave ROMs

- IC22 is a SC7SU04FEL inverter. The **CS1x Service Manual's own IC block diagram** shows a six-pin package: pin 1 NC, pin 2 IN, pin 3 VSS, pin 5 OUT and pin 6 VDD. Pin 4 is not assigned in the extracted pin diagram and is left unspecified here. Do not substitute a five-pin drawing from a different board/package reference.
- The DM parts list groups IC3 and IC22 as the same SC7SU04FEL part; the DM schematic places IC22 in the Wave ROM area. IC3 is a separate inverter instance and must not be conflated with IC22's Wave Row signal.
- IC22's existence establishes that one local signal is inverted, but this ledger does **not** assign that signal to IC20 BYTE, IC20 CE/OE, IC21 CE/OE, or an address line until the input and output nets have been traced unambiguously.
- IC9 is a TC74HC139 decoder. The service-manual circuit description lists CS3, RD and A19 among its inputs. Its use as an IC20/IC21 chip selector has not been proven.
- IC12 is a SN74HC138 decoder. It is documented in the control/panel decode section. No verified connection from its outputs to IC20/IC21 control pins has been established.

## 5.1 Wave-row net-name cross-check against SWP00 package pins

A higher-resolution visual inspection of the service-manual DM sheet (printed page 62, drawing 8811294) and the adjacent SWP00 pin-assignment table adds a useful distinction:

- The lower-center sheet area labels the memory block `WAVE ROW`, containing IC20 (32M ROM), IC21 (4M ROM) and the nearby IC22 inverter.
- The sheet-level visual/OCR transcription records memory-side net labels `WA0–WA22` and `WD0–WD15`. Treat these as *schematic net names observed in the Wave Row region*, not as proven one-to-one pin mappings.
- The SWP00 package table independently identifies its waveform interface as `MA0–MA23` outputs and `MD0–MD7` inputs. In particular, MD0 is package pin 49, pin 50 is VSS, MD1–MD7 are pins 51–57; MA0–MA6 are pins 59–65, MA7–MA12 pins 67–72, MA13–MA18 pins 74–79, and MA19–MA23 pins 81–85.
- Therefore the `WD0–WD15` label set must **not** be assigned wholesale to SWP00 MD0–MD7. It may describe a wider ROM-side/host-side bus, a byte/word-lane arrangement, or a visual/OCR interpretation that still requires direct line-by-line tracing. Likewise `WA0–WA22` is not yet proven to be the full MA0–MA23 pin sequence.

This exposes a concrete open question rather than resolving it: how the ROM-side WA/WD nets connect to SWP00 MA/MD pins, including whether IC20 is strapped for byte or word mode and how IC21 is selected. The existing physical map remains empty until those endpoints are traced.

Primary source: Yamaha CS1x Service Manual, LSI pin assignment table for IC18 (printed page 17) and DM circuit sheet (printed page 62, drawing 8811294). The PDF page transcription is also available at https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=52 .

## 6. Current trace status

| Trace item | Status | What is safe to implement now |
|---|---|---|
| IC15 is separate from Wave ROMs | Confirmed | Keep main firmware image separate from waveform ROM inventory |
| IC18 MA0–MA23 and MD0–MD7 interface widths/directions | Confirmed by SWP00 pin table | Keep a 24-bit logical wave address bus and 8-bit data read path |
| IC20 exact part and capacity | Confirmed by Yamaha parts list and Macronix datasheet | Validate 4-MiB image size; record BYTE-mode evidence separately |
| IC21 exact part and capacity | Confirmed by Yamaha parts list | Validate separate 512-KiB physical image size |
| IC20 BYTE mode / D15-A-1 strap | Unresolved | Do not assume byte or word mode yet |
| IC20 address-bit wiring to MA bus | Unresolved | No production SWP00 window |
| IC21 address-bit wiring to MA bus | Unresolved | No production SWP00 window |
| IC20 CE/OE source and polarity | Unresolved | Do not infer a chip-select decoder equation |
| IC21 CE/OE source and polarity | Unresolved | Do not infer a chip-select decoder equation |
| IC22 input/output net names | Part and gate function confirmed; connected net unresolved | Record the inverter, do not assign its signal |
| IC9/IC12 involvement in Wave ROM selection | Unresolved / not established | Do not wire either decoder into the sample-ROM model |
| IC15 raw firmware image | No verified CS1x dump in repository | Do not substitute MU10/MU50/AN1x firmware |

The current code's empty-by-default `Swp00WaveBusMap` remains correct. The two physical ROMs must remain independent until their address windows and any address/data transforms are schematic-verified or dump-verified.

## 7. Next evidence needed to close the trace

1. A legible close-up of the actual DM PCB with board marking/revision visible.
2. Straight-on macro photos of IC20, IC21, IC22, IC9 and IC12, including nearby resistor arrays and trace vias.
3. For IC20: confirm the exact package/marking; inspect BYTE and D15/A-1 continuity; follow A0–A20, CE and OE.
4. For IC21: confirm package/marking and obtain an exact-suffix datasheet or board-level pin continuity map; follow its address and enable pins.
5. Trace IC22 pin 2 and pin 5 to their actual net labels and destination pins.
6. Verify each candidate bus net against the IC18 pin table; preserve separate MA/MD and CA/CD namespaces.
7. Only after those checks, enter two explicit, non-overlapping physical-chip windows into `Swp00WaveBusMap`, with provenance and evidence level. Do not concatenate the images just because their capacities sum to 4.5 MiB.

## 8. Physical-photo lead

An ended eBay listing titled “Yamaha CS1X Main Board XR669” contains one overview photograph of a CS1x main/DM board: https://www.ebay.co.uk/itm/334908945199 . The metal shield obscures the relevant sound-memory region, and the photo does not establish the exact board suffix/revision or readable IC20/IC21/IC22 markings. Treat it as an orientation reference only, not as trace evidence.

## 9. External software-reference audit: S-YXG100 Hybrid

Repository inspected: https://github.com/OnjLouis/syxg100-hybrid (public source, default branch `main`, current README describes version 0.1.9).

### What it is

- A 32-bit Windows VST2 wrapper that retains a supplied S-YXG50 AWM/XG engine and routes selected VL/PVL/SG features to recovered native Yamaha workers.
- The CMake project explicitly rejects non-Windows or 64-bit targets. It depends on Win32 process/shared-memory/event integration and user-supplied Yamaha runtime files; this is not a macOS AU/VST3 sound engine.
- Ordinary GM/XG sound rendering remains in S-YXG50; this repository is not a CS1x driver and contains no SWP00 implementation.

### Sound-data provenance and limitations

- The README states that complete packages use MU1000-derived AWM voices and drum kits converted for the S-YXG50 software engine using SXG-Create-NF.
- The converted table and wave payload is embedded in the user-supplied `syxg50-engine.bin` (README says approximately 87 MiB with extended banks).
- The README explicitly says the repository source and release assets do not contain Yamaha binaries, ROMs, wave tables, or converted voice data. The hybrid DLL contains integration code, not the waveform data.
- The README warns this is not MU hardware emulation: some three/four-element voices are folded to two elements, some unsupported effects are approximated, and some loops retain conversion limitations.
- `Source/ConvertedMuVoiceMap.h` describes a compact optional map for converted-MU engine bank/program availability and aliases. It is not a raw ROM parser, AWM2 sample-descriptor extractor, or SWP00 physical bus map.
- `Source/XgPartModes.*` has useful examples of XG rhythm-part/reset/bank handling, but these are MIDI compatibility rules, not CS1x hardware findings.

### Relevance to this CS1x research

| Research question | Value of this repository |
|---|---|
| CS1x DM schematic / PCB trace | None found |
| IC15 / IC20 / IC21 / IC22 / IC9 / IC12 pin wiring | None found |
| SWP00 MA0–MA23 / MD0–MD7 mapping | None found |
| Authentic CS1x/MU50 ROM dumps or hashes | None supplied |
| Raw AWM2 voice/sample tables | Not supplied; converted data is embedded in an external user-provided engine |
| XG MIDI part/rhythm routing patterns | Useful software comparison only |
| Native CS1x original-sound engine or macOS AU | Not provided |

**Decision:** keep this repository as a secondary MIDI/XG compatibility reference only. Do not copy any bank map, sample address, loop, or converted waveform into the CS1x production catalog as hardware-confirmed data. The CS1x Wave ROM map remains empty-by-default until board-level traces or genuine ROM dumps establish it.

## 10. S-YXG50 software-table comparison

The VEG.BY discussion and the 2026 Madaha / SXG-Create software-table parsers have been reviewed as secondary MU-family references. Their header, 17-segment layout, sample records, DLL resource extraction path and unresolved decoder discrepancy are documented in [CS1X_S_YXG50_TBL_FORMAT_REFERENCE.md](CS1X_S_YXG50_TBL_FORMAT_REFERENCE.md), with the broader software comparison in [CS1X_S_YXG50_SOFTWARE_REFERENCE.md](CS1X_S_YXG50_SOFTWARE_REFERENCE.md). The updated MU50 v1.05 extractor and exact nominal SWP00 read-footprint audit are described in [MU50_V105_TABLE_EXTRACTION.md](MU50_V105_TABLE_EXTRACTION.md). The 1,141-record MU50 footprint result is a format/reader cross-check only; it does not establish CS1x IC20/IC21 wiring or a production SWP00 address window.

## 11. Sources

- Yamaha CS1x Service Manual, June 1996, document 2.7K-454, DM circuit diagram 1/2, drawing 8811294, printed page 62.
  - https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf
- Yamaha CS1x Service Manual, SWP00 LSI pin table, printed page 17; IC block diagrams, printed pages 18–19; DM parts list.
  - Same service-manual URL above.
- Macronix, MX23C3210, 32M-bit Mask ROM (8/16-bit output), datasheet P/N PM0247.
  - https://www.alldatasheet.co.kr/html-pdf/212175/MCNIX/MX23C3210_99/155/1/MX23C3210_99.html
- Current project architecture notes:
  - `docs/CS1X_WAVE_ROM_INVENTORY.md`
  - `docs/SWP00_WAVE_BUS_AND_AWM2_SAMPLE_MAP.md`
  - `docs/CS1X_FULL_HARDWARE_REQUIREMENTS.md`


## IC21 device organization cross-check

The service-manual parts list identifies IC21 as Yamaha XS291A00 / OKI MSM534021B, ROM 4M (WAVE2). The OKI datasheet record describes MSM534021B as 524,288 words × 8 bits, single 5.0-V supply and TTL-compatible. Logically this is a 19-address-input / 8-data-output device. Its 8-bit width is consistent with SWP00's MD0–MD7 interface, but package pins and the actual board routes have not been traced. The exact physical IC21 package drawing and its CE/OE wiring remain unresolved.

Do not equate this logical organization with a verified bus map. IC21's SWP00 base, MA0–MA18 endpoint order, decoder output, CE/OE polarity and data-lane connection still require the Wave Row schematic trace or continuity checks. The MU10 comparison contains no separate 512-KiB IC21-equivalent device.
## IC21 exact MSM534021B datasheet boundary

The exact-part indexed record supports 524,288×8, +5 V and TTL-compatible for MSM534021B. The 1990 OKI databook only lists related MSM534001A (512K×8, DIP-32, 150 ns) and MSM534002A (16-bit/8-bit selectable, DIP-40, 150 ns). Neither related device proves the exact CS1x IC21 package/pinout/time. Keep IC21 pin mapping open until an exact drawing or physical continuity is obtained.

## 10. H8 external address labels and chip-select areas

The CS1x DM CPU/memory block labels local address lines A0–A19 for IC15/IC16/IC17; IC9's select-input set includes CS3, RD and A19. These local line labels alone do not establish the processor's operating mode or complete CPU map. The HD6413002 has an internal area decoder that generates CS0–CS3; the size of each area depends on the MD2–MD0 mode.

The corrected Area 0–3 interpretation follows. The earlier claim that the visible A0–A19 labels favoured Modes 1/2 and that 0x200000/0x400000 must be withdrawn is superseded: the H8 area decoder and CS0/CS2 device connections make Modes 3/4 the stronger candidate. No exact address map is marked final until the mode strap and all CE paths have been checked.

## 11. H8 chip-select area decode — revised 2026-12-15

The HD6413002 hardware manual clarifies that CS0–CS3 are internal area-select outputs for Areas 0–3. Area sizes are 128 KiB in Modes 1/2 and 2 MiB in Modes 3/4. This is the relevant CPU-side decode layer for the CS1x DM board.

| Signal | CS1x device connection | Modes 1/2 base | Modes 3/4 base |
|---|---|---:|---:|
| CS0 | IC15 Main ROM | 0x00000 | 0x000000 |
| CS1 | possible IC16/IC17 SRAM CE path — not fully traced | 0x20000 | 0x200000 |
| CS2 | IC18 SWP00 host chip-select | 0x40000 | 0x400000 |
| CS3 | IC9 decoder input | 0x60000 | 0x600000 |

### Why Modes 3/4 are strongly favoured

- IC15 is 8 Mbit / 1 MiB and the DM drawing shows it selected by CS0. A single CS0 area in Modes 1/2 is only 128 KiB; Modes 3/4 give CS0 a 2-MiB area that can contain the 1-MiB ROM. No external multi-area combining logic has yet been identified for CS0.
- IC18 SWP00 is directly selected by CS2. In Modes 3/4, CS2 selects Area 2 beginning at 0x400000. SWP00 receives local A0–A10, so 0x400000–0x4007FF is the first register-window candidate. Since only 11 local address bits are shown, the window may mirror across the larger 2-MiB CS2 area unless additional gating exists.
- The two SRAM parts provide 64 KiB across LWR/HWR byte lanes. If their CE wiring is CS1, their likely byte-addressed window begins at 0x200000 and spans 0x200000–0x20FFFF. The CS1-to-CE path is still not directly confirmed.
- IC9 receives CS3/RD/A19. In Modes 3/4, Area 3 starts at 0x600000; the exact IC9 output destinations and Boolean decode are still open.

This is a strong **candidate Mode 3/4 CS1x map**, not yet a final production map. The mode straps MD2/MD1/MD0 at IC11 must be measured before choosing Mode 3 (8-bit initial bus) versus Mode 4 (16-bit initial bus). The H8's PA4–PA7 pins become A20–A23 in Modes 3/4; A21–A23 require BRCR bits 7–5 cleared before those upper address outputs are valid. Firmware BRCR setup must be inspected once a genuine IC15 dump is available.

References:
- Yamaha CS1x Service Manual DM drawing printed p.62: IC15/CS0, IC18/CS2, IC9 inputs CS3/RD/A19, SRAM byte lanes LWR/HWR.
- Renesas HD6413002 Hardware Manual §6.3.1/Figure 6-2: area size and address boundaries.
- Renesas HD6413002 Hardware Manual §6.3.2: CS0–CS3 area selection.
- Renesas HD6413002 Hardware Manual §§3.4.3–3.4.4 and Table 3-3: A20–A23/BRCR behavior.
