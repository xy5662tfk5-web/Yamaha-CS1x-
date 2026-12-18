# CS1x physical Wave ROM inventory

## Service-manual identities

The June 1996 Yamaha CS1x Service Manual lists two separate waveform ROM devices:

| Logical chip | DM schematic reference | Yamaha part no. | Part marking | Capacity | Bytes |
|---|---|---|---|---:|---:|
| Wave ROM 1 | IC20 | XR709A00 | MX23C3210MC-12 | 32 Mbit | 4,194,304 (4 MiB) |
| Wave ROM 2 | IC21 | XS291A00 | MSM534021B | 4 Mbit | 524,288 (512 KiB) |
| Total | — | — | — | 36 Mbit | 4,718,592 (4.5 MiB) |

The Main ROM is separate and is not part of this Wave ROM set. The DM circuit diagram (printed page 62 / PDF page index 51) labels the two Wave ROM blocks IC20 and IC21, respectively. Its adjacent inverter block identifies IC22; the DM component list (printed page 63 / PDF page index 52) groups IC3 and IC22 as SC7SU04FEL / Yamaha X1348A00 single inverters. This is also consistent with the CS1x IC Block Diagram (printed page 18 / PDF page index 16), which gives the CS1x-specific IC22 terminal labels. An earlier sentence in this inventory incorrectly assigned the NJM78L05UA / XJ598A00 regulator to IC22; that assignment is withdrawn. The regulator must be kept separate from IC22 until its own designator is confirmed from the DM list. The correct Wave ROM 2 reference remains IC21, not IC22. The separate +5-V regulator in this same DM board is **IC23: NJM78L05UA / Yamaha XJ598A00** (not IC22).

## Decoder parts and DM reference designators

The DM-board component list on ManualsLib page 53/61 (printed page 63) explicitly identifies:
- **IC9: TC74HC139AF-TP1 / Yamaha XE462A00** — dual 2-to-4 demultiplexer.
- **IC12: SN74HC138NSR / Yamaha XD835A00** — 3-to-8 demultiplexer.

This resolves the previous IC9 ambiguity. The IC block-diagram page also lists both decoder families, and the electrical parts list (ManualsLib page 60/61) reports quantity 02 for each family. The per-reference DM list is the source for assigning IC9 and IC12; the generic parts inventory alone cannot do that.

Identifying the IC9 package does **not** yet reveal which of its two decoder sections is used for ROM selection, its input/enable net names, the output connected to IC20/IC21, output enable state, or the SWP00 bus address window. The TC74HC139 has active-low decoded outputs as a device property, but that alone does not establish the polarity or logic path at the ROM chip-select pins.

Sources:
- Yamaha CS1x Service Manual, DM circuit diagram 1/2: https://www.manualslib.com/manual/4081037/Yamaha-Cs1x.html?page=52
- Yamaha CS1x Service Manual, DM component list / circuit diagram 2/2: https://www.manualslib.com/manual/4081037/Yamaha-Cs1x.html?page=53
- Yamaha CS1x Service Manual, IC Block Diagram: https://www.manualslib.com/manual/4081037/Yamaha-Cs1x.html?page=17
- Yamaha CS1x Service Manual, electrical parts list: https://www.manualslib.com/manual/4081037/Yamaha-Cs1x.html?page=60

## Cross-model hardware reference: Yamaha QY700

The QY700 Service Manual identifies:
- IC30 as TC170C120SF-003 / Yamaha XQ036A00 (SWP00).
- IC32 as MX23C3210MC-12 / Yamaha XR709A00 (32M WAVE ROM).
- The block diagram places the 32M WAVE ROM and a separate DRAM on the SWP00 sound-memory path.

The QY700 is therefore a second Yamaha SWP00 board using the same 4-MiB physical Wave ROM part as CS1x Wave ROM 1. Its single-wave-ROM circuit is a useful comparison for the 4-MiB part. QY700 does not have the additional CS1x 512-KiB XS291A00 device in its published parts list, so its board wiring cannot be copied as a complete CS1x memory map.

