# CS1x physical Wave ROM inventory

## Service-manual identities

The June 1996 Yamaha CS1x Service Manual lists two separate waveform ROM devices:

| Logical chip | DM schematic reference | Yamaha part no. | Part marking | Capacity | Bytes |
|---|---|---|---|---:|---:|
| Wave ROM 1 | IC20 | XR709A00 | MX23C3210MC-12 | 32 Mbit | 4,194,304 (4 MiB) |
| Wave ROM 2 | IC21 | XS291A00 | MSM534021B | 4 Mbit | 524,288 (512 KiB) |
| Total | — | — | — | 36 Mbit | 4,718,592 (4.5 MiB) |

The Main ROM is separate and is not part of this Wave ROM set. The DM circuit diagram (ManualsLib page 52/61) labels these two Wave ROM blocks IC20 and IC21, respectively, and shows Decoder IC9 nearby. This designator identification does not reveal the full decoder truth table or the SWP00 bus address windows. The DM component list on printed page 63 identifies IC22 as NJM78L05UA / XJ598A00 regulator, not a waveform ROM. Earlier working notes that labelled Wave ROM 2 as IC22 were incorrect; the correct reference is IC21.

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

Source: Yamaha QY700 Service Manual, DM block diagram, DM circuit diagram and parts list: https://medias.audiofanzine.com/files/qy700-service-manual-481770.pdf

## Code

The C++ inventory header `cs1x_board_decoder.hpp` records IC9 = TC74HC139AF-TP1 / XE462A00 and IC12 = SN74HC138NSR / XD835A00 as explicit board components. It stores decoder function sizes only; it deliberately does not assign a section, output or address window to either physical ROM.

`Cs1xWaveRomSet` holds Wave ROM 1 and Wave ROM 2 as independent physical images. It:

- validates exact expected byte capacity before accepting an image;
- reports physical part marking, expected/actual byte size and CRC32;
- provides per-chip byte reads with independent address bounds;
- rejects truncated, oversized and empty images;
- preserves any previously loaded chip if a replacement image is invalid.

## Important boundary

The CS1x Service Manual pin table confirms that the SWP00 exposes a 24-bit Wave Memory Address Bus (MA0–MA23) and an 8-bit Wave Memory Data Bus (MD0–MD7). The code now records these interface widths. This is a physical-ROM inventory and bounded byte-access layer, **not yet the SWP00 chip-select/address map**. It deliberately does not concatenate Wave ROM 1 and Wave ROM 2, choose a chip-select boundary, reorder bytes, or infer how the H8/SWP00 address lines reach the chips. Those transformations must be recovered from the detailed DM-board schematic, verified dumps and/or CPU firmware traces.

### IC20 exact 44-pin SOP pinout

The Macronix MX23C3210MC-12 datasheet identifies the IC20 package as 44-pin SOP. In its 4M × 8 Byte Mode it uses 22 address inputs: the special D15/A-1 pin plus A0..A20. BYTE=HIGH selects Byte Mode and D0..D7 are active. The component pinout and power/control pins are encoded and tested in `cs1x_wave_rom_pinout.hpp` / `cs1x_wave_rom_pinout_test`.

This shows that the 24-bit SWP00 MA bus is wider than IC20's 22 physical address inputs. Two SWP00 address signals must be decoded elsewhere or remain unused; this fact does not identify which lines they are, nor the ROM address window. IC21 is a 512K × 8 device (19 logical address bits), but its exact package pin assignment remains unverified. Neither ROM's address pins have been connected to software bus bits until the DM schematic nets are explicitly traced.

Source: Macronix MX23C3210 datasheet, 44-pin SOP / Byte Mode: https://www.mxic.com.tw/Lists/Datasheet/Attachments/8195/MX23C3210%2C%205V%2C%2032Mb%2C%20v3.5.pdf


The Yamaha service parts list identifies the IC21 device as MSM534021B / XS291A00 and classifies it as a 4-Mbit (512-KiB) Wave ROM. Secondary indexed catalog material associates the exact marking with a 524,288-word × 8-bit, 5-V mask ROM, but an authoritative primary MSM534021B datasheet with an exact package drawing has not been located. Do not treat the related-part drawing below as an exact-target datasheet.

### IC21 related-family pinout candidate (not production wiring)

The exact MSM534021B package pinout is still not established. A useful comparison is the OKI MSM534031E datasheet: it documents a 524,288-word × 8-bit mask ROM, 32-pin DIP/SOP/TSOP package options, and pin compatibility with 4-Mbit EPROMs. Its 32-pin DIP/SOP drawing gives this candidate assignment:

| Pin | Related MSM534031E signal | Pin | Related MSM534031E signal |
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

This table belongs to **MSM534031E only**. It is a related-family candidate, not an asserted pinout for the CS1x's MSM534021B. The E datasheet specifies 3.0/3.3-V operation, whereas the CS1x parts list identifies the B variant; suffix, supply, timing and package differences must be checked against an exact MSM534021B primary datasheet or a legible marking/package inspection before transferring any pin assignment. The TSOP drawing is a separate top-view assignment and must not be confused with the DIP/SOP numbering above.

The repository intentionally continues to leave IC21 pin numbers unmodeled. The next evidence needed is an exact MSM534021B datasheet/package code or a clear photograph of the physical IC21 top marking and package orientation, followed by a continuity trace from IC21 pins to DM-board nets. Even a confirmed chip pinout would not by itself reveal which SWP00 MA signals drive the address inputs or which decoder output drives CE/OE.

Sources:
- OKI MSM534031E datasheet, page 1: organization, package options and EPROM compatibility: https://www.alldatasheet.com/html-pdf/11210/OKI/MSM534031E/49/1/MSM534031E.html
- OKI MSM534031E datasheet, page 2: DIP/SOP and TSOP pin diagrams: https://www.alldatasheet.com/html-pdf/11210/OKI/MSM534031E/103/2/MSM534031E.html
- Yamaha CS1x Service Manual: IC21 is listed as MSM534021B / ROM 4M (WAVE2): https://medias.audiofanzine.com/files/yamaha-cs1x-service-manual-477994.pdf#page=60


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

An indexed OKI description for the exact CS1x part MSM534021B identifies it as a 524,288-word × 8-bit mask ROM using a single 5.0 V supply with TTL-compatible I/O. This makes the 5-V MSM534001E pinout a stronger comparison candidate than the 3-V MSM534031E. However, **the MSM534001E diagram is evidence for MSM534001E only**; no source located so far explicitly confirms that MSM534021B has the identical package and pin assignment. The exact 021B datasheet/package suffix still needs confirmation, or the physical IC21 package and its continuity to DM-board nets need inspection, before assigning any IC21 pin number in production C++ metadata.

The board-level chip-select, address-line and SWP00 MA-to-IC21 mapping remains unresolved even after a future package pinout confirmation. A chip pinout alone does not identify the PCB net connected to each pin.

The related-part drawing is now transcribed into `include/cs1x/cs1x_ic21_pinout_candidate.hpp` and tested by `cs1x_ic21_pinout_candidate_test`. The C++ type records the target marking as MSM534021B but sets evidence to `RelatedPartOnly` and `exactTargetPartPinoutVerified=false`. It is a documentation/research aid only: it does not provide production IC21 pin metadata and does not enable any runtime window.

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
- Datasheet Archive indexed description of the exact MSM534021B: https://www.datasheetarchive.com/?q=4031b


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
