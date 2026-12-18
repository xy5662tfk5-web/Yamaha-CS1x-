# CS1x WAVE ROW signal reconciliation

**Purpose:** consolidate what the CS1x service manual and device data sheets establish about the SWP00↔IC20/IC21 memory interface, while explicitly separating schematic signal labels from verified net connectivity.

## 1. Three different interfaces — keep them separate

| Interface | Device side | Signal width | Role | Evidence boundary |
|---|---|---:|---|---|
| H8 host ↔ SWP00 | IC11 ↔ IC18 | 8-bit SWP00 host data, CA0–CA10 address | CPU reads/writes SWP00 control registers | CS2 connection is shown; exact H8 Area-2 mode and ABWCR setting still require physical or firmware confirmation |
| SWP00 ↔ waveform ROMs | IC18 ↔ IC20/IC21 | MA0–MA23 address outputs; MD0–MD7 data inputs | AWM2 sample-byte reads | SWP00 pin table gives exact ASIC package pins; WAVE ROW local net mapping is not yet fully traced |
| H8 ↔ main/SRAM memory | IC11 ↔ IC15/IC16/IC17 | H8 D0–D15 and CPU address/controls | Firmware and working memory | Must not be treated as the SWP00 waveform bus |

The critical correction is that SWP00 MD0–MD7 are the *waveform ROM data inputs*. The CPU's 16-bit D0–D15 bus is a separate host-side interface.

## 2. What the CS1x manual and component data establish

| Component | Established facts | Still unresolved |
|---|---|---|
| IC18 SWP00 | MA0–MA23 are 24 outputs; MD0–MD7 are 8 inputs. Pin numbers are recorded in `swp00_wave_memory_bus_pinout.hpp`. | Which MA pins reach each WA net, any address transforms, and which MD bits connect to which WD/ROM output pins |
| IC20 MX23C3210MC-12 / XR709A00 | 4 MiB mask ROM; package-level BYTE, CE, OE, address and data pins are known from the Macronix datasheet. BYTE=LOW selects 4M×8; BYTE=HIGH selects 2M×16. | Actual pin-33 BYTE strap, board routes from IC20 D0–D15, and any high-address/chip-select decode |
| IC21 MSM534021B / XS291A00 | CS1x DM schematic symbol lists 32 numbered terminals: A0–A18, D0–D7, CE, OE, VSS, VCC and NC. Parts list assigns 512 KiB WAVE2. | Exact physical package geometry/pin-1 orientation and all board net connections, including CE/OE polarity from an exact-device source |
| IC22 SC7SU04FEL / X1348A00 | CS1x IC block diagram labels 1=NC, 2=IN, 3=VSS, 5=OUT, 6=VDD; single inverter. Parts list contains two instances, IC3 and IC22. | Actual IC22 input/output nets and whether its output participates in IC20 BYTE, ROM CE/OE, address decode, or another path |
| IC9 TC74HC139AF / IC12 SN74HC138 | Device-level decoder package pinouts and output polarities are known. | Which section/output is used, the enable expressions, and whether either decoder selects IC20 or IC21 |

## 3. IC20 organization must be decided from the board, not from capacity

| IC20 pin 33 BYTE | Organization | Data pins | Address pins | SWP00 MD width implication |
|---|---|---|---|---|
| LOW | 4M × 8 byte mode | D0–D7 active; D8–D14 high impedance; pin 31 is A−1 | A−1 + A0–A20 | Eight-bit width directly matches SWP00 MD0–MD7 |
| HIGH | 2M × 16 word mode | D0–D15 active | A0–A20 plus the word organization | A documented byte-lane route/selection must identify which byte reaches MD0–MD7 and how it is chosen; a single connected byte lane is possible but must be proven |

The 8-bit data-width match makes byte mode the simpler interface hypothesis. It does **not** prove that IC20 pin 33 is strapped LOW on the fitted DM revision. Conversely, the schematic labels `WD0–WD15` are not sufficient proof that IC20 operates in word mode or that two output lanes are connected to SWP00.

## 4. WAVE ROW names are not yet a netlist

The DM circuit sheet visibly labels local memory buses `WA0–WA22` and `WD0–WD15`. These are retained as schematic net names. Do not automatically equate:

- `WA0–WA22` with `MA0–MA22` in the same order;
- `WD0–WD15` with `MD0–MD7`;
- IC20/IC21 package signal names with board trace destinations;
- physical ROM size with a SWP00 bus base address.

The local address label count (23) differs from SWP00's 24 MA outputs; the local data label count (16) differs from SWP00's 8 MD inputs. Those mismatches are evidence that a pin-to-net reconciliation is needed, not enough evidence to invent a lane arrangement.

