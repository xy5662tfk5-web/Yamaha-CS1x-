# SWP00 wave-bus map and AWM2 sample records

## What MAME establishes

The portable SWP00 core is based on MAME's SWP00 model. In the MAME source:
- the waveform bus is 24-bit address / 8-bit data;
- the streaming sample-address register holds a 24-bit byte address;
- the sample format register selects 16-bit PCM, packed 12-bit PCM, 8-bit PCM, or compressed 8-bit PCM;
- the `start` register is the count of samples before the loop point;
- the `loop` register is the number of samples in the loop; zero means one-shot;
- the address is byte-resolved.

Relevant source comments and code: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp (streaming block and sample-address access).

The sample-address register is the loop anchor: the stream starts at a negative sample position based on `start`, then advances to position zero. For a looping sample, position zero is the loop point and `loop` is the number of loop samples. For a one-shot, `loop=0` terminates playback when the pre-loop sample count reaches zero.

## New code

### `Swp00WaveBusMap`

The map is deliberately empty by default. A caller must add explicit windows that describe:
- physical ROM chip;
- base address visible on SWP00's 24-bit bus;
- byte offset inside that physical chip;
- window length;
- evidence level (`Hypothesis`, `SchematicVerified`, or `DumpVerified`);
- evidence/provenance note.

Windows may not overlap on the SWP00 bus and may not exceed the physical chip or 24-bit address-space bounds. Hypothesis windows are blocked by default at read time; tests can opt in explicitly. There is no built-in assumption that the extra 512 KiB chip follows Wave ROM 1 contiguously.

`materializeAddressSpace()` creates a 16 MiB, byte-addressable SWP00 view from the explicit windows, filling unmapped gaps with 0xFF. It refuses hypothesis-only windows by default and leaves the caller's previous output untouched on failure. `bindToSwp00()` moves that image into the SWP00 core without a second full-size copy. This keeps the per-sample DSP path as a direct vector lookup rather than a runtime callback. The physical ROM images remain separate in `Cs1xWaveRomSet`; materialization is only the logical bus view.

### `Awm2SampleMap`

Each sample record stores:
- the logical SWP00 data span and its encoded byte length;
- the loop-anchor address;
- pre-loop sample count and loop sample count;
- format (16/12/8-bit PCM or compressed 8-bit);
- source/evidence status and note.

The sample map retains a coarse format-only payload-size helper for cataloguing, but address validation now uses `Awm2SampleMap::calculateReadFootprint()`, which mirrors the actual MAME SWP00 memory reads:
- PCM16 covers the two adjacent 16-bit word reads used for interpolation.
- PCM8 covers the current and following byte.
- PCM12 reproduces the four `read_12()` branches and calculates the minimum/maximum addressed word over every source position, including negative pre-loop positions. This is more precise than independently rounding both sides to six-byte groups.
- DPCM uses its encoded cursor offset of `1 - start`, reads up to `m_pos + 1` and restarts from encoded byte 1 after loop wrap.
- A non-zero low-six-bit control on PCM can advance the integer position once more when the fractional loop accumulator crosses a whole-sample boundary. The validator includes that extra possible position and its interpolation neighbour; DPCM is excluded because those bits select predictor smoothing.

The validator checks that the stored data span covers the exact nominal SWP00 read footprint around `loopAnchorAddress`, then checks that the complete stored byte span is covered by eligible verified SWP00 bus windows. The nominal source-position bound does not claim to cover every possible MIDI pitch ratio or external pitch modulation, which can skip multiple source positions per output frame. That pitch-dependent upper bound requires tracing the exact pitch step for the active voice.

A sample record is not considered valid unless its entire encoded byte span is covered by eligible verified SWP00 bus windows. This keeps placeholder addresses out of the live playback path.

`encodeSwp00SampleRegisterWrites()` converts a validated record into the eight streaming-block writes for a selected SWP00 channel: start high/low, format control, sample address high/middle/low, and loop high/low. It refuses unverified records by default, rejects channels outside 0..31 and checks the 16-bit start/loop counter limits.