A user-supplied MU50 archive has now provided an even stronger content reference: the MU50 SWP00 members `xq057c0.ic18` + `xq058c0.ic19`, concatenated at offsets 0 and 0x200000 per MAME's layout, match the MAME MU10 `xr709a0.ic11` image by CRC32 and SHA-1. Since CS1x IC20 has the same XR709A00 / MX23C3210MC-12 identity, the ordered MU50 pair is a high-confidence 4-MiB content candidate. It is not a physical dump from a CS1x board; the separate 512-KiB CS1x IC21 image remains missing. A second user-supplied QS300 archive independently provides the same two SWP00 ROM contents under the MAME filenames `xq057c0.ic10` + `xq058c0.ic11`; their ordered 4-MiB concatenation has the same CRC32 `4261C0BC`, SHA-1 `5286b933976f9e3a9ca82523b8d591b616cf9479` and SHA-256 `9756a9371d3c057b6fd7e1d6716c5e31fac9515356d056ab1ce651306a53ace9`. The QS300 MAME driver itself comments that this pair is identical to the MU50 pair. This is an independent archive confirmation of the candidate Wave ROM 1 contents, not a physical CS1x read and not evidence for IC21. See [Wave ROM 1 MU50/MU10 reference](CS1X_WAVE1_MU10_REFERENCE.md) and [uploaded archive audit](CS1X_UPLOADED_ARCHIVES_AND_ARCHITECTURE_AUDIT.md).

Source: Yamaha QY700 Service Manual, DM block diagram, DM circuit diagram and parts list: https://medias.audiofanzine.com/files/qy700-service-manual-481770.pdf

## Cross-model hardware reference: Yamaha PSR-520 / PSR-620

The Yamaha PSR-520/PSR-620 Service Manual documents another board using the **same SWP00 device family**, with a useful two-Wave-ROM variant:

| Model | SWP00 | Wave ROM 1 | Wave ROM 2 |
|---|---|---|---|
| PSR-520 | IC201, TC170C120SF-003 / XQ036A00 | IC203, KM23C16000B, 16 Mbit | — |
| PSR-620 | IC201, TC170C120SF-003 / XQ036A00 | IC203, KM23C16000B, 16 Mbit | IC204, KM23C16000B, 16 Mbit |

The parts list explicitly marks IC204 as **PSR-620 only**. The same manual's SWP00 LSI pin table assigns MD0–MD7 as the 8-bit Wave Memory Data Bus and MA0–MA23 as the 24-bit Wave Memory Address Bus; the listed package pin numbers match the CS1x SWP00 bus table. This makes PSR-620 a second concrete example of one SWP00 using two separate physical Wave ROM chips, rather than an assumed concatenated image. It also shows the same SWP00 board family appearing in both one-ROM and two-ROM memory configurations.

The PSR-620 DM schematic sheet KEC-12385-2/4 (printed sheets 38–40) places IC201 (SWP00), IC203 and IC204 together in the Tone Generator section. The components list also identifies IC205 as an SN74HC04N inverter and IC002 as a TC74AC139P/TC74HC139P dual 2-to-4 decoder. These logic parts are **comparison leads only**: the available schematic image has not been transcribed pin-by-pin with enough confidence to assign their inputs/outputs to either ROM's CE/OE pin. No PSR-620 address window or select equation is copied into the CS1x production map.

**Important model boundary:** the PSR-620 uses two 16-Mbit KM23C16000B devices. These are not the CS1x IC20 MX23C3210MC-12 (32 Mbit) or IC21 MSM534021B (4 Mbit). The PSR board therefore helps validate the general SWP00 external-memory interface and gives a real two-ROM schematic to compare, but it does not reveal the CS1x IC20/IC21 address split or pin wiring.