## 5. CE/OE and IC22 trace status

| Endpoint | Device pin/terminal | Board destination | Status |
|---|---:|---|---|
| IC20 BYTE | 33 | Unknown | Component function known; board strap unmeasured |
| IC20 CE | 12, active-low per Macronix datasheet | Unknown | Component pin known; no traced DM net |
| IC20 OE | 14, active-low per Macronix datasheet | Unknown | Component pin known; no traced DM net |
| IC21 CE | 22 in the CS1x schematic symbol | Unknown | Symbol terminal known; exact physical pin geometry and net unknown |
| IC21 OE | 24 in the CS1x schematic symbol | Unknown | Symbol terminal known; exact physical pin geometry and net unknown |
| IC22 IN | 2 in CS1x IC block diagram | Unknown | Component terminal known; net unknown |
| IC22 OUT | 5 in CS1x IC block diagram | Unknown | Component terminal known; net unknown |

IC22 is shown adjacent to the WAVE ROW block and is one of two SC7SU04FEL devices listed in the BOM. Neither fact identifies its logic function in that path. IC9 and IC12 must likewise remain unassigned to ROM chip selects until the actual output-to-pin route is traced.

## 6. What is now encoded in the project

- `include/cs1x/swp00_wave_memory_bus_pinout.hpp`: SWP00 MA/MD package pins.
- `include/cs1x/cs1x_wave_rom_pinout.hpp`: IC20 package-level modes plus explicit SWP00 width constraint; board BYTE strap remains unverified.
- `include/cs1x/cs1x_ic21_pinout_candidate.hpp`: IC21 CS1x schematic-terminal map, separate from the related-device comparison pinout.
- `include/cs1x/cs1x_ic22_pinout.hpp`: CS1x IC22 terminal numbering, with package geometry and board wiring unverified.
- `include/cs1x/cs1x_board_decoder.hpp`: IC9/IC12 device pinouts and logic functions, without assigning output nets.
- `docs/CS1X_DM_WAVE_ROM_PIN_TRACE_WORKSHEET.md`: blank pin-to-net, CE/OE and address-window measurement tables.

These records do not populate the production `Swp00WaveBusMap`. The Wave ROM windows remain evidence-gated and the IC21 image remains `NO_DUMP`.

## 6.1 WAVE ROW local label inventory from the DM drawing

The original whole-sheet screenshot and the Manualzz text extraction around the WAVE ROW area (CS1x Service Manual, printed p.62 / PDF page 52) expose the local label groups:

- Address-label sequence: `WA0` through `WA22` — 23 distinct names.
- Data-label sequence: `WD0` through `WD15` — 16 distinct names.
- The same WAVE ROW area contains the IC20 32M WAVE1 ROM symbol, IC21 4M WAVE2 ROM symbol, and an inverter symbol identified in the manual's BOM as the SC7SU04FEL family (IC22; IC3 is the second instance).

Those local label groups are now recorded, without endpoint assignments, in `include/cs1x/cs1x_wave_row_net_labels.hpp`; `tests/cs1x_wave_row_net_labels_test.cpp` asserts the inventory sizes and keeps all endpoint-verification flags false. This is deliberately a label register, not an inferred netlist.

Count comparison:

| Group | Count | Status |
|---|---:|---|
| DM WAVE ROW address labels WA0–WA22 | 23 | Labels observed in schematic; destination of each label still open |
| SWP00 waveform address pins MA0–MA23 | 24 | Package pin names/numbers verified from LSI pin table |
| DM WAVE ROW data labels WD0–WD15 | 16 | Labels observed in schematic; destination of each label still open |
| SWP00 waveform data pins MD0–MD7 | 8 | Package pin names/numbers verified from LSI pin table |

The mismatches (23 vs 24 and 16 vs 8) are unresolved evidence. They do not prove a missing MA bit, a 16-bit path to SWP00, a two-bank arrangement, a mux, or a byte-lane route. Keep all such interpretations out of production code until the line paths or board measurements settle them.

## 6.2 Physical-board photo leads and limitations

Two public photo references are useful for identifying the actual DM board, but neither currently exposes the full Wave ROM area at a resolution sufficient for pin-to-net transcription:

- [Audio Destrukt CS1x teardown](https://audiodestrukt.wordpress.com/2012/05/19/yamaha-cs1x-teardown-and-repair/) (2012) says the author took several high-resolution main-logic-board photos after removing the logic board. The current web-extracted page text confirms the photos are present, but the image files themselves were not exposed by the page parser in this pass. Treat the photo set as an acquisition lead, not as reviewed pin-level evidence.
- [Reverb XR669 DM donor-board listing](https://reverb.com/en-fr/item/78987049-yamaha-cs1x-original-main-board-full-working-part-xr669-dm-eprom-bios-xr72500) exposes six photographs. The full-board image visibly shows silkscreen `XR669`, `A0272`, `DM`, and `YAMAHA`; the central metal shield covers a substantial portion of the board. Reverse-side images show tracks and solder pads but do not provide reliable visual continuity from IC18/IC20/IC21/IC22 pins to named nets. This confirms one physical XR669 DM board-marking example; it does not resolve the service-manual XR669B0 vs XR669C0 suffix discrepancy or prove the user's board revision.

Before promoting a pin-to-net row from either photo source, save the original-resolution image, record its URL and scale, identify the exact DM revision, and trace both ends of the visible copper route. An unshielded top-side photo plus reverse-side photo is preferable; continuity measurement remains stronger than visual tracing when vias or inner-layer routes are involved.

Source for the screenshot/OCR evidence: Yamaha CS1x Service Manual, DM Circuit Diagram 1/2, printed p.62 / PDF page 52: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=52 ; text extraction around WAVE ROW: https://manualzz.com/doc/24225828/yamaha-cs1x-control-synthesizer-service-manual

## 6.3 Independent QY700 comparator for the common Wave1 path

The QY700 Service Manual provides a useful, separate reference design for the common Wave1/SWP00 components:

- QY700 DM board revision: XR922B0.
- SWP00: IC30, TC170C120SF-003 — the same SWP00 marking as CS1x IC18.
- Single WAVE ROM: IC32, MX23C3210MC-12, Yamaha XR709A00 — the same component marking and Yamaha part number as CS1x IC20.
- QY700's parts list has no separate CS1x-like 4-Mbit IC21/WAVE2 part.
- QY700's SWP00 LSI pin table independently shows the same 24-bit MA0–MA23 outputs and 8-bit MD0–MD7 inputs.

QY700's schematic calls the 32-Mbit device `ROM-32M (8/16)`. This indicates the supported organization options but does not expose the fitted BYTE strap in the retrieved text. Consequently it does not prove the CS1x IC20 BYTE level either.

This makes QY700 a useful corroboration for the **component-level Wave1 interface**, not a donor for physical CS1x net mapping. Its H8 host, board revision, decoder and ROM inventory are different. Do not copy QY700's CPU address window, CE/OE equations, IC10 inverter role, or board routes into CS1x. It cannot supply or authenticate the missing CS1x IC21 image.

The project now records this as an evidence-gated comparator in `include/cs1x/cs1x_wave1_qy700_comparison.hpp`; the `cs1x_wave1_qy700_comparison_test` CTest target enforces the non-transfer rules. Full details: [CS1x/QY700 Wave1 cross-reference](CS1X_QY700_WAVE1_CROSS_REFERENCE.md).

Sources: QY700 Service Manual, DM schematic/parts list and SWP00 LSI table, printed p.76 / PDF p.75: https://medias.audiofanzine.com/files/qy700-service-manual-481770.pdf#page=75 ; CS1x Service Manual, DM schematic, printed p.62 / PDF p.52: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=52.

## 7. Evidence required to close this trace

1. A perpendicular, sharp, revision-identified photo of both DM PCB sides with IC20, IC21, IC22 and IC18 pin-1 marks visible.
2. Power-off continuity results from SWP00 MA pins to IC20/IC21 address pins and from ROM data pins to SWP00 MD pins (or intervening resistor/buffer networks).
3. Logic-level capture of IC20 BYTE, IC20/IC21 CE/OE, IC22 IN/OUT and the suspected select lines during sample reads.
4. A measured or firmware-derived H8 mode, P8DDR CS2 enable and ABWCR Area-2 width before using the SWP00 host read port.
5. Only after the Wave1 probe matches the known reference: two repeatable IC21 readbacks with matching SHA-256 and source-board provenance.

Until these exist, do not hard-code `IC21 = 0x400000`, a BYTE strap, IC22 role, or a decoder equation as a production fact.

## Sources

- Yamaha CS1x Service Manual, LSI pin description, IC block diagram, DM Circuit Diagram 1/2, parts list: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf
- Yamaha CS1x Service Manual, DM Circuit Diagram 1/2, page 52 rendering: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=52
- Macronix MX23C3210 32M-bit mask ROM datasheet: https://www.alldatasheet.com/datasheet-pdf/pdf/74423/MCNIX/MX23C3210MC-12.html