`Awm2VoicePlaybackPlan` retains the canonical sample address, start count, loop count and format-control byte alongside the prepared register writes. `applySwp00SampleRegisterWrites()` validates the channel, 24-bit sample address, expected register addresses and all eight values against those canonical fields before writing anything to the SWP00 instance. A malformed plan is rejected without partial register writes.

### SWP00 pitch pair

MAME's streaming-block code documents pitch as a 16-bit signed-exponent/12-bit-mantissa word and computes the phase step as `((word & 0x0fff) << (8 + sign_extend(word >> 12))) >> 4`. `swp00_pitch.hpp` exposes the matching decoder, nearest-step encoder and semitone/cents transposer. A voice zone may carry a calibrated root-key pitch word; the prepared plan retains the root and transposed words, and `applySwp00PitchRegisterWrite()` validates and writes the channel's 0x34/0x35 pair. The writer does not issue Key On.

`applySwp00PlaybackRegisters()` is the combined atomic setup path for the sample and pitch register groups; it deliberately stops before Key On.

The pitch conversion is generic SWP00 math. It does not discover the correct root pitch for a CS1x voice. Real zones must supply root-pitch words recovered from the AWM2 directory or measured against CS1x behavior. The test value 0x0800 is only a synthetic unity-step fixture.

## Current CS1x hardware knowledge

The CS1x Service Manual pin description confirms MA0–MA23 (24 address bits) and MD0–MD7 (8 data bits) on SWP00. The DM board schematic places two Wave ROM devices on the same local sound section, but the precise chip-select / address-window connectivity has not yet been read with sufficient confidence to enter a production mapping. The new API therefore leaves the map empty until a schematic-verified or dump-verified window is supplied.

The same manual table gives the **ASIC package pin numbers**: MD0..MD7 are SWP00 inputs on pins 49, 51..57 (pin 50 is VSS, pin 58 is VDD); MA0..MA23 are SWP00 outputs on pins 59..65, 67..72, 74..79 and 81..85 (pins 66/80 are VSS, pin 73 is VDD). This package-level pinout is encoded in `include/cs1x/swp00_wave_memory_bus_pinout.hpp` and verified by `cs1x_swp00_wave_memory_bus_pinout_test`. It is a pin-to-bit map at the SWP00 package, **not** a trace of those package pins through the DM PCB to IC20 or IC21.


## Capacity-compatible contiguous address hypothesis (not a production map)

The repository now exposes `makeCs1xContiguousWaveRomHypothesisMap()` in `include/cs1x/cs1x_wave_bus_hypothesis.hpp` as a deliberately isolated test/diagnostic candidate:

| Candidate chip | Proposed SWP00 base | Capacity | Proposed end (exclusive) | Evidence |
|---|---:|---:|---:|---|
| IC20 / Wave ROM 1 | 0x000000 | 0x400000 | 0x400000 | Hypothesis |
| IC21 / Wave ROM 2 | 0x400000 | 0x080000 | 0x480000 | Hypothesis |

This is the simplest contiguous layout consistent with the two physical capacities; it is **not** a claim that the DM board wires IC21 at 0x400000 or that the ROMs are directly connected to ascending MA bits. The decoder/CE/OE equations and address-pin wiring are still unknown. The helper assigns `WaveMapEvidence::Hypothesis` to both windows. `cs1x_wave_bus_hypothesis_test` checks the candidate ranges and confirms that the windows are invisible to the normal evidence policy; only an explicit `allowHypothesis=true` diagnostic/test call accepts them. The native AU and Standalone continue to load bundles with `allowHypothesis=false`.

## Second two-ROM SWP00 board reference: Yamaha PSR-620

The Yamaha PSR-520/PSR-620 Service Manual provides a second cross-model SWP00 hardware reference:

- IC201 is SWP00 TC170C120SF-003 / XQ036A00.
- PSR-520 uses one 16-Mbit KM23C16000B Wave ROM at IC203.
- PSR-620 adds a second 16-Mbit KM23C16000B at IC204 (the parts list marks IC204 “PSR-620 only”).
- The SWP00 LSI pin table specifies the same 24-bit MA0–MA23 and 8-bit MD0–MD7 buses, with package pin numbers matching the CS1x SWP00 bus pinout.
- The DM overall schematic (KEC-12385-2/4, sheets 38–40) groups IC201, IC203 and IC204 in the Tone Generator memory section.