Sources:
- Yamaha PSR-520/PSR-620 Service Manual, SWP00 LSI pin description (printed page 13–14): https://www.manuels.solutions/files/PSR520.pdf#page=12
- Yamaha PSR-520/PSR-620 Service Manual, overall DM circuit diagram 1/2, sheets 38–40 (KEC-12385-2/4): https://www.manuels.solutions/files/PSR520.pdf#page=46
- Yamaha PSR-520/PSR-620 Service Manual, PSR-620 parts list identifying IC201/IC203/IC204/IC205: https://www.manuels.solutions/files/PSR520.pdf#page=45
- Samsung Memory ICs Function Guide, page 143: KM23C16000B(G) is listed as 16 Mbit, 2M × 8 / 1M × 16, programmable CE/OE, 42-DIP/44-SOP: https://manuals.plus/m/574956dcc799c70a1a95a3224c8abf2814e3a74354998432e2fc2e93115ea0bb.pdf#page=134

## QY700 cross-check of SWP00 package pin assignments

The QY700 Service Manual independently lists the TC170C120SF-003 / XQ036A00 SWP00 package. Its printed-page-19 LSI pin table assigns MD0–MD7 to pins 49, 51–57 and MA0–MA23 to pins 59–65, 67–72, 74–79 and 81–85. These package-pin assignments exactly match the CS1x SWP00 table recorded above.

QY700 DM parts list identifies IC30 as SWP00 and IC32 as the exact 32-Mbit Wave ROM part MX23C3210MC-12 / XR709A00 used by CS1x IC20. QY700 has one 32-Mbit Wave ROM; it does not contain the additional 4-Mbit CS1x IC21. The QY700 circuit sheet's indexed text identifies the sound-memory block but is not sufficient for a trustworthy pin-by-pin net trace. Consequently this comparison confirms the ASIC bus pinout and shared IC20 part identity, not the QY700 ROM wiring or any CS1x address window.

Sources:
- Yamaha QY700 Service Manual, SWP00 LSI pin description (printed page 19): https://medias.audiofanzine.com/files/qy700-service-manual-481770.pdf#page=19
- Yamaha QY700 Service Manual, circuit diagram 1/2 (DM, printed page 76): https://medias.audiofanzine.com/files/qy700-service-manual-481770.pdf#page=75
- Yamaha QY700 Service Manual, parts list (IC30 SWP00 / IC32 XR709A00): https://medias.audiofanzine.com/files/qy700-service-manual-481770.pdf#page=83

## Exact base-marking cross-reference for IC21: MSM534021B

The exact CS1x IC21 marking also appears as Yamaha ROM labels in other products, but those examples demonstrate why **part identity must not be confused with ROM role**:

