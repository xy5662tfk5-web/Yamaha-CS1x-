# CS1x Wave ROM board-trace ledger

Last updated: 2026-12-07

## Purpose and evidence policy

This ledger separates **component-level facts** (a device's package pinout and electrical function) from **board-level facts** (which PCB net reaches that pin, which decoder output drives chip select, and which SWP00 address window results). A correct IC datasheet pinout is not evidence of the board net connected to that pin.

Only add a board connection to the production SWP00 map after it is supported by a legible schematic net trace or a continuity/logic measurement tied to an identified DM-board revision. Do not infer a production bus window from ROM capacities or from a visually plausible line in the low-resolution schematic scan.

## Direct CS1x primary-source pin table and DM sheet

The June 1996 CS1x Service Manual gives a direct package-pin table for the installed TC170C120SF / XQ036A00 SWP00 and a separate DM circuit sheet showing the two installed Wave ROM devices. These are stronger evidence than cross-model analogies.

### SWP00 package-pin table (printed page 17)

| SWP00 signal | ASIC pin numbers | Direction at SWP00 |
|---|---|---|
| MD0 | 49 | Input |
| MD1–MD7 | 51–57 | Input |
| MA0–MA6 | 59–65 | Output |
| MA7–MA12 | 67–72 | Output |
| MA13–MA18 | 74–79 | Output |
| MA19–MA23 | 81–85 | Output |

The table also places VSS on pins 50, 66 and 80, and VDD on pins 58 and 73. The CPU-side control pins are CSN pin 23, WRN pin 24 and RDN pin 25; these are SWP00 host-interface controls and must not be mistaken for the external Wave ROM CE/OE pins. The package table confirms the ASIC endpoint pins, not the destination ROM pins or PCB net names.

### DM circuit diagram (printed page 62)

The full-page DM circuit sheet visually identifies the SWP00 block and two distinct waveform memory blocks, IC20 (WAVE ROM 1) and IC21 (WAVE ROM 2), on the sound-memory portion of the same circuit. It also shows decoder blocks IC9 and IC12 in the DM logic and a separate inverter block in the surrounding logic. The sheet is the direct source for the IC20/IC21 reference designators; the component list separately identifies their parts and capacities.

The sheet image at the available resolution is sufficient to establish the two-ROM topology and device placement, but not sufficient for a reliable pin-to-net transcription of every IC20/IC21 address pin, data pin, CE or OE. The trace ledger therefore does not yet assign a specific MA bit, MD bit or decoder output to a physical ROM pin. No IC20/IC21 chip-select equation or base-address boundary is promoted to production metadata from this image alone.

Primary source:
- Yamaha CS1x Service Manual, SWP00 LSI pin description, printed page 17 / PDF page 15: https://medias.audiofanzine.com/files/yamaha-cs1x-service-manual-477994.pdf#page=15
- Yamaha CS1x Service Manual, Circuit Diagram 1/2 (DM), printed page 62 / PDF page 52: https://medias.audiofanzine.com/files/yamaha-cs1x-service-manual-477994.pdf#page=52
- Yamaha CS1x Service Manual, Parts List, printed page 63 / PDF page 53: https://medias.audiofanzine.com/files/yamaha-cs1x-service-manual-477994.pdf#page=53

## Evidence status

| Device / signal group | Established | Still open | Code representation |
|---|---|---|---|
| SWP00 MA0–MA23 | Exact SWP00 package pin and bus-bit assignments from the CS1x Service Manual LSI pin table; MA is the waveform address output | Which MA bit reaches each IC20/IC21 address input; address transforms; chip-select boundary | `swp00_wave_memory_bus_pinout.hpp` and `swp00_wave_memory_bus_pinout_test.cpp` |
| SWP00 MD0–MD7 | Exact SWP00 package pin and bus-bit assignments from the same LSI pin table; MD is the waveform data input | Which ROM D pin reaches each MD bit; any intermediate buffering or lane transformation | Same SWP00 package-pin table and test |
| IC20 / MX23C3210MC-12 | Service-manual identity/capacity; exact 44-pin SOP component-datasheet pinout; Byte Mode has D0–D7 and logical address pins A-1, A0–A20 | DM-board pin-to-net trace; physical BYTE strap level; CE/OE control nets; exact MA-to-address mapping | `cs1x_wave_rom_pinout.hpp`; `exactComponentPinoutVerified=true`, `boardNetConnectionsVerified=false`, `byteModeBoardStrapVerified=false` |
| IC21 / MSM534021B | Service-manual identity and 524,288 × 8 / 5 V / TTL / async organization; the CS1x DM schematic prints the numbered 32-terminal signal map (A0–A18, D0–D7, CE, OE, VCC, VSS) | Actual fitted package outline/lead geometry and pin-1 orientation; PCB net from each IC21 terminal through the Wave Row circuitry to WA/WD/SWP00; CE/OE polarity and select source | `cs1x_ic21_pinout_candidate.hpp` stores the CS1x schematic terminal map separately from the MSM534001E comparison datasheet; `targetPackagePinCount=0`, `boardNetConnectionsVerified=false` |
| IC22 / SC7SU04FEL | CS1x/S80 schematic symbols label 1=NC, 2=IN, 3=VSS, 5=OUT, 6=VDD; highest numbered symbol terminal is 6 | Pin 4 function, actual physical package pin count/outline, pin-1 orientation on the fitted board, and every IC22 pin-to-net destination | `cs1x_ic22_pinout.hpp` records schematic terminal numbers only; `packagePinCount=0` (unknown), `pin4FunctionKnown=false`, `packageGeometryVerified=false`, `boardNetConnectionsVerified=false` |
| IC23 / NJM78L05UA | DM parts list identifies IC23 / XJ598A00 as a +5-V regulator; it is not the nearby IC22 inverter | Regulator input/output/ground rail tracing is not part of the Wave ROM address/data map; do not confuse IC23 with the inverter group IC3/IC22 | DM parts list; board-net tracing not relevant to SWP00 Wave ROM selection |
| IC9 / TC74HC139AF-TP1 | DM parts list assigns IC9 and confirms device family; standard dual 2-to-4 package section pins are represented | Which section is used; input and active-low enable nets; selected output(s); ROM CE/OE destination | `cs1x_board_decoder.hpp`; `boardNetAssignmentsVerified=false` |
| IC12 / SN74HC138NSR | DM parts list assigns IC12 and confirms device family; standard 3-to-8 package pins are represented | Select/enable nets and whether any output controls IC20/IC21 or related decode | `cs1x_board_decoder.hpp`; `boardNetAssignmentsVerified=false` |

## SWP00 package-pin reference

The exact ASIC pins recorded from the service-manual LSI pin table are:

| Bus | Logical bits | SWP00 package pins |
|---|---|---|
| MD input | MD0–MD7 | 49, 51, 52, 53, 54, 55, 56, 57 |
| MA output | MA0–MA6 | 59, 60, 61, 62, 63, 64, 65 |
| MA output | MA7–MA12 | 67, 68, 69, 70, 71, 72 |
| MA output | MA13–MA18 | 74, 75, 76, 77, 78, 79 |
| MA output | MA19–MA23 | 81, 82, 83, 84, 85 |

These pin numbers are **not** a netlist to the ROM packages.

## Decoder placement caveat from the DM circuit sheet

The full DM circuit sheet (printed page 62 / PDF page index 51) draws the IC9 decoder in the upper control/shift-register region and IC12 in the central H8/SRAM address-logic region. The SWP00 and IC20/IC21 Wave ROM pair are in the lower sound-memory region. This visual placement is useful for locating each device, but it does **not** prove that either IC9 or IC12 drives the physical IC20/IC21 CE or OE pin. Their decoder truth tables and component identities are confirmed; their actual role in the Wave ROM selection path is still unverified.

The trace worksheet therefore treats IC9 and IC12 as candidate logic to inspect, not as established ROM chip-select sources. Trace each ROM control pin backward from the physical pin to the actual net before assigning a decoder output or Boolean condition. Also inspect any inverter/buffer or direct SWP00 MA-bit decode path in the lower sound-memory section.

## Independent SWP00 package-pin corroboration: Yamaha QY700

The QY700 Service Manual's LSI pin-description table independently lists the same TC170C120SF-003 / XQ036A00 SWP00 package and repeats the CS1x waveform-bus pin assignments:

| Signal group | QY700 SWP00 package pins |
|---|---|
| MD0–MD7 inputs | 49, 51, 52, 53, 54, 55, 56, 57 |
| MA0–MA6 outputs | 59, 60, 61, 62, 63, 64, 65 |
| MA7–MA12 outputs | 67, 68, 69, 70, 71, 72 |
| MA13–MA18 outputs | 74, 75, 76, 77, 78, 79 |
| MA19–MA23 outputs | 81, 82, 83, 84, 85 |

This independently corroborates the **ASIC package pin table** already transcribed from the CS1x Service Manual. It is not a board netlist: the QY700 sheet has IC30 SWP00 and IC32 MX23C3210MC-12 / XR709A00 32-Mbit Wave ROM, but the available indexed circuit-diagram text is not sufficient to transcribe each MA/MD line or the IC32 CE/OE path. No QY700 IC32 net is therefore assigned to a CS1x IC20 or IC21 endpoint.

The QY700 parts inventory separately names IC14 TC74AC139F decoder and IC20 TC14L010A gate array. Those identities are useful when examining the original DM schematic, but no output of either device is attributed to the Wave ROM select without a legible pin-to-net trace.

**Evidence effect:** QY700 strengthens confidence in the 24-bit MA / 8-bit MD package-pin reference, and confirms that the same SWP00 package family was paired with the exact CS1x IC20 ROM part. It does not resolve the CS1x board's address decoding, IC21 wiring, or memory windows.

**QY700 host-side decode signals worth checking on the schematic:** the QY700 IC20 TC14L010A gate-array pin table lists active-low outputs `/SROM` (pin 44), `/DROM` (45), `/PROM1–/PROM4` (46–49), `/SRAM` (50), `/SWP1` (52) and `/SWP2` (53). This identifies concrete signal names and package pins for that QY700 gate array. It does **not** establish which output, if any, is connected to the Wave ROM IC32 CE/OE; do not equate `/DROM` or `/SROM` with the Wave ROM select without tracing the printed DM schematic. The gate-array pin table is a QY700-only reference and is not transferable to the CS1x IC9/IC12 decoder design.

Sources:
- Yamaha QY700 Service Manual, SWP00 LSI pin description, printed page 19: https://medias.audiofanzine.com/files/qy700-service-manual-481770.pdf#page=19
- Yamaha QY700 Service Manual, DM circuit diagram 1/2, printed page 76: https://medias.audiofanzine.com/files/qy700-service-manual-481770.pdf#page=75
- Yamaha QY700 Service Manual, DM parts list identifying IC30 SWP00 / IC32 XR709A00 / IC14 decoder: https://medias.audiofanzine.com/files/qy700-service-manual-481770.pdf#page=83

## Cross-model schematic evidence: PSR-520 / PSR-620

The Yamaha PSR-520/PSR-620 Service Manual confirms a second real SWP00 memory configuration for comparison:

- Both use IC201 TC170C120SF-003 / XQ036A00 SWP00.
- PSR-520 has one 16-Mbit KM23C16000B Wave ROM at IC203.
- PSR-620 has IC203 and a second 16-Mbit KM23C16000B at IC204; the parts list explicitly marks IC204 PSR-620-only.
- The manual's SWP00 LSI table uses the same MA0–MA23 / MD0–MD7 waveform bus and package pin numbers used in this ledger's CS1x bus table.
- The PSR-620 DM circuit sheet (KEC-12385-2/4, sheets 38–40) places the two ROMs beside the SWP00 in the Tone Generator section.

This is a genuine **two-ROM SWP00 board-level comparison**, and it demonstrates that a second physical ROM is a normal supported board topology. However, the PSR-620's ROMs are both 16-Mbit KM23C16000B parts, not the CS1x's 32-Mbit IC20 and 4-Mbit IC21. The scan is not sufficiently legible to transcribe IC203/IC204 CE/OE and every address net confidently. Although the parts list identifies IC002 as a TC74AC139P/TC74HC139P decoder and IC205 as an SN74HC04N inverter, their relationship to the Wave ROM selects is unverified.

**Ledger impact:** this comparison increases confidence in the feasibility of a two-ROM SWP00 configuration, but does not resolve any CS1x MA-to-IC20/IC21-address, MD-to-data, or decoder-to-CE/OE connection. No CS1x production window or decoder assignment changes as a result.

Sources:
- Yamaha PSR-520/PSR-620 Service Manual, SWP00 pin description: https://www.manuels.solutions/files/PSR520.pdf#page=12
- Yamaha PSR-520/PSR-620 Service Manual, DM circuit diagram 1/2, sheets 38–40: https://www.manuels.solutions/files/PSR520.pdf#page=46
- Yamaha PSR-520/PSR-620 Service Manual, PSR-620 parts list: https://www.manuels.solutions/files/PSR520.pdf#page=45
- Samsung Memory ICs Function Guide, page 143: KM23C16000B(G) organization and 42-DIP/44-SOP family package options: https://manuals.plus/m/574956dcc799c70a1a95a3224c8abf2814e3a74354998432e2fc2e93115ea0bb.pdf#page=134

## ROM control-pin polarity at component level

These are device-level facts, not DM-board net assignments:

- IC20 MX23C3210MC-12: CE is package pin 12 and active LOW; OE is package pin 14 and active LOW; BYTE is pin 33 and LOW selects the 4M × 8 byte organization. In this mode D15/A-1 is the least-significant address input, then A0–A20. The DM-board net feeding BYTE and the actual CE/OE source nets remain unverified.
- IC21 MSM534021B: the Yamaha parts list identifies the exact target marking, and an exact-marking OKI indexed datasheet excerpt describes 524,288 × 8 organization, a single 5.0-V supply, TTL compatibility and asynchronous I/O requiring no external clock. The CS1x DM circuit sheet (printed p.62 / PDF p.52) also shows IC21 as a 32-terminal schematic symbol and prints the numbered signal assignments: pin 1 NC; 2 A16; 3 A15; 4 A12; 5 A7; 6 A6; 7 A5; 8 A4; 9 A3; 10 A2; 11 A1; 12 A0; 13 D0; 14 D1; 15 D2; 16 VSS; 17 D3; 18 D4; 19 D5; 20 D6; 21 D7; 22 CE; 23 A10; 24 OE; 25 A11; 26 A9; 27 A8; 28 A13; 29 A14; 30 A17; 31 A18; 32 VCC. This advances the exact CS1x schematic-terminal map; it does not establish the fitted package outline/lead geometry or prove active polarity of CE/OE. The OKI 1990/1991 Memory Data Book separately lists the related-but-distinct MSM534001A as a 512K × 8, 32-pin, +5-V mask ROM; the related MSM534001E 32-pin datasheet has a similar terminal table and active-low CE/OE at pins 22/24, but remains comparison-only and is not the evidence source for this CS1x map. Keep targetPackagePinCount=0 until the actual fitted IC21 package is photographed or supported by the exact-target package drawing. Board net mapping from each terminal to WA/WD/SWP00 and CE/OE select logic remains open.
- IC9 TC74HC139 outputs and IC12 SN74HC138 outputs are active LOW by device function. Their truth tables are encoded and tested, but the used section/output, enable nets and destination pins on the DM board remain untraced.

The production schematic map therefore still cannot calculate IC20/IC21 selection just from the decoder truth tables. A board net must be traced from the physical CE/OE pins back to the relevant decoder output and enable path.

## Fillable DM pin-to-net worksheet

The complete endpoint and measurement form is now maintained separately in [CS1x DM Wave ROM pin-to-net trace worksheet](CS1X_DM_WAVE_ROM_PIN_TRACE_WORKSHEET.md). It lists all 24 SWP00 MA pins and 8 MD pins, the verified IC20 pins and BYTE mode, the IC21 logical 19×8 organization with unresolved physical pins, plus IC9/IC12 package endpoints and blank fields for actual DM net names, CE/OE paths and bus windows.

Use the worksheet against a specifically identified DM board revision. Do not fill a row from a related-part pinout or a visual schematic crossing alone.

## Required trace work

### DM-board identity and visual evidence

- [ ] Record the exact DM board assembly/revision and the fitted markings/orientation of IC18 (SWP00), IC20, IC21, IC9 and IC12.
- [ ] Obtain a high-resolution DM schematic scan or sharply focused, perpendicular photographs of both PCB sides around these components. The currently indexed low-resolution scan identifies the devices but is not legible enough to resolve every fine signal trace.
- [ ] Record connector/component pin-1 orientation and the package type before applying package pin numbers.

### IC20 / Wave ROM 1

- [ ] Trace SWP00 MA bits to IC20 A-1 and A0–A20 package pins, recording every intervening gate/resistor/buffer.
- [ ] Trace SWP00 MD0–MD7 to IC20 D0–D7.
- [ ] Confirm the measured/static level of BYTE (IC20 pin 33) and that it selects the documented 4M × 8 Byte Mode.
- [ ] Trace IC20 CE (pin 12) and OE (pin 14) back through the decode/enable logic.
- [ ] Record whether any MA bits serve as chip-window decode inputs rather than IC20 address bits.

### IC21 / Wave ROM 2

- [ ] Verify the physical IC21 package type/orientation and obtain an exact MSM534021B pin diagram, or establish the package pin functions by continuity and safe electrical inspection.
- [ ] Trace its 19 logical address inputs and D0–D7 data outputs to named board nets and SWP00 MA/MD bits.
- [ ] Trace CE/OE through the actual decoder/enable logic.
- [ ] Do not substitute the MSM534001E related-part drawing as the MSM534021B pinout.

### Decoder logic and address windows

- [ ] Trace IC9 section 1 and section 2: /G, A/B select, Y0–Y3 outputs, and destinations.
- [ ] Trace IC12: G1, /G2A, /G2B, A/B/C select, Y0–Y7 outputs, and destinations.
- [ ] Establish the actual Boolean conditions for IC20/IC21 CE/OE, including any upstream H8/SWP00 control.
- [ ] Derive the SWP00 bus windows and any address-bit permutation/translation from the traced circuit; validate against independent ROM reads or bus captures.
- [ ] Only then add `SchematicVerified` Wave ROM windows to the production runtime map.

## Explicit non-assumptions

The physical capacities (4 MiB + 512 KiB) do not prove that Wave ROM 1 occupies `0x000000–0x3FFFFF` and Wave ROM 2 occupies `0x400000–0x47FFFF`. That contiguous arrangement exists in the repository only as a `Hypothesis` test fixture. The normal runtime loader rejects hypothesis-only windows.

Likewise, the 24-bit MA bus being wider than IC20's 22 logical Byte-Mode address inputs does not identify the two spare/decode lines. The IC9/IC12 package truth tables do not identify which decoder outputs connect to the ROM selects. No production SWP00 address window or per-bit MA/MD-to-ROM mapping is currently claimed.

## Sources

- Yamaha CS1x Service Manual (June 1996): SWP00 LSI pin description, printed page 17; DM circuit diagram, printed page 62 (PDF page 52); DM component list, printed page 63.
- Exact-marking OKI MSM534021B indexed datasheet excerpt (5.0 V, TTL-compatible, 524,288 × 8 asynchronous mask ROM): https://www.datasheetarchive.com/?q=0d210
- OKI 1990/1991 Memory Data Book, printed page 463: related MSM534001A organization/package summary (not the MSM534021B): https://deramp.com/downloads/mfe_archive/050-Component%20Specifications/OKI/1990_OKI_Memory_Data_Book.pdf
- Related OKI MSM534001E datasheet and its 32-pin pin drawing (comparison only): https://www.alldatasheet.com/datasheet-pdf/pdf/11207/OKI/MSM534001E.html
- OKI Datasheet CD-ROM, version 1.23 (July 1999), pp. 66–67, 4-Mbit OTP and Mask ROM tables: https://en.wikichip.org/w/images/3/3e/OKI_Datasheet_%28July%2C_1999%29.pdf#page=66. The 32-pin entries for MSM534001E/MSM534031E are comparison-family evidence only; MSM534021B is not listed.
- Macronix MX23C3210 datasheet: exact IC20 44-pin SOP pinout and Byte Mode description: https://www.mxic.com.tw/Lists/Datasheet/Attachments/8195/MX23C3210%2C%205V%2C%2032Mb%2C%20v3.5.pdf
- Repository evidence headers: `include/cs1x/swp00_wave_memory_bus_pinout.hpp`, `include/cs1x/cs1x_wave_rom_pinout.hpp`, `include/cs1x/cs1x_ic21_pinout_candidate.hpp`, `include/cs1x/cs1x_board_decoder.hpp`.


## Higher-resolution DM schematic review — 2026-12-07

A clearer scan of the Yamaha CS1x Service Manual is available at:

- https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf
- Circuit diagram 1/2 (DM), printed page 62, PDF page 52.
- The page was visually rechecked at full-page resolution on 2026-12-07; the extracted text is cross-checked against the same page's OCR content.

This scan sharpens the component-location evidence in the lower sound-memory area:

- The two waveform devices are grouped in the WAVE ROW region: IC20 (32-Mbit Wave ROM 1) and IC21 (4-Mbit Wave ROM 2).
- IC22 is explicitly drawn in the adjacent Inverter block and the DM parts list identifies it as SC7SU04F / Yamaha X1348A00. This is the local logic device to trace next for any inverted waveform-memory address/control signals.
- The drawing labels the local waveform-memory buses WA0–WA22 and WD0–WD15.
- The SWP00 LSI table separately identifies the ASIC's external waveform interface as MA0–MA23 outputs and MD0–MD7 inputs.

The different signal names and widths are an important constraint. This evidence does not justify treating WA0–WA22 as a direct one-to-one alias for MA0–MA22, or WD0–WD15 as a direct alias for MD0–MD7. The schematic region must be traced end-to-end, including any resistor arrays, bus-lane wiring, chip organization and IC22 inversion, before the software address model is changed. In particular, the 16 labelled WD lines must not be silently collapsed into an 8-bit data bus.

The same clearer drawing also helps separate the nearby logic blocks:

- IC9 is in the upper control/shift-register decoder region.
- IC12 is in the central CPU/control decoder region.
- Neither decoder is drawn in the local WAVE ROW block; their participation in IC20/IC21 CE/OE selection remains unproven.
- IC22 is physically adjacent to the Wave ROM block, but the exact IC22 input/output pin-to-net functions and destinations are still not transcribed.

### Revised trace priority

1. Trace IC22 input/output pins to the labelled WA/WD nets and identify which, if any, signals are inverted.
2. Follow every WA bus segment from the Wave ROM pins toward the SWP00/board interface, recording the actual labels and any address permutation.
3. Follow WD0–WD15 independently; identify which ROM data pins drive each lane and how those lanes reach the sound ASIC.
4. Trace IC20 and IC21 CE/OE from the physical ROM pins backward; only then determine whether IC9, IC12, IC22 or another gate participates.
5. Reconcile the physical circuit with the SWP00 package table (MA0–MA23 / MD0–MD7) and MAME's SWP00 access model. Do not adjust the software WaveBus map until the lane and address relationships are supported.

Evidence effect: this is a higher-quality view of the original schematic and it narrows the local logic candidate from generic decoder guesses to the actual IC22 inverter plus explicit WA/WD bus labels. It does not yet provide a complete, unambiguous pin-to-net trace, so no production Wave ROM window, address permutation or chip-select equation is added.

Source:
- Yamaha CS1x Service Manual, Circuit Diagram 1/2 (DM), printed p.62 / PDF p.52: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=52


## IC22 component pin numbering corrected from the CS1x manual — 2026-12-14

The CS1x Service Manual's own IC Block Diagram, printed p.18 / PDF page 16, is the controlling source for IC22. It identifies SC7SU04FEL (X1348A00) as a single inverter and labels the following numbered terminals:

| IC22 pin | Signal | Role |
|---:|---|---|
| 1 | NC | No connect |
| 2 | IN | Logic input |
| 3 | VSS | Ground |
| 4 | **Not identified in the CS1x diagram** | Unresolved |
| 5 | OUT | Inverted logic output |
| 6 | VDD | Positive supply |

The CS1x and S80 service-manual symbols use terminal numbers up to 6 and label pins 1, 2, 3, 5 and 6. Pin 4 is not labelled and remains unresolved. These are schematic terminal references, not a physical package drawing. Other Yamaha service manuals show a five-pin diagram for the same text marking but with a different assignment (OUT=4, VDD=5). That difference means the text marking alone is insufficient to infer the fitted physical package. The implementation therefore preserves the CS1x schematic numbering while retaining `packagePinCount=0` (unknown), `packageGeometryVerified=false` and `boardNetConnectionsVerified=false`.

The source establishes component terminals only. It does not connect IC22 pin 2 or pin 5 to any WAVE ROW label, ROM CE/OE, or SWP00 MA/MD signal. `cs1x_ic22_pinout.hpp` and its test use the CS1x numbering and keep `packageGeometryVerified=false` and `boardNetConnectionsVerified=false`; the schematic's highest terminal number does not establish the exact fitted package pin count/outline or any board net.

Sources:
- Yamaha CS1x Service Manual, IC Block Diagram, printed p.18 / PDF page 16: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=16
- Yamaha S80 Service Manual, IC Block Diagram, printed p.19, same SC7SU04FEL (XI348A00), same numbered NC/IN/VSS/OUT/VDD terminals 1/2/3/5/6: https://dannychesnut.com/Music/Yamaha/S80/S80ServiceManual/S80MAIN_E.pdf#page=19
- Yamaha CS1x Service Manual, DM parts list/circuit sheet identifying IC3,22 as SC7SU04FEL (X1348A00), inverter: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=53
- Yamaha CLP-120 Service Manual, printed p.22, five-pin drawing for the same marking; comparison-only, not used for the CS1x pin numbering: https://www.lost-manuals.com/pdf/yamaha--clavinova-clp-120--service--ID14940.pdf#page=22

Next trace action: establish IC22's actual package outline and pin-1 orientation on the specific DM board revision, then trace pin 2 and pin 5 to board nets. Do not assign a function to pin 4, infer the fitted package outline, or map a WA/WD/CE/OE net without board evidence.


## IC22 CS1x-specific terminal-numbering check — 2026-12-14

The CS1x Service Manual IC Block Diagram (printed p.18 / PDF p.16) depicts five connected signal terminals numbered **1=NC, 2=IN, 3=VSS, 5=OUT and 6=VDD**. In particular, the CS1x inverter output is terminal 5 and its supply is terminal 6; terminal number 4 is not shown or assigned. The Yamaha S80 manual independently repeats the same SC7SU04FEL (XI348A00) numbering. Treat this model-specific CS1x terminal map as controlling evidence. It is five displayed signal endpoints with a highest label of 6, not evidence that six pins are all connected.

The package outline, physical lead count, presence/absence of a physical pad corresponding to terminal 4, fitted IC22 orientation and PCB destinations still require confirmation on an actual identified DM board. Therefore `packagePinCount=0` (unknown), `pin4FunctionKnown=false`, `packageGeometryVerified=false` and `boardNetConnectionsVerified=false` remain deliberate. The production pin-function mapping remains OUT=5 / VDD=6.

Other Yamaha products (including CLP-120, MU100 and P-80) show a different 1–5 terminal drawing for SC7SU04FEL, with OUT=4 and VDD=5. These cross-model drawings demonstrate that other product documentation uses a different package/terminal convention; they do **not** override the CS1x manual. Do not copy their 1–5 mapping into the CS1x implementation.

Sources:
- Yamaha CS1x Service Manual, printed p.18 / PDF p.16: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=16
- Yamaha S80 Service Manual, printed p.19: https://dannychesnut.com/Music/Yamaha/S80/S80ServiceManual/S80MAIN_E.pdf#page=19
- CLP-120 five-pin comparison-only diagram: https://www.lost-manuals.com/pdf/yamaha--clavinova-clp-120--service--ID14940.pdf#page=22


## IC22 versus IC23 component identity correction — 2026-12-14

The DM circuit-board component list explicitly groups **IC3 and IC22** as SC7SU04FEL (Yamaha X1348A00) single inverters. The same list separately identifies **IC23** as NJM78L05UA (Yamaha XJ598A00), +5-V regulator. Therefore the regulator is not IC22; it is IC23. This resolves a contradictory sentence that had appeared in the Wave ROM inventory and SWP00 map notes, and those two documents have been corrected.

This correction establishes component identity and the intended next local signal-trace target. It does **not** yet identify which net reaches IC22 pin 2 (IN), where IC22 pin 5 (OUT) goes, or whether that inverter participates in ROM address, data, CE or OE logic. The CS1x schematic's pin labels 1=NC, 2=IN, 3=VSS, 5=OUT and 6=VDD remain component-terminal evidence only; package outline, pin-1 orientation on a particular fitted board, and PCB net destinations remain unresolved.

Primary source: Yamaha CS1x Service Manual, DM circuit-board component list, printed p.63 / PDF page index 52, lines naming IC3,22 as SC7SU04FEL inverter and IC23 as NJM78L05UA regulator:
https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=53

## IC22 cross-model terminal-map comparison — 2026-12-14

The exact CS1x Service Manual IC Block Diagram (printed p.18 / PDF page index 15 in the 61-page copy) shows five connected terminals of SC7SU04FEL / XI348A00 labelled NC=1, IN=2, VSS=3, OUT=5 and VDD=6. The S80 manual reproduces the same CS1x-compatible terminal numbering. This is the controlling mapping for CS1x; it does not establish the complete physical package outline or whether an unlabelled terminal 4 is physically present.

Other Yamaha products show a different 1–5 terminal drawing for a component with the same SC7SU04FEL / XI348A00 marking:
- Yamaha CLP-120 service manual shows NC=1, IN=2, VSS=3, OUT=4, VDD=5.
- Yamaha P-80 service manual shows the same five-terminal assignment.
- Yamaha MU100 service manual shows the same five-terminal assignment.
- Yamaha QY700 IC Block Diagram shows a five-pin SC7SU04FER inverter with Yamaha part number X1348A00 and the same NC=1, IN=2, VSS=3, OUT=4, VDD=5 assignment. The marking suffix is `R` in the indexed text rather than the CS1x `L`, so this remains corroborating package-family evidence, not proof of the fitted CS1x suffix.
- A parts-catalogue record for exact marking SC7SU04FEL identifies Toshiba and SOT-153/SOT-23 package family. SOT-153 is a five-lead package designation.
- Toshiba's current TC7SU04F/TC7SU04FU official documentation is a related-family comparison and shows five-lead packages. It is not used as an exact SC7SU04FEL datasheet.

The CS1x-specific manual mapping (OUT=5, VDD=6) must be retained for this instrument. The alternative OUT=4 / VDD=5 map is a cross-model comparison only and must not be used to renumber CS1x IC22. The remaining physical question is package geometry and how the documented terminal numbers land on the fitted board footprint; that requires a readable photo of the actual IC22 and its pad layout.

Code policy:
- `cs1x_ic22_pinout.hpp` preserves the CS1x schematic-symbol terminal numbers as schematic evidence.
- The same header now records the five-pin mapping (OUT=4, VDD=5) as an explicit comparison candidate.
- `packagePinCount=0` and `fittedBoardPinoutVerified=false` remain deliberate. Runtime bus mapping and IC22 net destinations are unchanged.

Required physical resolution:
1. Read the IC22 top marking on the actual DM board.
2. Photograph the complete package including all leads and pin-1 orientation.
3. Identify the exact package footprint (five pads vs six pads) and board revision.
4. Confirm the actual lead/pad corresponding to the CS1x manual's OUT=5 and VDD=6 terminals; do not substitute the cross-model OUT=4 / VDD=5 map.
5. Trace the identified OUT terminal to the actual DM net before assigning any WA/WD/CE/OE function.

Sources:
- Yamaha CS1x Service Manual, IC Block Diagram, printed p.18 / PDF page index 15: https://medias.audiofanzine.com/files/yamaha-cs1x-service-manual-477994.pdf#page=16
- Yamaha S80 Service Manual, IC Block Diagram, SC7SU04FEL / XI348A00: https://dannychesnut.com/Music/Yamaha/S80/S80ServiceManual/S80MAIN_E.pdf#page=19
- Yamaha CLP-120 Service Manual, SC7SU04FEL / XI348A00 five-pin diagram: https://content.instructables.com/F70/WUSQ/KE1E17WB/F70WUSQKE1E17WB.pdf#page=22
- Yamaha MU100 Service Manual, SC7SU04FEL / XI348A00 five-pin diagram: https://manuals.plus/m/dab011ac8d5f28d157eaf35846c4dc926c165477668be8489313f025327a7e75.pdf#page=15
- Parts catalogue entry for SC7SU04FEL / Toshiba / SOT-153-SOT-23: https://www.jotrin.kr/product/parts/SC7SU04FEL
- Toshiba TC7SU04F/TC7SU04FU related-family official datasheet and package data: https://toshiba.semicon-storage.com/us/semiconductor/product/general-purpose-logic-ics/detail.TC7SU04F.html

## Wave Row resistor-array evidence correction — 2026-12-14

A second review exposes an OCR disagreement. The line-by-line extraction around the SWP00/WAVE ROW pins visibly yields labels that appear to be **RA15 and RA16**, while a separate structured description of the same printed page 62 summarizes the resistor-network group as **RA15–RA19**. The full-sheet screenshot is not sharp enough to read every individual reference designator, so RA17–RA19 cannot currently be either confirmed or ruled out individually. The best current record is: RA15/RA16 directly supported by the line extraction; RA17–RA19 retained as tentative candidates from the structured page description.

There is also an important parts-list discrepancy. The electrical parts list's Resistor Array section groups:
- RA1, RA5, RA6, RA21–RA26 as 10K × 4 (RE047100);
- RA2 and RA14 as 100 Ω × 4 (RE045100);
- RA27–RA30 as 47K × 4 (RE047470).

That list does **not** specify RA15 or RA16. Therefore their schematic labels do not yet establish that these are service-listed resistor arrays, their element count, resistance values, package type, or fitted component identity. Do not assign 10K × 4, 100 Ω × 4 or 47K × 4 to RA15/RA16 by analogy. The Wave Row area also includes C51/C52/C53/C129 and IC22/IC20/IC21, but the exact electrical role of any intermediary part remains dependent on a readable wire trace or physical continuity evidence.

The physical worksheet now lists RA15/RA16 as readable candidates and RA17–RA19 as unconfirmed candidates. For an actual board inspection, record which of these designators are physically present before tracing them. Do not assume all five are populated or that they share a common resistor value/package.

Sources:
- Yamaha CS1x Service Manual, DM circuit diagram, printed p.62 / PDF page 52; searchable extraction near lines 7655–7671 shows RA16 and RA15 labels among the WA/WD and ROM pins: https://manualzz.com/doc/24225828/yamaha-cs1x-control-synthesizer-service-manual
- Yamaha CS1x Service Manual, DM electrical parts list, printed p.60 / PDF page 60; resistor-array groupings RA1,5,6,21–26; RA2,14; RA27–30: https://medias.audiofanzine.com/files/yamaha-cs1x-service-manual-477994.pdf#page=60

## Keep the four DM bus namespaces separate — 2026-12-14

The structured extraction of DM Circuit Diagram 1/2 (printed p.62) exposes several similarly named but distinct bus groups. They must not be merged by name or width alone:

| Schematic area | Labels visible in the DM sheet | Role established by location | What is not yet established |
|---|---|---|---|
| IC15 Main ROM / H8 host area | `A0–A19`, `D0–D15`, `RD`, `OE` | Separate 8-Mbit Main ROM block associated with host CPU | Physical IC15 pin numbering, byte/word organization, exact lane mapping |
| SWP00 host/control interface | `CA0–CA10`, `CD0–CD7`, `RD`, `WR`, `RDN` and related control labels | Control/host-side SWP00 connections shown on the DM sheet | Exact equivalence to any Wave Row signal; do not call these MA/MD |
| SWP00 external Wave memory interface | `MA0–MA23` outputs and `MD0–MD7` inputs from the LSI pin-description table | ASIC package-level waveform address/data interface | Which MA/MD pins reach each physical Wave ROM pin and through which intermediary parts |
| Wave Row local memory section | `WA0–WA22`, `WD0–WD15` | Local bus labels at IC20/IC21 Wave ROM area | Bit-to-bit aliases, lane selection, address permutation, buffering and CE/OE sources |

The DM page extraction separately describes IC15 as an 8-Mbit ROM with `A0–A19` / `D0–D15` / `RD` / `OE`, and IC20/IC21 as the lower WAVE ROW devices with `WA0–WA22` / `WD0–WD15`. These are different blocks. Do not use the Main ROM's CPU-side address or data nets as evidence for the SWP00 Wave ROM map.

Likewise, the presence of both `WD0–WD15` in the local Wave Row and the 8-bit `MD0–MD7` at the SWP00 package interface is an unresolved topology clue, not permission to assume a simple lane mux or a 1:2 mapping. Keep the production bus map blocked until the intervening traces are legible or measured.

Source: Yamaha CS1x Service Manual, DM circuit diagram, printed p.62 / PDF p.52; structured extraction lists the separate IC15 ROM block, SWP00 block, Wave Row block, and their respective signal groups: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=52