This comparison confirms that a two-ROM arrangement on the SWP00 memory interface is a real Yamaha design, not a software-only concept. It does **not** expose a trusted signal-by-signal CE/OE/address netlist in the accessible scan. The parts list also names IC002 as a TC74AC139P/TC74HC139P dual 2-to-4 decoder and IC205 as an SN74HC04N inverter, but their role in selecting IC203/IC204 has not been established by pin-to-net continuity. Do not assign their outputs to the ROM chip-selects on the strength of part identity alone.

The PSR-620 memories are two 16-Mbit KM23C16000B devices, unlike the CS1x's 32-Mbit MX23C3210MC-12 (IC20) and 4-Mbit MSM534021B (IC21). Use this manual to compare the SWP00 bus and the general two-ROM board topology; do not copy PSR address windows, part pinouts or decoder equations into CS1x runtime metadata.

Sources:
- Yamaha PSR-520/PSR-620 Service Manual, SWP00 pin table: https://www.manuels.solutions/files/PSR520.pdf#page=12
- Yamaha PSR-520/PSR-620 DM overall circuit diagram 1/2, sheets 38–40: https://www.manuels.solutions/files/PSR520.pdf#page=46
- Yamaha PSR-620 parts list: https://www.manuels.solutions/files/PSR520.pdf#page=45
- Samsung Memory ICs Function Guide, page 143: KM23C16000B(G) organization and package options: https://manuals.plus/m/574956dcc799c70a1a95a3224c8abf2814e3a74354998432e2fc2e93115ea0bb.pdf#page=134

## Exact read-footprint audit (MU50 reference)

The MU50 audit utility now models the SWP00 byte accesses rather than estimating a span only from samples-per-byte:
- PCM16 uses two consecutive 16-bit word reads at sample positions `p` and `p+1`.
- PCM8 reads bytes `p` and `p+1`.
- PCM12 reproduces all four MAME `read_12()` branches. It computes the minimum/maximum byte address of every 16-bit word read, including the extra interpolation word when the current sample is at packed position 3. The exact footprint can be smaller than a full six-byte group rounded independently on each side.
- DPCM starts its byte cursor at `1 - start`, reads through `m_pos + 1`, and resets the encoded cursor to byte 1 when the loop wraps. Its byte window is distinct from treating `attack + loop` as a plain PCM byte count.
- For PCM only, a non-zero low-six-bit format control can advance the integer position once more when its fractional accumulator overflows during loop wrap. The audit includes one additional post-wrap position plus its interpolation neighbour; DPCM is intentionally excluded because those bits select predictor smoothing.

The implementation is `tools/audit_mu50_sample_set_offsets.py::swp00_sample_window_relative_bytes()`. The resulting start/end offsets are reported both relative to the loop anchor and in the combined Wave ROM image. The audit hashes only the bytes actually read by the model; it does not put ROM data in JSON.

