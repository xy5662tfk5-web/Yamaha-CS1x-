# CS1x DM Wave ROM pin-to-net trace worksheet

## Evidence rule

This worksheet is a capture form, not a completed netlist. It separates exact package pin functions from PCB wiring. Leave a board-net field blank until it has been read from a legible schematic or confirmed by continuity/logic measurement on an identified DM board revision.

Do not activate a production `wave_windows.psv` entry from package capacities or from a visually adjacent component. Do not assume that IC21 uses the related MSM534001E pin numbers.

## Board identity and available photo references

The Yamaha service documentation identifies the DM circuit board as assembly part `VU395100`, but is internally inconsistent about its suffix: the DM circuit-sheet note says `XR669B0`, while the electrical parts-list entry says `XR669C0`. A photographed donor board listing shows the silkscreen `XR669 DM A0272`; this is a useful physical identification lead, but it does not establish which documented suffix/revision matches every CS1x board or the exact revision used for any future ROM dump.

Available visual references:
- [Audio Destrukt CS1x teardown (2012)](https://audiodestrukt.wordpress.com/2012/05/19/yamaha-cs1x-teardown-and-repair/) states that it contains high-resolution logic-board photographs. The photos are useful for identifying board placement and orientation; the exposed views do not currently provide a readable IC20/IC21 pin-to-net trace.
- [Reverb donor DM board listing](https://reverb.com/en-fr/item/78987049-yamaha-cs1x-original-main-board-full-working-part-xr669-dm-eprom-bios-xr72500) includes six board photographs. The first full-board photograph visibly shows the silkscreen `XR669`, `A0272`, `DM`, `YAMAHA` and a large socketed DIP device at the left labelled `(C)1996 YAMAHA` / `XR72500` (the photo does not show a reliably readable complete IC15 top code). This is useful physical identity evidence, but do not normalize the visible `XR72500` to the service-manual `XR725C00`. The central/right area is partly hidden by the metal shield; reverse-side views show some PCB tracks but do not provide enough resolution or continuity context to assign IC18/IC20/IC21/IC9/IC12 nets.
- The service manual's printed page 62 (PDF page index 51) is the primary schematic reference; its whole-sheet view establishes topology and reference designators, but not every fine net label at the available rendered scale.

Treat the photo references as revision/geometry evidence only. Before marking any pin-to-net row verified, record the exact board marking and compare that same board against the schematic or a continuity/logic capture.

## Board identification record

| Field | Recorded value |
|---|---|
| CS1x serial / region | |
| DM board assembly marking | VU395100 (service parts list); verify actual board sticker/silkscreen |
| DM PCB revision | Service-manual DM circuit-sheet note says XR669B0; electrical parts-list entry for VU395100 says XR669C0. Resolve against the fitted board before tracing. |
| IC18 marking / orientation | TC170C120SF-003 / XQ036A00; verify fitted board |
| IC20 marking / orientation | MX23C3210MC-12 / XR709A00; verify pin 1 |
| IC21 marking / orientation | MSM534021B / XS291A00; verify package and pin 1 |
| IC3 marking / orientation | SC7SU04FEL / X1348A00; grouped with IC22 in the DM parts list as inverter; verify fitted marking/orientation |
| IC9 marking / orientation | TC74HC139AF-TP1 / XE462A00 |
| IC12 marking / orientation | SN74HC138NSR / XD835A00 |
| IC22 marking / orientation | SC7SU04FEL / X1348A00; CS1x symbol terminals 1=NC, 2=IN, 3=VSS, 5=OUT, 6=VDD; pin 4/package geometry unresolved |
| IC23 marking / orientation | NJM78L05UA / XJ598A00 regulator +5 V; do not confuse with IC22 inverter |
| Measurement date / operator | |
| Schematic / photo evidence files | |

## WAVE ROW local net-label inventory — endpoints intentionally blank

The DM Circuit Diagram 1/2 (printed p.62 / PDF page 52) visibly groups `WA0`–`WA22` and `WD0`–`WD15` under the WAVE ROW section. The labels below are a transcription inventory only. They are not yet tied to SWP00 MA/MD pins or IC20/IC21 package pins.

| Local label group | Schematic labels | Count | Destination status |
|---|---|---:|---|
| Address | `WA0` … `WA22` | 23 | Endpoint/pin mapping unresolved |
| Data | `WD0` … `WD15` | 16 | Endpoint/pin mapping unresolved |

Known separate package interfaces:
- SWP00 IC18: 24 address outputs MA0–MA23 and 8 waveform data inputs MD0–MD7.
- IC20 IC20: MX23C3210MC-12 has 4M×8 byte mode and 2M×16 word mode; actual BYTE strap and which data lane(s) connect to WD are unverified.
- IC21: CS1x schematic symbol contains A0–A18, D0–D7, CE and OE terminals; physical package geometry and board net assignments are unverified.

Do not infer that WA0 maps to MA0, that WD0 maps to MD0, that WA22 leaves MA23 unused, or that WD8–WD15 form a second lane. Those are open questions for continuity/trace evidence.

## SWP00 physical endpoints

The service-manual LSI table gives the package pin numbers below. These identify the ASIC terminals only; they do not prove which PCB net reaches a ROM pin.

| Signal group | Signal | SWP00 package pin | DM net name | Destination pin / device | Evidence / measurement |
|---|---|---:|---|---|---|
| Address output | MA0 | 59 | | | |
| Address output | MA1 | 60 | | | |
| Address output | MA2 | 61 | | | |
| Address output | MA3 | 62 | | | |
| Address output | MA4 | 63 | | | |
| Address output | MA5 | 64 | | | |
| Address output | MA6 | 65 | | | |
| Address output | MA7 | 67 | | | |
| Address output | MA8 | 68 | | | |
| Address output | MA9 | 69 | | | |
| Address output | MA10 | 70 | | | |
| Address output | MA11 | 71 | | | |
| Address output | MA12 | 72 | | | |
| Address output | MA13 | 74 | | | |
| Address output | MA14 | 75 | | | |
| Address output | MA15 | 76 | | | |
| Address output | MA16 | 77 | | | |
| Address output | MA17 | 78 | | | |
| Address output | MA18 | 79 | | | |
| Address output | MA19 | 81 | | | |
| Address output | MA20 | 82 | | | |
| Address output | MA21 | 83 | | | |
| Address output | MA22 | 84 | | | |
| Address output | MA23 | 85 | | | |
| Data input | MD0 | 49 | | | |
| Data input | MD1 | 51 | | | |
| Data input | MD2 | 52 | | | |
| Data input | MD3 | 53 | | | |
| Data input | MD4 | 54 | | | |
| Data input | MD5 | 55 | | | |
| Data input | MD6 | 56 | | | |
| Data input | MD7 | 57 | | | |

## IC20 exact component endpoints

IC20 is the 44-pin SOP MX23C3210MC-12. In Byte Mode, BYTE must be LOW, D15/A-1 becomes the least-significant address input, then A0–A20; D0–D7 are active. CE and OE are active LOW.

| IC20 function | Package pin | Expected signal polarity / mode | DM net name | SWP00 source | Evidence / measurement |
|---|---:|---|---|---|---|
| CE | 12 | Active LOW | | | |
| OE | 14 | Active LOW | | | |
| BYTE | 33 | LOW selects 4M × 8 Byte Mode | | | |
| VSS | 13 | Ground | | | |
| VCC | 23 | Supply | | | |
| VSS | 32 | Ground | | | |
| A-1 (D15 in Word Mode) | 31 | Byte Mode address LSB | | | |
| A0 | 11 | Address input | | | |
| A1 | 10 | Address input | | | |
| A2 | 9 | Address input | | | |
| A3 | 8 | Address input | | | |
| A4 | 7 | Address input | | | |
| A5 | 6 | Address input | | | |
| A6 | 5 | Address input | | | |
| A7 | 4 | Address input | | | |
| A8 | 42 | Address input | | | |
| A9 | 41 | Address input | | | |
| A10 | 40 | Address input | | | |
| A11 | 39 | Address input | | | |
| A12 | 38 | Address input | | | |
| A13 | 37 | Address input | | | |
| A14 | 36 | Address input | | | |
| A15 | 35 | Address input | | | |
| A16 | 34 | Address input | | | |
| A17 | 3 | Address input | | | |
| A18 | 2 | Address input | | | |
| A19 | 43 | Address input | | | |
| A20 | 44 | Address input | | | |
| D0 | 15 | Data output | | | |
| D1 | 17 | Data output | | | |
| D2 | 19 | Data output | | | |
| D3 | 21 | Data output | | | |
| D4 | 24 | Data output | | | |
| D5 | 27 | Data output | | | |
| D6 | 29 | Data output | | | |
| D7 | 30 | Data output | | | |

## IC21 CS1x schematic terminal map — package geometry still open

The original CS1x DM circuit diagram (printed p.62 / PDF p.52) shows IC21 as a 32-terminal WAVE ROM symbol and prints the signal names against the numbered terminals. The terminal map below is transcribed from that CS1x-specific drawing. It is **schematic evidence**, not a manufacturer package drawing: the actual fitted body/lead geometry and pin-1 orientation still need a clear board photograph. The physical PCB nets beyond the component terminals also remain to be traced.

| IC21 schematic terminal | Signal | Function | DM net name / destination | Evidence |
|---:|---|---|---|---|
| 1 | NC | No connect | N/A | CS1x DM sheet |
| 2 | A16 | Address input | | CS1x DM sheet |
| 3 | A15 | Address input | | CS1x DM sheet |
| 4 | A12 | Address input | | CS1x DM sheet |
| 5 | A7 | Address input | | CS1x DM sheet |
| 6 | A6 | Address input | | CS1x DM sheet |
| 7 | A5 | Address input | | CS1x DM sheet |
| 8 | A4 | Address input | | CS1x DM sheet |
| 9 | A3 | Address input | | CS1x DM sheet |
| 10 | A2 | Address input | | CS1x DM sheet |
| 11 | A1 | Address input | | CS1x DM sheet |
| 12 | A0 | Address input | | CS1x DM sheet |
| 13 | D0 | Data output | | CS1x DM sheet |
| 14 | D1 | Data output | | CS1x DM sheet |
| 15 | D2 | Data output | | CS1x DM sheet |
| 16 | VSS | Ground | | CS1x DM sheet |
| 17 | D3 | Data output | | CS1x DM sheet |
| 18 | D4 | Data output | | CS1x DM sheet |
| 19 | D5 | Data output | | CS1x DM sheet |
| 20 | D6 | Data output | | CS1x DM sheet |
| 21 | D7 | Data output | | CS1x DM sheet |
| 22 | CE | Chip enable | | CS1x DM sheet; active level not promoted here |
| 23 | A10 | Address input | | CS1x DM sheet |
| 24 | OE | Output enable | | CS1x DM sheet; active level not promoted here |
| 25 | A11 | Address input | | CS1x DM sheet |
| 26 | A9 | Address input | | CS1x DM sheet |
| 27 | A8 | Address input | | CS1x DM sheet |
| 28 | A13 | Address input | | CS1x DM sheet |
| 29 | A14 | Address input | | CS1x DM sheet |
| 30 | A17 | Address input | | CS1x DM sheet |
| 31 | A18 | Address input | | CS1x DM sheet |
| 32 | VCC | +5 V supply | | CS1x DM sheet |

This directly establishes the model-specific schematic terminal names and numbers for A0–A18, D0–D7, CE, OE, VCC and VSS. It does **not** establish CE/OE active polarity, package vendor/outline, or the copper/net from each terminal into the WA/WD and SWP00 MA/MD circuitry.

The related MSM534001E comparison drawing also uses a 32-pin arrangement and similar signal numbering, but it remains comparison-only. Do not use its documented active-low CE/OE behavior as proof of the MSM534021B's polarity. The direct CS1x DM drawing is the source for the terminal map above.

Sources:
- Yamaha CS1x Service Manual, DM Circuit Diagram 1/2, printed p.62 / PDF p.52: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=52
- Yamaha CS1x Service Manual parts list, printed p.60 / PDF p.60, IC21 = MSM534021B / XS291A00 / 4-Mbit WAVE2: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=60
- Exact-marking OKI MSM534021B indexed organization description (524,288 × 8, +5-V, TTL-compatible, asynchronous I/O): https://www.datasheetarchive.com/?q=MSM534021B

## IC22 component-level package endpoints

The CS1x Service Manual's own IC Block Diagram (printed p.18 / PDF page 16) identifies SC7SU04FEL (X1348A00) as a single inverter and shows these numbered terminals. This CS1x-specific numbering takes precedence over a different five-pin numbering shown in the separate CLP-120 manual.

| IC22 pin | Signal | Component role | DM net name | Destination / connected signal | Evidence / measurement |
|---:|---|---|---|---|---|
| 1 | NC | No connect | N/A | N/A | CS1x Service Manual IC block diagram |
| 2 | IN | Logic input | | | CS1x Service Manual IC block diagram |
| 3 | VSS | Ground | | | CS1x Service Manual IC block diagram |
| 4 | **UNRESOLVED** | Not identified in CS1x diagram | | | Do not infer from other package drawing |
| 5 | OUT | Inverted logic output | | | CS1x Service Manual IC block diagram |
| 6 | VDD | Positive supply | | | CS1x Service Manual IC block diagram |

The CS1x and S80 service-manual symbols both show six numbered terminals. They label OUT as pin 5 and VDD as pin 6, while the function of pin 4 is not shown. The fitted package outline and pin-1 orientation on the actual DM board still need physical confirmation. Do not force the separate CLP-120 five-pin diagram onto IC22.

Pin 2 and pin 5 are the signal endpoints to trace next. The schematic placement of IC22 beside WAVE ROW does not prove that either endpoint carries a particular WA/WD line, ROM CE/OE signal, or SWP00 MA/MD bit. Keep the DM net and destination fields blank until a legible pin-to-net trace or continuity measurement is available.

Sources: Yamaha CS1x Service Manual, IC Block Diagram, printed p.18 / PDF page 16; Yamaha S80 Service Manual, IC Block Diagram, printed p.19, same SC7SU04FEL (XI348A00) numbering:
https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=16
https://dannychesnut.com/Music/Yamaha/S80/S80ServiceManual/S80MAIN_E.pdf#page=19

## Decoder placement note

On the service manual's full DM sheet (printed p.62 / PDF page index 51), IC9 is drawn in the upper shift-register/control-decoder region and IC12 in the central H8/SRAM address-logic region. The SWP00 and IC20/IC21 Wave ROM blocks are drawn in the lower sound-memory region. This makes the decoder package locations easier to find, but neither IC9 nor IC12 is yet confirmed as the actual IC20/IC21 CE/OE source. The worksheet records both package pinouts so their nets can be investigated; do not assume either one is part of the Wave ROM select path until the physical CE/OE trace proves it.

## Higher-resolution WAVE ROW schematic check — 2026-12-07

A clearer full-page scan of the original DM sheet is now available:

https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=52

The lower sound-memory region visibly groups IC20 and IC21 under the WAVE ROW label and places IC22 (SC7SU04F / X1348A00 inverter) immediately beside that group. The bus labels in this region include WA0–WA22 and WD0–WD15. These names and widths are not automatically equivalent to the SWP00 package-level MA0–MA23 / MD0–MD7 table.

IC9 is located in the upper control/shift-register decoder area; IC12 is in the central CPU/control decoder area. The higher-resolution sheet does not establish either decoder as the actual IC20/IC21 CE/OE source. IC22 is a better local trace target, but its exact pin-to-net connections have not yet been followed.

| Device / bus | Visible schematic fact | Net-to-pin trace still required |
|---|---|---|
| IC20 | 32-Mbit WAVE ROM 1 in WAVE ROW region | All WA lines, WD data lane(s), CE and OE |
| IC21 | 4-Mbit WAVE ROM 2 in WAVE ROW region | All WA lines, WD data lane(s), CE and OE |
| IC22 | SC7SU04F inverter adjacent to WAVE ROW | Exact package pinout, which input/output pairs are used, and destination nets |
| WA0–WA22 | Labels on the local waveform-memory bus | Relation to SWP00 MA pins and ROM address pins |
| WD0–WD15 | Labels on the local waveform-memory data bus | Which ROM data outputs feed each line and how the 16 labelled lines connect to the SWP00 MD interface |

Do not assume a direct 1:1 mapping from MA0–MA23 to WA0–WA22 or from WD0–WD15 to MD0–MD7. Record intermediate lane/buffer logic and any address transforms before editing the logical bus map.

## Decoder package endpoints

The standard device pin functions and active-low truth tables are represented in `include/cs1x/cs1x_board_decoder.hpp`. The used section/output and DM net names remain unknown until traced.

### IC9 — TC74HC139AF-TP1 (dual 2-to-4)

| Section | /G pin | A pin | B pin | /Y0 | /Y1 | /Y2 | /Y3 | Used? | Destination |
|---|---:|---:|---:|---:|---:|---:|---:|---|---|
| 1 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | | |
| 2 | 15 | 14 | 13 | 12 | 11 | 10 | 9 | | |

### IC12 — SN74HC138NSR (3-to-8)

| G1 (active HIGH) | /G2A | /G2B | A | B | C | /Y0 | /Y1 | /Y2 | /Y3 | /Y4 | /Y5 | /Y6 | /Y7 | Destination |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| 6 | 4 | 5 | 1 | 2 | 3 | 15 | 14 | 13 | 12 | 11 | 10 | 9 | 7 | |

## CE/OE truth and decoder trace record

Complete one row per physical ROM control input. A chip-select decoder is not identified merely because an output is active LOW: trace the actual destination pin and the full enable path.

| Destination | ROM control pin | Actual DM net | Decoder reference | Decoder section/output | Enable condition | Measured inactive level | Measured active level | Source evidence |
|---|---:|---|---|---|---|---|---|---|
| IC20 CE | 12 | | | | | | | |
| IC20 OE | 14 | | | | | | | |
| IC21 CE | | | | | | | | |
| IC21 OE | | | | | | | | |

## Address-window derivation

Do not fill a base address from ROM size alone. Record the actual Boolean decode and all address permutations first.

| ROM | Bus address bits used | Decoder terms | Bus base | Length | Alias / permutation | Evidence class | Independent read/capture |
|---|---|---|---:|---:|---|---|---|
| IC20 / Wave ROM 1 | | | | 0x400000 | | | |
| IC21 / Wave ROM 2 | | | | 0x080000 | | | |

## Capture procedure and acceptance criteria

1. Photograph both DM-board sides perpendicular to the PCB; include board assembly/revision, reference designators and component pin-1 marks.
2. Confirm package type before counting pins. Do not assume a top-view pin diagram applies to a TSOP/DIP/SOP variant with a different lead layout.
3. With power removed, use continuity measurements to trace ASIC/decoder/ROM endpoints. Record meter mode, probe points and observed resistance; do not infer a net from line crossings on the schematic.
4. With the board powered only in a controlled bench setup, measure IC20 BYTE and ROM CE/OE logic levels using a high-impedance probe. Confirm BYTE=LOW for Byte Mode and record the actual IC20 CE/OE control waveforms.
5. Capture SWP00 MA/MD, IC22 inverter inputs/outputs, WA0–WA22, WD0–WD15 and the actual ROM CE/OE states during note playback. Use an appropriately rated high-impedance logic probe and verify signal voltage before selecting a logic-analyser threshold.
6. Repeat any address-line relationship at several sample reads; record stable mappings and potential aliases.
7. Only promote a pin-to-net row to verified when it is tied to the same identified DM revision and backed by a readable schematic or repeatable continuity/logic capture.
8. Independently hash raw IC20 and IC21 reads. The physical images, pin map and bus windows must agree before the runtime map is tagged `dump_verified` or `schematic_verified`.

The project currently supports separate IC20/IC21 images and evidence-gated wave windows. This worksheet does not change the production runtime map or enable any hypothesis window.


## DM board revision discrepancy in the service manual — 2026-12-14

The same Yamaha CS1x Service Manual contains two different DM board suffixes for board assembly VU395100:

- The DM circuit-diagram/parts note (printed p.63 / PDF page 53) labels the DM board `XR669B0`.
- The electrical parts-list row for DM board `VU395100` (printed p.60 / PDF page 50) lists `XR669C0`.

This may reflect a revision/production variant or an editorial inconsistency; the manual alone does not tell us which suffix is fitted to an individual CS1x. The worksheet therefore no longer calls either suffix the single definitive board revision. Record the actual physical silkscreen/sticker and component population before assigning continuity measurements or transferring any pin-to-net result to another board.

Primary source: Yamaha CS1x Service Manual, Circuit Diagram 2/2 note (printed p.63) and Electrical Parts List (printed p.60):
https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=53
https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=50


## IC22 CS1x-specific terminal numbering

The CS1x Service Manual IC Block Diagram (printed p.18 / PDF p.16) depicts five connected terminals labelled 1=NC, 2=IN, 3=VSS, 5=OUT and 6=VDD. The S80 manual independently repeats these same terminal numbers. For CS1x, therefore, use OUT=5 and VDD=6; terminal 4 is not shown or assigned. This model-specific drawing takes precedence over other Yamaha products that show a different 1–5 map for SC7SU04FEL (OUT=4, VDD=5). Do not use the CLP-120/MU100/P-80 map to renumber CS1x IC22.

`packagePinCount=0` is retained because the actual package outline, fitted lead/pad count and pin-1 orientation have not been inspected on a specific CS1x DM board. The terminal-function map is known from the CS1x manual, but IC22's PCB net destinations remain blank until a legible pin-to-net trace or continuity measurement is available.

Sources:
- Yamaha CS1x Service Manual, IC Block Diagram, printed p.18 / PDF p.16: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=16
- Yamaha S80 Service Manual, IC Block Diagram, printed p.19: https://dannychesnut.com/Music/Yamaha/S80/S80ServiceManual/S80MAIN_E.pdf#page=19


## Public photo and schematic audit — 2026-12-14

This section records what the currently accessible public images actually establish. It does not add any production net assignments.

### DM-board photo leads

| Source | Visible evidence | What it does not prove |
|---|---|---|
| [Audio Destrukt CS1x teardown (2012)](https://audiodestrukt.wordpress.com/2012/05/19/yamaha-cs1x-teardown-and-repair/) | The author explicitly says the post includes several high-resolution photographs of the main logic board. This is the strongest public lead for a detailed board image set. | The article rendering currently exposes the text but not direct image-file links at a usable resolution. No IC20/IC21/IC22/IC9/IC12 pin reading is recorded from it yet. |
| [Reverb XR669 donor-board listing](https://reverb.com/en-fr/item/78987049-yamaha-cs1x-original-main-board-full-working-part-xr669-dm-eprom-bios-xr72500) | One board view shows silkscreen text approximately `XR669 A0272 DM YAMAHA`; other listing views show the board reverse and shielded side. | `A0272` is not the same notation as the service-manual suffixes `XR669B0` / `XR669C0`. The listing photographs do not provide readable close-ups of all five target ICs or a reliable pin-to-net trace. |
| [Syntaur CS1x main-board photo](https://cdn.syntaur.com/images/6448-Lg.jpg) | Shows a CS1x board and its component placement around the battery and I/O connectors. | It is not a sufficiently close or revision-controlled view of the WAVE ROW area. Do not use it for pin numbering or net assignment. |
| [eBay XR669 donor-board listing](https://www.ebay.co.uk/itm/334908945199) | Shows a further XR669-family board view with a metal shield over part of the board. | The visible image is an overview; it does not identify the fitted DM suffix or expose the ROM pins well enough to trace continuity. |

The donor-photo marking and the service-manual suffix discrepancy must remain separate evidence items. The service manual labels DM (VU395100) `XR669B0` in its circuit-board note but `XR669C0` in the electrical parts list. Do not normalize `XR669 A0272` to either suffix without a readable sticker/silkscreen on the actual board being traced.

### Schematic re-review

A fresh visual review of the complete DM sheet (printed p.62 / PDF page index 51) confirms the following board topology:

- IC20 and IC21 are separate devices in the lower sound-memory `WAVE ROW` area.
- IC22 is drawn immediately beside that WAVE ROW section and is identified as an inverter.
- IC9 is in the upper decoder region; IC12 is in the central CPU/control-decoder region. Their component types and active-low output behavior do not prove that either decoder drives IC20/IC21 CE or OE.
- The WAVE ROW drawing labels address/data groupings `WA0–WA22` and `WD0–WD15`. These bus names and widths must not be silently renamed to SWP00's package-level `MA0–MA23` and `MD0–MD7`; the exact correspondence, any lane selection, and any intermediate logic still need a legible pin-to-pin trace.

The full-sheet scan is enough to locate the relevant blocks but not to transcribe every fine wire crossing, package terminal and destination. The schematic therefore improves component placement and signal-group identification only; it does not justify a production `wave_windows.psv` entry or a fabricated IC20/IC21 chip-select equation.

Primary visual source: [Yamaha CS1x Service Manual, DM circuit diagram, printed p.62](https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=52).

### IC15 acquisition status

The 2026-12-14 public-source refresh did not locate a raw `XR725C00` / `272AV***` 1-MiB Main ROM image, a reproducible SHA-256, or a Yamaha update package containing the IC15 bytes. The [Gearspace IC15 dump request](https://gearspace.com/threads/yamaha-cs1x-firmware-dump.1469082/) remains a request rather than a firmware source. Keep the ROM audit profile ready, but do not substitute a MU10/MU50/AN1x image or label a file as CS1x IC15 based on capacity or filename alone.

The photo and schematic audit does not change firmware, runtime maps, ROM images, or AU behavior. The next valid physical-trace evidence must come from a readable photo of the actual identified DM board or repeatable continuity/logic capture tied to that board revision.

## IC22 package pin conflict — added 2026-12-14

Do not assume the CS1x IC Block Diagram's six-numbered-terminal symbol is the fitted package pinout. The CS1x and S80 service manuals label the inverter symbol 1=NC, 2=IN, 3=VSS, 5=OUT, 6=VDD. Other Yamaha service manuals using the same SC7SU04FEL / XI348A00 marking show a five-pin assignment: 1=NC, 2=IN, 3=VSS, 4=OUT, 5=VDD. A parts-catalogue record also identifies the exact marking as Toshiba SOT-153/SOT-23.

The worksheet therefore retains two columns of evidence:
- CS1x schematic terminal numbers: OUT=5, VDD=6.
- Five-pin comparison candidate: OUT=4, VDD=5.

Neither is recorded as the actual fitted board package until IC22's top marking, package lead count and pin-1 orientation are photographed on the identified DM board. The pin-to-net destinations remain blank.

## Wave Row resistor-array candidates: RA15–RA19 (presence unresolved)

Two extractions of the DM sheet disagree about the complete range. The line-by-line searchable text around the WAVE ROW/SWP00 pins appears to show **RA15 and RA16**; a separate structured description of printed page 62 summarizes the resistor-network group as **RA15–RA19**. The full-sheet image is not sharp enough to read each reference individually. Treat RA15/RA16 as readable candidates and RA17/RA18/RA19 as tentative candidates, not as confirmed populated parts. Check the actual fitted DM board and record which designators are present.

The electrical parts list separately identifies:
- RA1, RA5, RA6, RA21–RA26 = 10K × 4 (RE047100);
- RA2 and RA14 = 100 Ω × 4 (RE045100);
- RA27–RA30 = 47K × 4 (RE047470).

It does not list RA15–RA19. Their schematic/structured-extraction labels alone therefore do not prove exact resistor-array part number, ohmic value, element count, package type, or even that all five references are populated in the fitted board. Do not borrow the values from the other array groups.

For the actual board, first record which of the candidate references RA15–RA19 are populated, then record each top marking, package and orientation. Trace each physical element to its two board nets using continuity with power removed. The four rows per candidate below are placeholders only; confirm actual element count before populating them.

| Reference | Top marking / package / orientation | Element | Terminal A net / destination | Terminal B net / destination | Measured value / mode | Evidence |
|---|---|---:|---|---|---|---|
| RA15 | | 1 | | | | |
| RA15 | | 2 | | | | |
| RA15 | | 3 | | | | |
| RA15 | | 4 | | | | |
| RA16 | | 1 | | | | |
| RA16 | | 2 | | | | |
| RA16 | | 3 | | | | |
| RA16 | | 4 | | | | |
| RA17 (tentative) | | 1 | | | | |
| RA17 (tentative) | | 2 | | | | |
| RA17 (tentative) | | 3 | | | | |
| RA17 (tentative) | | 4 | | | | |
| RA18 (tentative) | | 1 | | | | |
| RA18 (tentative) | | 2 | | | | |
| RA18 (tentative) | | 3 | | | | |
| RA18 (tentative) | | 4 | | | | |
| RA19 (tentative) | | 1 | | | | |
| RA19 (tentative) | | 2 | | | | |
| RA19 (tentative) | | 3 | | | | |
| RA19 (tentative) | | 4 | | | | |

Do not infer series termination, pull-up/down or data-lane function from the RA designators. The current text extractions support a candidate group but do not settle every label, fitted population, or circuit purpose.

Sources: Yamaha CS1x Service Manual DM circuit diagram, printed p.62; electrical parts list, printed p.60.


## Historical XR669 photo: board and OS label evidence

An ended Reverb donor-board listing includes a photo of a board marked approximately `XR669 A0272 DM YAMAHA`. The photo shows a socketed DIP device labelled `CS1X YAMAHA`; its second label line appears to end in `72500`, but the full text is not legible enough to transcribe. The seller explicitly described the board as including `OS EPROM BIOS XR72500`.

Use this image as a board/OS-device locator only. It does not establish the exact IC reference designator, full IC15 top marking, device type, package pin count, DM revision equivalence, or raw firmware contents. The listing is ended and the seller account is removed. Do not copy the seller's abbreviated `XR72500` into the verified IC15 part-number field; the Yamaha service manual states `XR725C00 / 272AV***`.

Source: https://reverb.com/en-fr/item/78987049-yamaha-cs1x-original-main-board-full-working-part-xr669-dm-eprom-bios-xr72500