- A SY85 owner reports a soldered OS ROM marked `(c) 1992 YAMAHA / XL917B0 / M534021B-07` at IC8. The SY85 Service Manual identifies IC8 as a 4-Mbit ROM on the **main CPU bus**, separate from the waveform subsystem (which uses IC23–IC25 as three 16-Mbit Wave ROMs). The owner read that specific chip as a 512-KiB image using an HN27C4001 profile; that is a community report, not a manufacturer pinout or a verified ROM dump. Sources: [SY85 owner report](https://yamahamusicians.com/forum/threads/sy85-rom-samples.3706/) and [Yamaha SY85 Service Manual](https://analogpolyphonic.com/public/files/yamaha-sy85-service-manual-sm1-sm2-test-program-parts-list-diagrams.pdf).
- The QY20 ROM catalogue lists `QY20_FirmWare_1A0_93-01-12-OKI-M534021B-13.BIN` as a 512-KiB program ROM image with 27C040 replacement compatibility. This is again a **program ROM**, not a Wave ROM. Source: [Yamaha QY20 ROM and service notes](https://analogpolyphonic.com/yamaha-qy20).
- The exact OKI `MSM534021B` OCR description identifies a 524,288-word × 8-bit Mask ROM, single 5.0-V supply and TTL-compatible I/O. This establishes logical organization/electrical family only; the accessible OCR listing does not expose a trustworthy exact-target package pin diagram. Source: [Datasheet Archive exact-part OCR index](https://www.datasheetarchive.com/?q=0d210).

A July 1999 OKI product-selection guide separately lists the related `MSM534001E` as a 4-Mbit, 512K × 8 part in 32-DIP / 32-SOP / 32-TSOP-I packages with `MSM27C401CZ` compatibility. This is a **related variant only**, not a pinout confirmation for the CS1x's exact `MSM534021B`. The catalog is useful for establishing a plausible 32-pin 4-Mbit package family, but it cannot justify assigning IC21 pins 1–32. Source: [OKI Datasheet CD-ROM, July 1999, product selection guide](https://en.wikichip.org/w/images/3/3e/OKI_Datasheet_%28July%2C_1999%29.pdf#page=62).

**IC21 conclusion:** its target capacity and 19-bit × 8-bit logical organization remain supported by the CS1x parts list and exact-part OCR. The exact physical package, pin numbering, CE/OE polarity, connected MA bits and address window remain unverified. Do not substitute the SY85 or QY20 program ROM bytes for IC21, and do not promote the MSM534001E related-part drawing into production pin metadata.

## Board-trace ledger

Use the [CS1x DM Wave ROM pin-to-net trace worksheet](CS1X_DM_WAVE_ROM_PIN_TRACE_WORKSHEET.md) to record actual DM-board pin continuity, decoder enable/output nets, IC20/IC21 CE/OE and the derived SWP00 address windows. The worksheet deliberately leaves all unmeasured board nets blank.

The [CS1x Wave ROM board-trace ledger](CS1X_WAVE_ROM_TRACE_LEDGER.md) records which component-level facts are established and lists the remaining IC20/IC21/IC9/IC12 continuity and decode work. Do not interpret the related-part IC21 pinout as a verified target pinout.

## Code

The C++ inventory header `cs1x_board_decoder.hpp` records IC9 = TC74HC139AF-TP1 / XE462A00 and IC12 = SN74HC138NSR / XD835A00 as explicit board components. Decoder package functions are modelled, but each record explicitly has `boardNetAssignmentsVerified=false`; no section, input net, output or address window is assigned to either physical ROM.

`Cs1xWaveRomSet` holds Wave ROM 1 and Wave ROM 2 as independent physical images. It:

- validates exact expected byte capacity before accepting an image;
- reports physical part marking, expected/actual byte size, CRC32 and SHA-256;
- provides per-chip byte reads with independent address bounds;
- rejects truncated, oversized and empty images;
- preserves any previously loaded chip if a replacement image is invalid.

## Important boundary

The CS1x Service Manual pin table confirms that the SWP00 exposes a 24-bit Wave Memory Address Bus (MA0–MA23) and an 8-bit Wave Memory Data Bus (MD0–MD7). The code now records these interface widths. This is a physical-ROM inventory and bounded byte-access layer, **not yet the SWP00 chip-select/address map**. It deliberately does not concatenate Wave ROM 1 and Wave ROM 2, choose a chip-select boundary, reorder bytes, or infer how the H8/SWP00 address lines reach the chips. Those transformations must be recovered from the detailed DM-board schematic, verified dumps and/or CPU firmware traces.

### IC20 exact 44-pin SOP pinout

The Macronix MX23C3210MC-12 datasheet identifies the IC20 package as 44-pin SOP. In its 4M × 8 Byte Mode it uses 22 address inputs: D15/A-1 is repurposed as the least-significant address input, followed by A0..A20. BYTE=LOW selects Byte Mode and D0..D7 are active. The component pinout and power/control pins are encoded and tested in `cs1x_wave_rom_pinout.hpp` / `cs1x_wave_rom_pinout_test`. The type explicitly marks the component pinout as datasheet-verified while `boardNetConnectionsVerified` and `byteModeBoardStrapVerified` remain false.

This shows that the 24-bit SWP00 MA bus is wider than IC20's 22 physical address inputs. Two SWP00 address signals must be decoded elsewhere or remain unused; this fact does not identify which lines they are, nor the ROM address window. IC21 is a 512K × 8 device (19 logical address bits), but its exact package pin assignment remains unverified. Neither ROM's address pins have been connected to software bus bits until the DM schematic nets are explicitly traced.

Source: Macronix MX23C3210 datasheet, 44-pin SOP / Byte Mode: https://www.mxic.com.tw/Lists/Datasheet/Attachments/8195/MX23C3210%2C%205V%2C%2032Mb%2C%20v3.5.pdf


The Yamaha service parts list identifies the IC21 device as MSM534021B / XS291A00 and classifies it as a 4-Mbit (512-KiB) Wave ROM. An OKI Semiconductor indexed OCR record for the exact `MSM534021B` marking describes a 524,288-word × 8-bit Mask ROM with a single 5.0-V supply and TTL-compatible I/O. This strengthens the device-organization evidence, but the retrieved record does not expose a sufficiently legible primary pin-configuration drawing or an unambiguous package top-view for the exact target suffix. Do not treat the related-part drawing below as an exact-target pinout.

### Exact IC21 logical organization and related-part evidence

A targeted OKI archive search found an indexed description for the exact target marking `MSM534021B`: 524,288-word × 8-bit Mask ROM, single 5.0-V supply and TTL-compatible I/O. This agrees with the Yamaha CS1x parts list's 4-Mbit / 512-KiB designation and confirms the **logical organization** as 19 address bits and 8 data bits. It does not provide a sufficiently legible exact-target package top-view or the physical pin numbers for those signals.

A second OKI indexed description for `MSM534001B` also specifies 524,288-word × 8-bit, 5.0-V, TTL-compatible operation. It is a useful same-capacity B-suffix comparison, but the accessible record does not yet supply a validated exact pin table for the CS1x's 021B.

The code now records these facts separately as `exactTargetOrganizationVerified=true`, `targetCapacityBytes=0x80000`, `targetLogicalAddressBits=19` and `targetLogicalDataBits=8`. The existing pin table remains explicitly tagged as the MSM534001E related-part drawing; its pin numbers are not assigned to MSM534021B.

Sources:
- OKI MSM534021B indexed OCR description (exact marking, organization, 5.0 V and TTL-compatible I/O): https://www.datasheetarchive.com/?q=0D210
- OKI MSM534001B indexed OCR description (same 524,288 × 8 / 5.0 V / TTL organization): https://www.datasheetarchive.com/?q=msm5
- OKI MSM534001E manufacturer datasheet mirror (package options and device-level pin table): https://www.alldatasheet.com/datasheet-pdf/pdf/11207/OKI/MSM534001E.html

### Higher-confidence 5 V, 32-pin comparison for IC21

A closer electrical-family comparison is now available: the OKI MSM534001E is a 524,288-word × 8-bit mask ROM specified for a single 5.0 V supply and TTL-compatible I/O. Its datasheet lists 32-pin DIP, SOP and TSOP packages and explicitly states 4-Mbit 32-pin EPROM pin compatibility. The page-2 DIP/SOP drawing gives the following pin assignment:

| Pin | MSM534001E signal | Pin | MSM534001E signal |
|---:|---|---:|---|
| 1 | NC | 17 | D3 |
| 2 | A16 | 18 | D4 |
| 3 | A15 | 19 | D5 |
| 4 | A12 | 20 | D6 |
| 5 | A7 | 21 | D7 |
| 6 | A6 | 22 | CE |
| 7 | A5 | 23 | A10 |
| 8 | A4 | 24 | OE |
| 9 | A3 | 25 | A11 |
| 10 | A2 | 26 | A9 |
| 11 | A1 | 27 | A8 |
| 12 | A0 | 28 | A13 |
| 13 | D0 | 29 | A14 |
| 14 | D1 | 30 | A17 |
| 15 | D2 | 31 | A18 |
| 16 | VSS | 32 | VCC |

The indexed OKI description for the exact CS1x part MSM534021B identifies it as a 524,288-word × 8-bit mask ROM using a single 5.0-V supply with TTL-compatible I/O. The CS1x DM circuit diagram also gives a model-specific 32-terminal schematic signal map for IC21: A0–A18, D0–D7, CE, OE, VCC and VSS are labelled against numbered terminals 1–32. This is now recorded as schematic evidence in cs1x_ic21_pinout_candidate.hpp; it is not inferred from the related MSM534001E datasheet. The exact physical package outline/lead geometry and pin-1 orientation remain unverified, as do the PCB net connections from these terminal signals to WA/WD/SWP00. Do not copy the MSM534001E active-low CE/OE claim to IC21 without exact-target evidence.

The board-level chip-select, address-line and SWP00 MA-to-IC21 mapping remains unresolved even after a future package pinout confirmation. A chip pinout alone does not identify the PCB net connected to each pin.

The MSM534001E comparison-part drawing is transcribed into `include/cs1x/cs1x_ic21_pinout_candidate.hpp` and tested by `cs1x_ic21_pinout_candidate_test`. The C++ type records the CS1x target marking as MSM534021B but sets evidence to `RelatedPartOnly`, `exactTargetPartPinoutVerified=false`, and `boardNetConnectionsVerified=false`. It is a documentation/research aid only: it does not provide production IC21 pin metadata and does not enable any runtime window.

### Board-net trace status

The DM circuit sheet (printed page 62; ManualsLib page 52/61) visually shows SWP00, IC20 Wave ROM 1, IC21 Wave ROM 2 and decoder IC9 in the same sound-memory section. The companion SWP00 LSI pin-description table establishes MA0–MA23 as SWP00 address outputs and MD0–MD7 as data inputs. These sources establish the endpoints and widths, but the current scan does not support a reliable bit-by-bit transcription of every line between the SWP00 package, IC9 and the two ROM packages. In particular, no MA bit is currently assigned to an IC20/IC21 address pin in production code, and no IC9 input/enable/output is assigned to a ROM CE pin.

The following *capacity-compatible* direct-wire model is a hypothesis only, not an observed board netlist:
- IC20's 22 Byte-Mode address inputs could consume MA0–MA21 in ascending address significance.
- IC21's 19 address inputs could consume MA0–MA18 in ascending address significance.
- The remaining upper MA lines and IC9 decoded outputs would then participate in chip-window selection.
- MD0–MD7 could be shared by both ROMs and sampled by SWP00.

No address window such as 0x000000/0x400000 is selected from this hypothesis. The existing production map remains empty; `WaveMapEvidence::Hypothesis` continues to be rejected by normal runtime loading.

A conclusive netlist needs the high-resolution DM schematic/PCB continuity at IC20 and IC21 pins, including BYTE/CE/OE and the IC9 inputs, enables and outputs. Until then, any direct MA-to-address mapping remains a useful candidate for bench verification, not a restored hardware fact.


Sources:
- OKI MSM534001E datasheet, power, organization, packages and 32-pin EPROM compatibility: https://www.alldatasheet.com/datasheet-pdf/pdf/11207/OKI/MSM534001E.html
- OKI MSM534001E, page 2, DIP/SOP pin diagram: https://www.alldatasheet.com/html-pdf/11207/OKI/MSM534001E/103/2/MSM534001E.html
- Datasheet Archive indexed description of the exact MSM534021B: https://www.datasheetarchive.com/?q=0d210


CRC32 is a file-integrity identifier, not proof that a dump is genuine or correctly wired. No original Yamaha ROM content is included in the tests; the tests generate synthetic patterns only to verify sizes and independent address spaces.

## SWP00 package-level wave-bus pinout

The CS1x Service Manual's SWP00 LSI pin-description table (printed page 17; ManualsLib page 15/61) gives the physical pins and directions for both memory buses. The new C++ reference in `include/cs1x/swp00_wave_memory_bus_pinout.hpp` records these exact ASIC pin numbers and the dedicated test checks every bit-to-pin entry:

| Bus bit | SWP00 pin | Direction at SWP00 |
|---|---:|---|
| MD0 | 49 | Input |
| MD1 | 51 | Input |
| MD2 | 52 | Input |
| MD3 | 53 | Input |
| MD4 | 54 | Input |
| MD5 | 55 | Input |
| MD6 | 56 | Input |
| MD7 | 57 | Input |
| MA0 | 59 | Output |
| MA1 | 60 | Output |
| MA2 | 61 | Output |
| MA3 | 62 | Output |
| MA4 | 63 | Output |
| MA5 | 64 | Output |
| MA6 | 65 | Output |
| MA7 | 67 | Output |
| MA8 | 68 | Output |
| MA9 | 69 | Output |
| MA10 | 70 | Output |
| MA11 | 71 | Output |
| MA12 | 72 | Output |
| MA13 | 74 | Output |
| MA14 | 75 | Output |
| MA15 | 76 | Output |
| MA16 | 77 | Output |
| MA17 | 78 | Output |
| MA18 | 79 | Output |
| MA19 | 81 | Output |
| MA20 | 82 | Output |
| MA21 | 83 | Output |
| MA22 | 84 | Output |
| MA23 | 85 | Output |

The omitted package pins are not address/data bits: pin 50 is VSS between MD0 and MD1; pin 58 is VDD; pins 66 and 80 are VSS; pin 73 is VDD. The table describes the SWP00 ASIC package, not a traced board netlist. It does **not** identify which MA pins reach each physical ROM address input, which decoder output selects IC20/IC21, or whether intermediate logic transforms the address. Those board connections remain open.

Source: Yamaha CS1x Service Manual, SWP00 LSI pin description (printed page 17; ManualsLib page 15/61): https://www.manualslib.com/manual/4081037/Yamaha-Cs1x.html?page=15

## SWP00 address-map and sample-map layer

The repository now contains `Swp00WaveBusMap` and `Awm2SampleMap`. Neither installs a guessed CS1x chip-select mapping. Each physical window must be entered with explicit evidence, and the sample-map validator refuses a sample whose encoded byte span is not covered by eligible bus windows.

## SWP00 streaming-block contract (from MAME source)

The portable sample map follows the SWP00 streaming-block behavior in MAME's `src/devices/sound/swp00.cpp`:

| Register | Meaning | Width |
|---|---|---:|
| 0x0A/0x0B | Samples before loop point (`start`) | 16-bit |
| 0x30 | Format/control byte | 8-bit |
| 0x31–0x33 | Byte address of loop anchor | 24-bit |
| 0x36/0x37 | Number of samples in loop | 16-bit |

SWP00 key-on initializes the sample position to `-start`. The address is the loop anchor / sample position zero. It uses two-point linear interpolation and reads both the current sample and the adjacent next sample.

- For a normal loop (`loopSamples > 0`), the engine advances through the pre-loop segment, then loops over positions `[0, loopSamples)`. The sample record must include one adjacent guard sample beyond the last loop sample for interpolation.
- For one-shot playback (`loopSamples == 0`) with a non-empty pre-loop, the engine outputs the pre-loop samples and interpolates the last pre-loop sample toward the anchor.
- For the edge case `preLoopSamples == 0 && loopSamples == 0`, SWP00 still renders position zero once and reads position one as the interpolation neighbour. This requires two post-anchor positions even though the loop counter is zero.
- PCM16 uses two bytes per sample; PCM8 uses one byte; PCM12 packs four samples into six bytes and may read up to the adjacent 16-bit word at a group boundary; compressed 8-bit uses DPCM state and a forward byte stream.

`Awm2SampleMap::minimumEncodedSpanBytes()` now computes the complete encoded span on both sides of the anchor, including the interpolation guard. The validator checks that the physical encoded span and SWP00 24-bit address map cover those required bytes. The PCM12 calculation is deliberately conservative at packed-group boundaries. This validates bounds, not the actual CS1x ROM directory or sample-loop records.

Source: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp#L103-L133 and #L167-L303.

## Next reverse-engineering step

Once verified ROM dumps are available, record CRC32/SHA-1/SHA-256 for each physical chip. Compare the CS1x 4 MiB Wave ROM 1 against the MAME MU10 xr709a0.ic11 image (the exact Yamaha part-number match XR709A00, CRC32 4261c0bc, SHA-1 5286b933976f9e3a9ca82523b8d591b616cf9479). MU50 is useful as a cross-model reference for SWP00 sample/voice descriptor semantics, but its two Wave ROMs are 16-Mbit (2-MiB) devices and are not direct size/part candidates for the CS1x 512-KiB Wave ROM 2. Only after a physical CS1x dump matches should this candidate be treated as a verified Wave ROM 1 image; then recover the additional 512 KiB Wave ROM 2 placement and the AWM2 sample directory. Only after that should the two byte spaces be mapped into the SWP00's 24-bit read interface.


## User-supplied physical ROM audit

The repository includes a profile-aware audit command for dumps obtained by the user from their own CS1x board:

```sh
python3 tools/rom_audit.py ./wave1.bin --cs1x-chip wave1 --compare-mu10-wave1-candidate
python3 tools/rom_audit.py ./wave2.bin --cs1x-chip wave2
```

The profiles enforce only the service-manual physical capacities and report the relevant Yamaha part number/chip marking:

- Wave ROM 1 / XR709A00 / MX23C3210MC-12: exactly 4,194,304 bytes.
- Wave ROM 2 / XS291A00 / MSM534021B: exactly 524,288 bytes.

The command prints CRC32, SHA-1 and SHA-256. The optional MU10 comparison reports both CRC32 (`4261C0BC`) and SHA-1 (`5286b933976f9e3a9ca82523b8d591b616cf9479`) against the MUTable MU10 Wave ROM 1 candidate. Matching both fingerprints establishes identical file content to that reference image, but does not prove that the image came from a physical CS1x. Size and hashes alone cannot establish ROM authenticity or the board's chip-select/address mapping. The audit never modifies, patches, combines or redistributes ROM images.


## MU10 cross-model parser

The repository now includes `tools/mu10_reference_parser.py`, a local-only parser for the MU10 512-KiB firmware layout. It walks 743 variable-length normal voices, resolves the three TG300B/XG/SFX bank-family maps through 71 program banks, decodes 80-byte voice elements and their Wave IDs, and links each Wave ID to the raw 16-bit sample-set reference. It resolves each Program to a normal-voice record and name when the table-relative offset matches. It also exports 1,141 16-byte sample descriptors and all 247 sample-set words, plus three drum-bank selector maps, 23 drum kits, 353 drum-voice records and 87 SFX-to-normal-voice references. Embedded drum sample metadata is kept separate from melodic sample descriptors. The report is always tagged MU10-only; no MU10 offsets are installed as CS1x production metadata.

See [MU10 XG/AWM2 reference](MU10_XG_AWM2_REFERENCE.md) and run:

```sh
python3 tools/mu10_reference_parser.py /path/to/xs289a0.ic07 --json-report ./mu10-reference.json
python3 -m unittest tools/test_mu10_reference_parser.py -v
```

## MU10/MU50 cross-model source notes

The open-source TaleTN/MUTable parsers provide inspectable Yamaha XG voice/sample-table references, but they are not recovered CS1x firmware maps.

- MU10 xr709a0.ic11: Wave ROM 1, 32 Mbit / 4 MiB; SHA-1 5286b933976f9e3a9ca82523b8d591b616cf9479. The physical marking matches the CS1x Wave ROM 1 chip type.
- MU10 xs289a0.ic07: program firmware ROM (4 Mbit / 512 KiB), not a waveform ROM and not the CS1x Wave ROM 2 XS291A00.
- MU50 xq057c0.ic18 and xq058c0.ic19: two 16-Mbit / 2-MiB Wave ROMs, not direct candidates for the CS1x 512-KiB second Wave ROM.

MUTable's MU10 parser reads a 512-KiB program image and describes 743 normal-voice records (10-byte header plus one or two 80-byte elements), 1,141 16-byte sample descriptors and a 247-entry Wave-ID-to-sample-offset map. The sample descriptor contains attenuation, coarse/fine pitch, attack/loop lengths, a 24-bit sample/loop address, format/loop control and note limits. MU10's 12-bit PCM, 8-bit PCM and DPCM field interpretations can guide cross-model parser tests, but these offsets, counts and transfer semantics remain MU10-only until independently confirmed against CS1x firmware.

References:
- https://github.com/TaleTN/MUTable/blob/main/mu10.cpp
- https://github.com/TaleTN/MUTable/blob/main/mu50.cpp