Source references are pinned to the MAME revision used for this trace:
- [MAME SWP00 sample readers and streaming-block loop, a66f101](https://github.com/mamedev/mame/blob/a66f101c924ed315f0c3dfe12aa2d5a3b7ede99a/src/devices/sound/swp00.cpp)
- [MAME MU50 physical Wave ROM member order, a66f101](https://github.com/mamedev/mame/blob/a66f101c924ed315f0c3dfe12aa2d5a3b7ede99a/src/mame/yamaha/ymmu50.cpp)

Scope: these read footprints are validated for the MU50 firmware descriptors and MU50 Wave ROM, under nominal source-position progression. They include interpolation and fractional loop-wrap guard accesses, but do not bound every possible MIDI pitch ratio or external pitch modulation. They are not yet a map of the CS1x IC20/IC21 decoder or CS1x sample descriptors.

## Tests

The new CTest target uses synthetic ROM bytes and explicitly hypothetical mapping windows. It exercises:
- no implicit default mapping;
- per-chip bus windows and reads;
- 16 MiB materialization and zero-copy ownership transfer into SWP00;
- refusal to bind hypothesis-only windows by default and atomic failure behavior;
- end-to-end synthetic PCM16 playback from a physical chip image through the materialized SWP00 map, sample register encoder, key-on and stereo render;
- separate SWP00 streaming-block smoke fixtures for all four sample formats (PCM16, packed PCM12, PCM8 and compressed DPCM), each reaching non-silent stereo output through the register/key-on/render path;
- rendered-audio regression checks that toggling the low-six-bit PCM loop-phase adjustment changes output after a loop wrap for PCM16, packed PCM12 and PCM8;
- a four-mode DPCM predictor test that renders the same encoded bytes with smoothing selectors 7/8, 3/4, 1/2 and 0, then confirms each mode produces a distinct audio sequence.
- refusal to read hypothesis mappings unless explicitly allowed;
- overlap, chip-range, zero-size and 24-bit overflow rejection;
- one-shot and looping sample-record validation;
- byte-length checks for all SWP00 sample formats;
- exact format-control register pass-through checks for PCM12 (`0x40`), PCM8 (`0x80`) and DPCM (`0xDD`), proving that the sample-register encoder preserves loop-fraction / DPCM predictor control bits without rewriting them;
- duplicate record rejection and evidence-aware map coverage.

No Yamaha sample bytes or actual CS1x bus addresses are asserted by these tests. The end-to-end test demonstrates software wiring only, using an explicitly allowed hypothetical map and generated PCM bytes.

### CS1x SWP00 hardware pinout cross-check — 2026-12-03

The CS1x Service Manual's TC170C120SF SWP00 pin table is more specific than the earlier summary:

- Wave-memory address outputs are MA0–MA23. The table lists MA0 at pin 59, MA1–MA6 at pins 60–65, MA7–MA12 at pins 67–72, MA13–MA18 at pins 74–79, and MA19–MA23 at pins 81–85.
- Wave-memory data inputs are MD0–MD7: MD0 at pin 49 and MD1–MD7 at pins 51–57.
- SWP00 pin 23 is CSN, described in the CPU-interface pin group as the SWP00 chip-select input. It must not be mistaken for either of the external Wave ROM chip-selects.

The DM circuit-diagram page (printed page 62 / PDF page index 51) labels the two Wave ROM blocks IC20 and IC21. The DM component list (printed page 63 / PDF page index 52) identifies IC9 as TC74HC139AF-TP1 / Yamaha XE462A00 (dual 2-to-4 demultiplexer), IC12 as SN74HC138NSR / Yamaha XD835A00 (3-to-8 demultiplexer), and groups IC3 and IC22 as SC7SU04FEL / Yamaha X1348A00 single inverters. The CS1x IC Block Diagram confirms the CS1x-specific IC22 terminal numbering. An earlier sentence in this document incorrectly described IC22 as an NJM78L05UA / XJ598A00 regulator; that assignment is withdrawn. The regulator is specifically **IC23: NJM78L05UA / Yamaha XJ598A00 (+5 V)** in the DM parts list; it is not the IC22 inverter. The electrical parts list identifies IC20 / XR709A00 / MX23C3210MC-12 as 32-Mbit Wave ROM 1 and IC21 / XS291A00 / MSM534021B as 4-Mbit Wave ROM 2. Neither decoder's involvement in Wave ROM CE/OE selection is yet traced.

**What this establishes:** the existing 24-bit/8-bit SWP00 software bus model matches the documented pin widths; the board has two distinct physical Wave ROM devices; and the decoder IC9's part identity is TC74HC139AF-TP1. This is a dual 2-to-4 decoder, so there are two internal decoder sections with separate enable inputs.

The LSI pin-description table explicitly names SWP00 pins MA0..MA23 as the **Wave memory address bus** and MD0..MD7 as the **Wave memory data bus** (Yamaha CS1x Service Manual, ManualsLib page 15/61, printed page 15). This independently confirms the 24-bit address and 8-bit data interface widths used in `Cs1xWaveRomSet`. It does not identify which MA bits feed IC9, which bits connect directly to the ROM address pins, or the address-window boundaries.

Source: https://www.manualslib.com/manual/4081037/Yamaha-Cs1x.html?page=15

**What it does not establish:** which IC9 decoder section is used for ROM selection, the exact enable/input/output net names, which active-low output (if any) reaches each ROM's chip-select, MA-to-ROM address-line wiring, any address-line swaps or mirroring, or the base address of either chip in SWP00's 24-bit view. Therefore no production WaveRomWindow has been added and no contiguous ROM concatenation is assumed.

Next schematic-trace target: follow the two IC9 select inputs/enable pins and outputs, then trace SWP00 MA upper bits and each ROM's CE/OE/address pins. Only after those nets are unambiguous can linear WaveRomWindow entries be marked SchematicVerified. If the wiring swaps or aliases address lines, extend the map abstraction before adding a production profile.

Primary source: Yamaha CS1x Service Manual, LSI pin description (printed page 15), DM circuit diagram (ManualsLib page 52/61), DM component list (ManualsLib page 53/61, printed page 63), and electrical parts list (printed page 60):
- https://www.manualslib.com/manual/4081037/Yamaha-Cs1x.html?page=15
- https://www.manualslib.com/manual/4081037/Yamaha-Cs1x.html?page=52
- https://www.manualslib.com/manual/4081037/Yamaha-Cs1x.html?page=53
- https://www.manualslib.com/manual/4081037/Yamaha-Cs1x.html?page=60

### IC9 pin-level reference (device pinout, not board net mapping)

The Toshiba TC74HC139AF datasheet describes the device as two independent 2-to-4 decoders. Each section has an active-low enable; when disabled, all four outputs are high, and when enabled, exactly the selected output is low. The standard 16-pin HC139 pin assignment used for the IC9 reference model is:

| Section | Active-low enable | Select A | Select B | Active-low outputs Y0, Y1, Y2, Y3 |
|---|---:|---:|---:|---|
| 1 | 1G̅ pin 1 | 1A pin 2 | 1B pin 3 | pins 4, 5, 6, 7 |
| 2 | 2G̅ pin 15 | 2A pin 14 | 2B pin 13 | pins 12, 11, 10, 9 |

Power: VCC pin 16; GND pin 8. The C++ board inventory records these two section pin groups in `kCs1xIc9SectionPins` and tests them. Power pins are exposed as `kCs1xIc9PowerPins` and asserted by the ROM inventory test. The Toshiba part datasheet and TI HC139 pin-function reference support the device-level truth table and 16-pin assignment. The helper `tc74hc139HighOutputMask(enableHigh, selectA, selectB)` returns a four-bit output-level mask (1 = HIGH): disabled = `0x0F`; enabled selections A/B = 00, 10, 01, 11 produce `0x0E`, `0x0D`, `0x0B`, `0x07` respectively. Compile-time tests cover all five states. This models the IC's own logic only; it is not a ROM address decoder until actual PCB nets are attached to its pins.

This still does not identify which section or output the CS1x DM board uses for IC20/IC21. The next trace has to label the actual wire on every IC9 input, enable and output pin, then match those wires to SWP00 MA pins and the Wave ROM CE/OE/address pins. No signal name or address-window boundary is inferred from the decoder truth table alone.

Device references:
- Toshiba TC74HC139AF datasheet: https://toshiba-semicon-storage.com/info/TC74HC139AF_datasheet_en_20140301.pdf
- TI SN74HC139 pin configuration and function table: https://www.ti.com/lit/ds/symlink/sn74hc139.pdf

### IC12 pin-level reference (device pinout, not board net mapping)

The DM component list identifies IC12 as SN74HC138NSR / Yamaha XD835A00. TI's SN74HC138 16-pin pinout gives:

| Signal | Pin | Signal | Pin |
|---|---:|---|---:|
| A | 1 | VCC | 16 |
| B | 2 | Y0 (active low) | 15 |
| C | 3 | Y1 (active low) | 14 |
| G2A (active low) | 4 | Y2 (active low) | 13 |
| G2B (active low) | 5 | Y3 (active low) | 12 |
| G1 (active high) | 6 | Y4 (active low) | 11 |
| Y7 (active low) | 7 | Y5 (active low) | 10 |
| GND | 8 | Y6 (active low) | 9 |

The decoder is enabled only when G1=HIGH and G2A=G2B=LOW. When enabled, exactly one Y output is LOW; otherwise all eight outputs are HIGH. A/B/C select Y0..Y7 as a binary value with A least-significant. The C++ model records this physical pinout in `kCs1xIc12Pins`, and `sn74hc138HighOutputMask()` plus compile-time tests cover all eight selections and each disabled-enable condition. Supply pins (VCC=16, GND=8) are also recorded as `kCs1xIc12PowerPins` and asserted by the ROM inventory test.

This is the IC12 device pinout and truth table only. It does not claim which DM nets feed A/B/C/G1/G2A/G2B, or whether any output selects IC20/IC21. Those board-net connections remain a separate tracing task.

### IC20 Wave ROM pin-level reference (MX23C3210MC-12, 44-pin SOP)

The CS1x DM component list identifies IC20 as MX23C3210MC-12 / Yamaha XR709A00. The Macronix MX23C3210 datasheet lists the MC-12 as a 44-pin SOP, 120-ns part and supports 4M × 8 byte organization or 2M × 16 word organization. In byte mode, the special D15/A-1 pin becomes the least-significant address input; A0..A20 provide the remaining 21 address inputs. BYTE=HIGH selects byte mode, with D0..D7 active and D8..D15 high impedance.

The exact 44-pin SOP device pin assignment is recorded in `include/cs1x/cs1x_wave_rom_pinout.hpp` and covered by `cs1x_wave_rom_pinout_test`:

| Signal | IC20 pin | Signal | IC20 pin |
|---|---:|---|---:|
| NC | 1 | A20 | 44 |
| A18 | 2 | A19 | 43 |
| A17 | 3 | A8 | 42 |
| A7 | 4 | A9 | 41 |
| A6 | 5 | A10 | 40 |
| A5 | 6 | A11 | 39 |
| A4 | 7 | A12 | 38 |
| A3 | 8 | A13 | 37 |
| A2 | 9 | A14 | 36 |
| A1 | 10 | A15 | 35 |
| A0 | 11 | A16 | 34 |
| CE/CE | 12 | BYTE | 33 |
| VSS | 13 | VSS | 32 |
| OE/OE | 14 | D15/A-1 | 31 |
| D0 | 15 | D7 | 30 |
| D8 | 16 | D6 | 29 |
| D1 | 17 | D14 | 28 |
| D9 | 18 | D5 | 27 |
| D2 | 19 | D13 | 26 |
| D10 | 20 | D12 | 25 |
| D3 | 21 | D4 | 24 |
| D11 | 22 | VCC | 23 |

The source datasheet labels the control pins with paired active-level variants (CE/CE and OE/OE); the C++ pinout records the pin numbers without assuming the CS1x board's selected polarity. The actual BYTE strap and control levels should be confirmed from the DM nets before promoting them to board-level facts.

**Address-width consequence:** SWP00 exposes MA0..MA23 (24 address signals), while IC20 in 4M × 8 byte mode accepts 22 physical address bits (A-1 plus A0..A20). Therefore the 24-bit SWP00 address cannot be a one-to-one direct connection to all IC20 address pins: some MA signals must be handled by external decode/selection logic or left unused. This does not tell us which MA lines are used or what the IC20 SWP00 address window is.

The service manual identifies IC21 as MSM534021B, a 524,288 × 8 (512-KiB) device, corresponding to 19 logical address bits. The same CS1x DM sheet directly prints its 32-terminal schematic signal assignment (A0–A18, D0–D7, CE, OE, VCC, VSS), now encoded as `cs1xSchematicPinsByNumber` in `cs1x_ic21_pinout_candidate.hpp`. This resolves the schematic terminal numbering but not the fitted package outline/lead geometry, actual CE/OE active polarity, the board-net path from each terminal to WA/WD/SWP00 MA/MD, or the logical bus window. Do not infer an address window or MA bit mapping from capacity alone.

A related-part lead exists, but is **not** promoted to an exact IC21 pin map. The 5-V OKI MSM534001E datasheet provides a 32-pin DIP/SOP drawing for a 512K × 8 mask ROM with 27C401-family pin compatibility. The complete comparison table is transcribed in `include/cs1x/cs1x_ic21_pinout_candidate.hpp` and checked by `cs1x_ic21_pinout_candidate_test`. That C++ type deliberately records `evidence=RelatedPartOnly` and `exactTargetPartPinoutVerified=false`; the target remains MSM534021B / XS291A00. A 3.0/3.3-V related-family MSM534031E drawing is also catalogued as a comparison source, not as the exact chip pinout. No related-part table is used by the production ROM loader or to activate a physical bus window.



The new candidate table records the related MSM534001E package signals: address A0..A18 on 19 pins, D0..D7 on eight pins, CE pin 22, OE pin 24, VSS pin 16 and VCC pin 32. It does not connect those pins to SWP00 MA/MD bits. The exact IC21 package option and suffix need an authoritative MSM534021B primary datasheet or physical package/continuity inspection.

Related references:
- OKI 1999 Memory Databook: https://en.wikichip.org/w/images/3/3e/OKI_Datasheet_%28July%2C_1999%29.pdf#page=62
- Related OKI MSM534031E 512K × 8 datasheet: https://www.alldatasheet.com/datasheet-pdf/view/11210/OKI/MSM534031E.html


Datasheet/source references:
- Macronix MX23C3210 datasheet, 44-pin SOP pinout, Byte Mode and pin description: https://www.mxic.com.tw/Lists/Datasheet/Attachments/8195/MX23C3210%2C%205V%2C%2032Mb%2C%20v3.5.pdf
- Yamaha CS1x Service Manual, DM schematic and component list: https://www.manualslib.com/manual/4081037/Yamaha-Cs1x.html?page=52 and https://www.manualslib.com/manual/4081037/Yamaha-Cs1x.html?page=53
- Yamaha CS1x Service Manual, SWP00 MA/MD bus pin description: https://www.manualslib.com/manual/4081037/Yamaha-Cs1x.html?page=15
- OKI MSM534021B part description / 524,288-word × 8 organization: https://www.datasheetarchive.com/?q=4031b


Device reference:
- TI SNx4HC138 datasheet, pin configuration and function table: https://www.ti.com/lit/ds/symlink/sn74hc138.pdf#page=3
- TI SNx4HC138 datasheet, operation/truth table: https://www.ti.com/lit/ds/symlink/sn74hc138.pdf#page=9


### QY700 same-chip hardware reference

The Yamaha QY700 service manual provides an independent board-level cross-check for the shared sound silicon:

- DM board IC30 is SWP00 TC170C120SF-003 (Yamaha XQ036A00).
- DM board IC32 is one 32-Mbit Wave ROM marked XR709A00 / MX23C3210MC-12.
- QY700's SWP00 pin table lists the same 24-bit MA0–MA23 waveform address bus and 8-bit MD0–MD7 waveform data bus.
- The QY700 parts list also identifies TC74AC139F (XP231A00) as a decoder elsewhere on its DM board, and a TC14L010A gate array. The available OCR/component descriptions do not show which nets from these parts drive the SWP00 ROM interface.

This is a useful cross-model anchor: the CS1x Wave ROM 1 is the same Yamaha part and physical mask-ROM marking used by QY700, attached to the same SWP00 family with the same bus widths. QY700 has only one 32-Mbit Wave ROM; it does not explain the CS1x's additional 4-Mbit Wave ROM 2 or its Decoder IC9. Therefore it cannot supply the CS1x Wave ROM 2 address window or chip-select condition.

Do not promote the QY700 single-ROM mapping to a CS1x `SchematicVerified` profile without following the CS1x-specific IC9/IC20/IC21 nets.

Sources:
- QY700 Service Manual, block diagram (printed page 9): https://medias.audiofanzine.com/files/qy700-service-manual-481770.pdf#page=9
- QY700 Service Manual, DM circuit diagram (printed page 76): https://medias.audiofanzine.com/files/qy700-service-manual-481770.pdf#page=75
- QY700 Service Manual, parts list: https://medias.audiofanzine.com/files/qy700-service-manual-481770.pdf#page=83
- QY700 Service Manual, SWP00 pin table: https://medias.audiofanzine.com/files/qy700-service-manual-481770.pdf#page=16
