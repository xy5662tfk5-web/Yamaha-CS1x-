# Research status

Last updated: 2026-12-18

## Project target

- Product: Yamaha CS1x.
- Host target: Intel Mac / x86_64, macOS Monterey 12.7.6.
- Planned deliverables: AU, VST3 and Standalone; Logic Pro is the primary host for validation.
- Priority: original Performance behavior and sound-data fidelity, not UI work.
- No Yamaha firmware or waveform ROM images are distributed in this repository.

## 2026-12-15 CS1x Main OS ROM (IC15) acquisition lead

- Confirmed from the CS1x Service Manual parts list: IC15 is Yamaha part XR725C00, marking 272AV***, described as ROM 8M (MAIN). The 8-Mbit capacity is 1 MiB. It belongs to the H8 CPU main-memory path and is separate from SWP00 waveform ROMs IC20/IC21.
- Found a physical replacement listing from Studio Supplies for CS1x V1.05 OS EPROM. It is described as one EPROM; when checked on 2026-12-15, the seller page displayed $18.99 / In stock. The seller claims fixes for system/voice-allocation/file-compatibility/UI issues and improvements to patch import and MIDI SysEx/MIDI functionality. The page says to boot while holding [0], [-], [ENTER] to display the installed version.
- A same-seller Reverb listing repeats the one-EPROM / V1.05 description. These are acquisition leads, not two independent firmware sources.
- Neither sales page provides a downloadable BIN/HEX, checksum, replacement EPROM's exact manufacturer/device marking, package/pinout, read voltage or dump algorithm. Do not infer that the replacement chip is marked 272AV***; that is the service-manual OEM ROM marking.
- CS1X-MAIN remains not dumped / not verified. The listing makes physical acquisition possible, but it does not provide the firmware image. See [CS1X_MAIN_ROM_IC15.md](CS1X_MAIN_ROM_IC15.md) and [ROM_MANIFEST.md](ROM_MANIFEST.md).

- Additional evidence: an ended sale of an original CS1x XR669 DM main board says its included BIOS/OS EPROM is XR72500; the low-resolution photo appears to show a DIP ROM marked “©1996 YAMAHA XR72500”. This is a visual corroboration lead only. Keep the manual's formal IC15 identity XR725C00 / 272AV*** separate until a sharper photo or physical chip read reconciles the markings.
- Version caveat: a September 2026 Sequencer.de discussion contains an unsupported claim that v1.02 was final, explicitly attributed by its author to AI output; the thread starter points to the commercial V1.05 listings. Neither side supplies a firmware dump or Yamaha release documentation. V1.05 must remain seller-claimed, not an independently established latest OS.

- Hardware-class comparison: ST's M27C800 is an 8-Mbit EPROM in 42-pin DIP and supports 1M×8 or 512K×16; its datasheet calls out pin compatibility with common 8-Mbit mask ROMs. Since CS1x IC15 is an 8-Mbit Main ROM on the H8/3002 D0–D15 bus, this is a plausible replacement class to ask the seller about, but no evidence yet identifies the V1.05 product as M27C800 or confirms the exact IC15 socket pinout/timing.
- Added `tools/audit_cs1x_main_rom.py` and unit tests. It requires exactly 1 MiB, preserves the source file, hashes the untouched image, decodes the first four reset-vector bytes as a diagnostic candidate and compares raw vs adjacent-byte-swapped candidate layouts when a local reference is supplied. No actual IC15 binary exists in the repo, so this is preparation tooling, not a ROM decode result.
- Clarified the part-specific pin numbering: ST M27C800 PDIP-42 (IC15 candidate) uses BYTE/VPP pin 32, Q15/A−1 pin 30 and VSS pin 31; Macronix MX23C3210MC-12 SOP-44 (IC20 Wave ROM) uses its own pin 33 BYTE / pin 31 D15/A−1 assignments. Do not transfer pin numbers between the devices.
- H8/3002 hardware-manual review: the reset vector is four logical bytes at 0x0000–0x0003, but the bus transactions differ by mode. Modes 1/3 (MD2:MD1:MD0=001/011) start 8-bit with ABWCR=0xFF and fetch addresses 0,1,2,3 on D15–D8. Modes 2/4 (010/100) start 16-bit with ABWCR=0x00 and fetch words at 0 and 2 on D15–D0. CS1x's actual MD2–MD0 strap is not yet confirmed; the IC15 audit therefore reports both patterns instead of silently assuming one.
- Updated `tools/audit_cs1x_main_rom.py` and tests to emit both reset bus patterns, mode-pin combinations, initial ABWCR values, address sequences and data lanes. GitHub Actions passed on Python 3.11 and 3.12 at commit `a96c87eee58c9eeeeecb2423ce004da2ee439c3f` (run 49349391684).
- Pinout correction note: the M27C800 PDIP-42 candidate table in `CS1X_IC15_EPROM_COMPATIBILITY.md` was already correct (pin 32 BYTE/VPP, pin 30 Q15/A−1, pin 31 VSS). The separate Macronix MX23C3210MC-12 SOP-44 IC20 has different numbering; documents now explicitly forbid transferring IC20 pin numbers to IC15.
- Refined IC15 replacement analysis: ST M27C800 has a confirmed PDIP-42 datasheet pinout, 512K×16 word mode / 1M×8 byte mode, /E and /G control inputs, BYTE/VPP strap and multiple access-time grades. The CS1x service manual places IC15 on the H8/3002 16-bit main-memory interface, so this is a plausible candidate family only. Exact IC15 pin mapping, BYTE/VPP level, timing and the actual V1.05 seller's device type remain unknown. Added `docs/CS1X_IC15_EPROM_COMPATIBILITY.md` with a pin table and exact seller questions.
- Product-page image check: the Studio Supplies product image link resolves to a generic 2017 rack/patch-panel banner, not a photo of the EPROM. The listing therefore provides no visual evidence of package, pin count, manufacturer or chip marking.
- No C++ audio engine or AU source changed in this research update.

## 2026-12-14 hardware and ROM follow-up

### CS1x DM Wave Row trace

- Re-opened the CS1x Service Manual's DM circuit sheet, drawing 8811294, printed page 62, alongside the IC18 SWP00 pin-assignment table.
- The schematic's Wave Row text extraction exposes memory-side labels \`WA0–WA22\` and \`WD0–WD15\`. These are not yet proven one-to-one with the SWP00 waveform port: IC18's own pin table defines \`MA0–MA23\` as 24 address outputs and \`MD0–MD7\` as 8 data inputs. The two namespaces must remain separate until each endpoint is traced.
- Confirmed IC20 device-level mode pins from the Macronix MX23C3210MC-12 44-pin SOP datasheet: pin 33 is BYTE; pin 31 is D15/A-1. BYTE=H selects 2M×16 word mode; BYTE=L selects 4M×8 byte mode and makes pin 31 the A-1 input. This defines the exact board checks but does **not** establish the CS1x BYTE strap or pin-31 route.
- Reconciled IC22 with the CS1x Service Manual's own six-pin SC7SU04FEL block diagram: pin 1 NC, pin 2 IN, pin 3 VSS, pin 5 OUT, pin 6 VDD; pin 4 remains unspecified. The BOM lists IC3 and IC22 as two separate instances of this inverter; only IC22 is placed in the Wave Row area.
- Added a cautious Yamaha QY700 comparison: its parts list independently identifies XR709A00 / MX23C3210MC-12 as the 32M Wave ROM paired with TC170C120SF-003 SWP00; its SWP00 table has the same MA0–MA23 / MD0–MD7 pin assignments. Its schematic labels the memory block \`ROM-32M (8/16)\`, but that label does not reveal the actual BYTE strap. QY700 has no equivalent of the CS1x's separate 512-KiB IC21, so no QY700 chip-select mapping is copied into CS1x.
- \`Swp00WaveBusMap\` and the production \`Awm2SampleMap\` remain empty-by-default for real CS1x data. No chip-select window, BYTE level, CE/OE polarity, or address transform has been fabricated. See \`docs/CS1X_DM_WAVE_ROM_TRACE.md\` and \`docs/CS1X_WAVE_ROM_INVENTORY.md\`.

### Wave ROM 1 dump diagnostics

- Extended \`tools/compare_cs1x_wave1_reference.py\` to compare a local 4-MiB IC20 dump in raw byte order and as a diagnostic candidate with adjacent bytes swapped inside every 16-bit word.
- The transformation is in-memory only; source files are never rewritten. Reports distinguish raw exact hash/byte match from a possible word-byte-order match and explicitly warn that the latter does not establish the physical BYTE strap, D15/A-1 route, CE/OE wiring, or SWP00 map.
- Added regression tests for the word-swap helper, odd-length rejection, and a candidate that matches a supplied reference only after the diagnostic transform.
- GitHub Actions: Python reverse-engineering tools passed on Python 3.11 and 3.12 at commit \`1dd0c6d6456b019f80e7f4fdd157c15be35892\` (run 49329577552). No AU/C++ source was changed in this hardware/documentation/tooling pass.

## Implemented and tested

### Full Performance collection audit and source recovery

- The collection audit scans 995 .syx/.sx candidates: 894 checksum-valid original files (878 individual Performances and 16 banks), 74 checksum-unverified but semantically decoded Performances, and 27 structurally rejected source files.
- Those 27 are now classified as 12 alternate-framing marker pairs, 12 CRLF-like extra-byte packet-length mismatches, 2 Performance slot-address mismatches, and 1 common-block-only partial record.
- The 12 alternate-framing files use the exact seven-packet count sequence 0x2E, 0x17, 0x09, 0x29 x 4 with repeated 0x64/0x2F boundary markers. A derived copy replaces only those markers with standard F0/F7 boundaries.
- Eleven derived files (Bros, Jarre, ambirak, amtrance, cs01dist, drbitch, filtsek, foggyday, magchoir, strange and wigglinx) pass all seven Yamaha checksums and the strict C++ Performance parser. They remain in a separate derived set, not inside the 894 original valid files.
- crybass.syx has one additional terminal NUL and seven invalid checksums after marker conversion; it remains an unverified candidate.
- The 11 strict derivatives contribute 44 decoded layer rows, 44 distinct 41-byte payloads and 42 unique Bank/Program selectors. Automated comparison against 11,704 original verified layer rows found three exact payload duplicates in `FX_Omnivor`, 41 new payloads, and four new selectors: 0:0:96, 0:0:127, 0:1:54 and 0:40:53. CI emits this comparison separately.
- The 12 CRLF-like candidates are a separate issue. The follow-up exact-reference pass recovers 9 by 11 payload-only 0x0D-to-0x0A substitutions. Each reconstructed seven-packet stream passes all Yamaha checksums and exactly matches a checksum-valid same-name reference by SHA-256; outputs remain a derived set and do not inflate the 894 original-file count.
- `Churchor.syx`, `Hammond.syx` and `Hammond2.syx` remain unresolved because no checksum-valid same-name reference with matching packet framing exists. They are preserved unchanged; no checksum-only byte guessing is allowed.
- The inspector and recovery tool preserve every source file and record source/reference/recovered SHA-256 hashes and exact byte offsets. See [CRLF recovery report](CRLF_PERFORMANCE_RECOVERY.md). Full collection workflow: [GitHub Actions](https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/workflows/inspect-assets.yml).


### Direct Wave ROM 1 reference found (MU10 / XR709A00)

- CS1x Wave ROM 1 is specified as Yamaha part XR709A00 / MX23C3210MC-12, 32 Mbit (4 MiB).
- Yamaha QY700's service manual independently lists the exact same XR709A00 / MX23C3210MC-12 32-Mbit WAVE ROM.
- MAME's MU10 driver provides a 4 MiB SWP00-region image xr709a0.ic11, CRC32 4261c0bc, SHA-1 5286b933976f9e3a9ca82523b8d591b616cf9479. The source comment says it groups the MU10 ROM data into one image.
- Same Yamaha part number and chip organization make this the primary direct reference candidate for CS1x Wave ROM 1. The actual CS1x chip dump has not yet been compared, so byte identity is pending.
- MU50's two-chip 4 MiB region remains a secondary comparison reference; MAME describes MU10 as sharing MU50's SWP00 and wave ROM content.

### MU50 lineage and reference ROM comparison

- Confirmed the CS1x is a descendant of the MU50 tone-generator design; both use the Yamaha SWP00 family (TC170C120SF / Yamaha XQ036A00).
- Confirmed the host CPU is different: CS1x HD6413002FP16 (H8/3002), MU50 HD6413003TF12 (H8/3003). Do not assume identical CPU firmware or control glue.
- Documented the different Wave ROM organizations: CS1x 4 MiB + 512 KiB; MU50 2 MiB + 2 MiB.
- MAME's MU50 4 MiB SWP00 region is recorded with both chip offsets and hashes as a comparison candidate. Exact sample-image identity with CS1x remains unverified.
- The SY77 relationship is documented as the historical AWM2 technology origin, not a drop-in hardware/ROM match.

### AWM2 voice-zone map and Performance-to-sample preparation

- Added `Awm2VoiceMap` to resolve each routed Performance layer by bank MSB/LSB, normalized program 1–128, output key and velocity into an explicit multisample zone.
- Each zone references an `Awm2SampleMap` record and carries root key, fine tune, evidence grade and source note. Duplicate IDs, invalid selectors/ranges and overlapping key+velocity rectangles for one program are rejected.
- `prepareLayerNote()` validates the selected sample against the wave-bus map, then returns a playback plan with the 8 sample-register writes, canonical stream fields (sample address, start count, loop count and format), calibrated root pitch word, transposed SWP00 pitch word, layer volume/pan/sends, raw detune, root key and semitone offset.
- The complete 0x29-byte raw Performance layer payload is copied unchanged into `LayerNoteRequest` and again into `Awm2VoicePlaybackPlan`, preserving every AEG/FEG/PitchEG/filter/LFO byte and unknown flag for later control-path reconstruction.
- `cs1x_inspect` now prints raw AEG/FEG/PitchEG/filter/LFO/detune groups and the complete 41-byte layer payload as hexadecimal, so factory/tutorial Performance dumps can be diffed without losing original bytes.
- Added `tools/summarize_cs1x_layer_payloads.py` plus tests; CI writes a machine-readable value histogram and Markdown report after inspecting the TD01 files.
- A snapshot from run `46568064345` reports 1,048 layer rows, 450 distinct 41-byte payloads and zero malformed records. The report is `docs/TD01_LAYER_PARAMETER_DISTRIBUTION.md`; duplicated rows may result from overlapping individual Performance files and bank dumps.
- `applySwp00SampleRegisterWrites()` validates all 8 channel-specific register addresses and values against the canonical plan fields (24-bit address, start, loop, format) before applying the writes to SWP00. It rejects a mutated/out-of-range plan atomically and deliberately does not issue Key On.
- Added the generic SWP00 pitch-word decode/encode/transposition formula based on MAME's signed 4-bit exponent and 12-bit mantissa. A zone must supply an explicit calibrated root pitch word; `prepareLayerNote()` derives the transposed pitch from semitone offset/fine tune, and `applySwp00PitchRegisterWrite()` validates and applies the 0x34/0x35 pair. No root pitch words for genuine CS1x presets are populated yet.
- Added the generic SWP00 16-bit pitch-word decoder/encoder/transposer from MAME's signed-exponent/12-bit-mantissa formula. `Awm2VoiceZone::rootPitchWord` must be a calibrated value; the prepared pitch word is written separately through `applySwp00PitchRegisterWrite()` to registers 0x34/0x35, also without Key On. No actual CS1x root-pitch data is currently populated.
- Pitch-to-register conversion, exact velocity-sensitivity curve and Performance AEG/FEG/filter/LFO conversion remain intentionally unimplemented until the CS1x control mapping is measured/recovered. The zone catalog is empty by default; tests use synthetic data only.

### SWP00 bus map and AWM2 sample metadata

- Added an explicit `Swp00WaveBusMap`; it has no default chip-select windows. Each window records physical chip, SWP00 bus base, chip offset, length and provenance/evidence level.
- Bus windows are bounds-checked against the 24-bit SWP00 address space and physical chip capacity; overlaps are rejected. Hypothesis-only mappings cannot be read unless a caller explicitly opts in.
- Added `Awm2SampleMap` records for data span, encoded byte count, loop-anchor address, pre-loop sample count, loop sample count, format and provenance.
- The sample-format sizing helper follows SWP00's 16/12/8/compressed-8 bit stream formats. New `minimumEncodedSpanBytes()` accounts for pre-loop data before the loop anchor and the post-anchor interpolation guard. The zero-pre-loop/zero-loop one-shot case includes position 0 and position 1, as observed in MAME's SWP00 implementation.
- The sample validator now verifies that the encoded record covers the complete pre-loop span, loop data and the interpolation neighbour, and that the entire byte range is covered by eligible verified SWP00 bus windows. `Swp00WaveBusMap::materializeAddressSpace()` builds the 16 MiB SWP00 logical image from explicit physical-chip windows, fills unmapped gaps with 0xFF and rejects hypothesis-only windows by default. `bindToSwp00()` transfers ownership into SWP00 without a second full-size copy.
- `encodeSwp00SampleRegisterWrites()` translates a validated record into the eight streaming-block writes (16-bit start, full format-control byte, 24-bit sample address, 16-bit loop) for channels 0–31. It does not issue key-on.
- The sample-map test now renders synthetic PCM16 end-to-end: physical Wave ROM image → explicit test bus map → 16 MiB SWP00 view → sample-register encoder → key-on → stereo output. This validates software integration only; the test mapping is hypothetical and no real CS1x IC20/IC22 chip-select wiring or authentic ROM data is asserted.

### Physical CS1x Wave ROM inventory

- Added `Cs1xWaveRomSet` with separate physical address spaces for Wave ROM 1 (MX23C3210MC-12, exactly 0x400000 bytes) and Wave ROM 2 (MSM534021B, exactly 0x080000 bytes).
- Provides per-chip binary loading, strict size validation, bounded byte reads, CRC32 audit metadata and safe replacement (invalid-sized data does not overwrite a previously loaded chip).
- It intentionally does not concatenate the chips or guess chip-select/address wiring to SWP00; the bus map remains a hardware reverse-engineering task.
- `cs1x_wave_rom_set_test` validates both physical capacities, chip markings, independent byte-address ranges, rejected-size behavior, audit data and clear/reset behavior. Test patterns are synthetic, not Yamaha ROM contents.

### Portable SWP00 sound core

- Ported the MAME SWP00 voice and MEG DSP implementation into a standalone C++17 class, without MAME device, machine, address-space, save-state or audio-stream dependencies.
- 32 streaming voices with 16-bit, 12-bit, 8-bit and compressed 8-bit sample decoding, interpolation and pitch/frequency modulation.
- Per-voice envelope, filter, LFO, gain, pan and dry/reverb/chorus/variation sends.
- MEG reverb, chorus and variation processing retained from the MAME source reimplementation.
- Portable 0x000–0x7ff register read/write interface, 24-bit waveform-ROM byte access, and 44.1 kHz stereo float renderer.
- Wave ROM setter accepts up to the SWP00 24-bit address space; no CS1x ROM dumps or proprietary sample content are bundled.
- `cs1x_swp00_test` validates even/odd register-pair decoding, MEG offset/constants, the waveform-ROM byte port, hardware reset values, deterministic silence with no keyed voices, and nonzero stereo PCM output from an invented 16-bit test waveform.

### CS1x voice bank identity and program-number map

- Corrected the CS1x layer Voice Number convention: raw SysEx byte 0x00–0x7F maps to Data List/UI program 1–128 and MIDI Program Change 0–127; both values are now retained.
- Added a voice-bank resolver for PRE00–PRE11 (MSB 63, LSB 0–11), PRE12 drums (MSB 63, LSB 12, programs 1–6), the documented CS1x XG Normal banks (MSB 0), and XG SFX (MSB 64, LSB 0).
- Added all 128 official XG Normal Bank 0 program names/categories and populated alternative-bank names from Data List banks 1, 3, 6, 8, 12, 14, 16–20 and 24. Other known XG bank/program selectors remain valid with names marked pending.
- Transcribed all 128 PRE00 name/category entries, 793 populated PRE01–PRE11 category/name cells and all six PRE12 drum-kit names from Yamaha's Data List. XG Normal Bank 0 has all 128 names; 90 populated alternative-bank entries are now catalogued, including 28 Bank 40 names from the Bank 25–40 table. Empty Data List cells remain intentionally unnamed. The recovered Performance selector MSB=0 / LSB=40 / Program=53 now resolves to `ChoirStr`; Bank 1 / Program 54 remains valid but unnamed.
- The CLI now reports bank family, normalized program number, MIDI Program Change value and voice-name resolution status for every layer.

### Performance semantic decoding and layer routing

- `decodePerformance()` maps the validated seven-packet SysEx data into named fields from Yamaha CS1x Data List MIDI Data Tables 2-3 through 2-6.
- Decodes the 0x2E-byte common block (name/category/volume, scenes, knobs and arpeggiator), the 0x15-byte user-bank or 0x17-byte current-edit effect block, and the 0x09-byte controller block.
- Decodes all 0x29 bytes for each of four layers: voice bank MSB/LSB and voice number, play mode, centered Note Shift, raw detune, volume, velocity sensitivity, pan, key/velocity windows, sends, Receive Note switch, filter, AEG, FEG, PitchEG and LFO fields.
- `routePerformanceNoteOn()` produces one intermediate voice request per enabled layer whose key/velocity windows match; it applies Note Shift and retains the selected voice bank/program and layer mix values.
- `cs1x_inspect` now emits semantic layer summaries when inspecting single Performance files and 128-slot banks.
- Unknown mappings are not guessed: exact velocity-sensitivity response, detune decoding and conversion from CS1x Performance values to SWP00-native pitch/envelope/filter/LFO register codes remain open.

### Performance / SysEx layer

- C++17 SysEx stream splitter for concatenated F0...F7 packets.
- Yamaha manufacturer and CS1x model-ID recognition.
- Observed 7-bit checksum verification for CS1x model 0x4B packets.
- Seven-message Performance parser for temporary/edit-buffer page 0x60 and bank page 0x70.
- Variable packet-order handling for MIDI-recorded edit-buffer snapshots.
- 317-byte bank-record and 319-byte individual/edit-buffer Performance formats.
- Preservation of the original order of all seven messages and the raw eight-byte Performance name.
- 128-slot bank parser with preamble/trailer retention and byte-stream serialization.
- Command-line inspector: cs1x_inspect.

### Real data validated

- The 4 CS1x Editor 1.2 bank files: 512 records, all checksum-valid.
- 8 unique 128-slot bank streams from Performances.zip: 1,024 records, all checksum-valid.
- Combined earlier collection: 12 complete bank sources, 1,536 record copies, 1,316 distinct record payloads by SHA-256.
- TD01-CS1xYE tutorial floppy: 30 MIDI files parsed; six new 319-byte temporary Performance snapshots extracted and checksum-validated:
  - Ap-DEMO1
  - Ap-DEMO2
  - Ap-DEMO3
  - Dist Kik
  - Synchord
  - SweepRun
- TUTORPFM.MID: 128 records extracted; each record checksum-valid. The extracted records match the earlier TutorialPFM.syx bank 128/128.
- The semantic C++ CLI has decoded all six extracted individual snapshots and all 128 entries of the reconstructed TUTORPFM bank: 134 real TD01 Performance records in total.
- The voice-map inspector has exercised 1,048 actual layer entries from the uploaded Performance catalog; 534 pairs resolved to a populated PRE/XG voice name.

### Automated validation

- CMake builds `cs1x_core`, `cs1x_inspect`, `cs1x_swp00_test`, `cs1x_performance_test`, `cs1x_voice_map_test`, `cs1x_wave_rom_set_test`, `cs1x_sample_map_test`, `cs1x_voice_prepare_test` and `cs1x_swp00_pitch_test`.
- CTest covers the SysEx checksum/Performance/bank parser, the SWP00 register map/ROM port/synthetic stereo PCM path, the semantic Performance decoder/four-layer note router, the CS1x bank/program resolver, two-chip Wave ROM inventory, evidence-aware SWP00 bus/AWM2 sample-map validation including end-to-end synthetic PCM playback, Performance-layer-to-sample-zone preparation, and SWP00 pitch-word decoding/encoding/transposition.
- GitHub Actions run `46568736320` completed successfully on the Bank/Program variation analyzer commit: all eight CTest tests passed, eleven Wave ROM comparison tests and five layer-payload summarizer tests passed, all archive/TD01 inspections and semantic Performance validations succeeded, and the inspection artifact uploaded successfully. The analyzer found 1,048 raw layer rows, 450 unique payloads, 598 repeated rows and 224 Bank/Program selectors, 74 of which contain varying parameters. The artifact contains the per-byte and per-selector JSON/Markdown reports plus extracted Performance fixtures. Generic SWP00 pitch conversion and raw-layer handoff are tested; actual CS1x root-pitch values and parameter conversion curves remain unverified.

## Hardware identity — confirmed from the June 1996 CS1x Service Manual

- Sound generator: **TC170C120SF-003 (Yamaha code XQ036A00), SWP00**.
- Main CPU: **HD6413002FP16 (XQ375A00)**.
- Wave ROM 1: **MX23C3210MC-12, 32 Mbit = 4 MiB**.
- Wave ROM 2: **MSM534021B, 4 Mbit = 512 KiB**.
- Main ROM: **272AV***, 8 Mbit = 1 MiB.
- Total waveform capacity: **36 Mbit = 4.5 MiB**, matching the published CS1x specification.
- The MAME SWP00 device is therefore a justified implementation reference for the CS1x ASIC. The remaining question is porting/validating its behavior in the CS1x context, not identifying whether the CS1x uses SWP00.

## Cross-model leads — relevant but not yet ROM-verified

- The MAME MU50 driver uses the same SWP00 ASIC and is a useful reference for XG host programming. It declares a 4 MiB sample region made from two 2 MiB ROMs (`xq057c0.ic18`, `xq058c0.ic19`); MAME comments that those images are identical to the DB50XG ROMs.
- Contemporary CS1x reviews state that its GM/XG voices are sourced from the MU50. This supports using the MU50 set as an **XG-only comparison/fallback**, but it does not prove that the physical MU50 ROM files are byte-identical to CS1x Wave ROM 1 or establish the CS1x address wiring.
- The CS1x differs from the MAME MU50 machine: CS1x specifies an HD6413002FP16 CPU, 1 MiB Main ROM and 4.5 MiB waveform ROM; the MAME MU50 driver uses an H8/3003 at 10 MHz, a 512 KiB CPU ROM region and 4 MiB waveform ROM. The MU50 machine configuration/firmware is not a CS1x driver.
- MAME's SWP00 source describes an AWM2 sample engine plus internal MEG effects DSP. The MEG program is internal and not dumpable; MAME documents a reimplementation. It is not yet proven cycle-accurate or output-identical to a physical CS1x.
- CS1x Wave ROM 1's part number XR709A00 / chip MX23C3210MC-12 exactly matches the 32-Mbit WAVE ROM listed in the QY700 service manual. MAME's MU10 image `xr709a0.ic11` is 4 MiB and has CRC32 4261c0bc / SHA-1 5286b933976f9e3a9ca82523b8d591b616cf9479. This is now the strongest direct reference candidate for CS1x Wave ROM 1; physical CS1x dump matching is still pending.

## Open blockers

1. Resolve the CS1x AWM2 voice-bank/program selectors to actual multisample records and PCM start/end/loop addresses in the fitted ROM data.
2. Legally obtain verified dumps of the CS1x Main ROM and both waveform ROMs; record chip provenance, raw size and hashes.
3. Compare CS1x Wave ROM 1 directly with the MAME MU10 XR709A00 4 MiB reference using SHA-1/CRC and byte-for-byte comparison; MU50 remains a secondary cross-check.
4. Recover the PCM map: sample start/end, loop points, encoding, root key, key/velocity zones and multisample splits, especially for the additional 512 KiB region.
5. Recover actual CS1x chip-select/address windows, populate the new wave-bus map from verified schematic/dumps, then recover the AWM2 sample directory and CS1x-to-SWP00 parameter conversion.
6. Reverse-engineer the remaining CS1x CPU-side control conversion: Performance/Layer parameters to SWP00 register writes, arpeggiator scheduling and note/voice allocation. A native plugin can implement this control layer without booting the original H8 firmware; a complete MAME machine would require it.
7. Compare pitch, envelopes, filters, LFO, voice allocation, effects and output against a real CS1x or trusted captures.
8. Add host integration and build AU/VST3/Standalone for Intel macOS Monterey after the audio core is sufficiently stable.

## Current limitation

The repository now has a tested portable SWP00 voice/MEG renderer plus the tested Performance/SysEx importer. The renderer can generate stereo float audio from waveform data and SWP00 register programming, but **the project is not yet an audible CS1x instrument**: there are no verified CS1x waveform dumps, a documented Performance decoder and four-layer note router but no native SWP00 voice/sample/register mapper, no arpeggiator scheduler, no real-CS1x audio comparison and no AU/VST3/Standalone plugin. The uploaded Performance banks are synthesis parameters, not PCM waveforms; they cannot replace missing waveform ROM data.

## Acceptance rules

- A feature is “implemented” only when code exists and a reproducible test passes.
- A ROM is “verified” only when provenance, size, chip identity, bus transformation and cryptographic hashes are recorded.
- A sound is “CS1x-matched” only after comparison against a real CS1x recording or measured behavior.


### SWP00 Key On and envelope release control

- Added a tested SWP00 Key On channel mapper: channels 0-7 write a one-bit mask to 0x0B, 8-15 to 0x0A, 16-23 to 0x09, and 24-31 to 0x08. The portable helper rejects channels outside 0..31.
- Added the MAME-documented release path: set the per-channel Decay Level (register 0x29) to 0xFF, then write Decay Speed (0x28) with bit 7 set and the caller-supplied 7-bit release speed. No Yamaha CS1x AEG-to-release-speed conversion is assumed.
- Added applySwp00PlaybackAndKeyOn(): it validates and applies the eight sample-stream writes and the 0x34/0x35 pitch pair before issuing the one-bit Key On command. The existing configuration-only helpers still do not trigger a voice.
- Before reusing a released channel, the caller must restore that voice's normal decay speed/level with bit 7 cleared before Key On; the full CS1x AEG/FEG/filter/LFO/mixer byte conversion remains unimplemented pending exact parameter mapping.
- The smoke test now starts its synthetic PCM voice through the Key On helper and still verifies non-zero stereo output. This validates the SWP00 register path, not an original CS1x waveform or preset.


- Added SWP00 internal envelope-status decoding through state selector 2 (register 0x01, address 0x40 | channel). The decoded activity flag mirrors the port's envelope_block::active() predicate: mode 3 plus attenuation >= 0x800 is inactive; other states are active.
- Added findFirstInactiveSwp00Voice(), which scans all 32 SWP00 envelope channels and returns the first idle slot. It intentionally performs no voice stealing; Yamaha's original priority/stealing policy remains unknown.
- Tests cover reset, Key On, release transition, invalid channel handling, and free-slot discovery while a note is active.


### Performance-to-SWP00 32-voice dispatcher

- Added Swp00VoiceDispatcher to connect routePerformanceNoteOn() output to Awm2VoiceMap, Awm2SampleMap, SWP00 sample/pitch register setup and grouped Key On.
- For every routed layer, it finds the first envelope-inactive channel, validates the matching bank/program/key/velocity zone and sample span, programs the sample and calibrated pitch pairs, then triggers that channel. Each Performance layer receives a distinct SWP00 voice.
- Per-layer diagnostics distinguish started voices, rejected mappings, register errors and full 32-channel exhaustion. Active channels are never stolen.
- Note On groups are retained by MIDI input channel and key. Note Off matches repeated equal notes FIFO and applies a caller-supplied 7-bit SWP00 release speed per Performance layer. Channels already envelope-inactive are not released again.
- The dispatcher deliberately does not convert raw CS1x AEG Release to SWP00 release speed; it also does not yet implement velocity sensitivity, AEG/FEG/PitchEG, filter, LFO, mixer, sustain pedal, arpeggiator timing or sample-accurate host event scheduling.
- The new synthetic dispatcher test covers a three-layer Performance, unique channel allocation, repeated same-note FIFO pairing, per-layer release values, invalid MIDI parameters and exhaustion without voice stealing. These tests validate event/register wiring only, not original CS1x ROM or presets.

- Added stale-lease invalidation when an envelope-inactive SWP00 channel is reassigned. This handles one-shot/sample completion before the original physical MIDI Note Off and prevents that late Note Off from releasing a newer voice. A dedicated reset/reuse regression test exercises the case.


### Yamaha Data List signed Performance-control decoding

- Added signed semantic offsets for all documented AEG, FEG, PitchEG and LFO speed/depth fields. The neutral raw value is 0x40; the API returns raw - 0x40 while retaining every original byte unchanged.
- Added Data List range validation for LFO key-sync, waveform and the restricted AMod (-31..+31), PMod (-63..+63) and FMod (-15..+15) ranges.
- Updated cs1x_inspect to print raw bytes and signed semantic offsets side by side, including a documented-range flag. These offsets are Yamaha Performance-domain values only; no direct conversion to SWP00 envelope/filter/LFO registers is claimed.
- Source: Yamaha-hosted CS1x Data List, MIDI Data Table 2-6: https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf (page 25).

- Added PerformanceLayerControlOffsets and copied it intact through LayerNoteRequest into Awm2VoicePlaybackPlan. The full raw 41-byte payload remains preserved alongside signed semantic offsets, allowing the next control mapper to operate without reparsing or losing source bytes.

- Added per-channel pre-release Decay Speed/Level baselines to the dispatcher. Note Off saves the original 0x28/0x29 pair before writing the SWP00 release command; when the channel later becomes inactive and is reassigned, the dispatcher restores that pair before Key On. This prevents the SWP00 immediate-release bit from carrying into a newly started voice.

- Added optional evidence-tagged per-zone SWP00 control profiles for the 16 per-voice registers 0x20..0x2F. The full dispatcher refuses to Key On a voice whose zone has no explicit profile; hypothesis-only profiles require opt-in. The normal Key On profile is rejected if its Decay Speed byte has the release-trigger bit set.
- The dispatcher now saves the pre-release Decay Speed/Decay Level pair, restores it before reusing a released channel, and uses the full profile-aware start path. Sample/pitch-only start remains available as a lower-level bring-up helper, not a complete voice start.

- Extended the dispatcher test through the SWP00 renderer: a synthetic PCM16 waveform, explicit hypothetical control profile and unity dry-path MEG coefficients are started through the Performance dispatcher and checked for non-zero left/right output. This is a complete software-path smoke test, not original CS1x audio validation.

- Locked the dispatcher stereo smoke fixture's filter/LFO baseline with explicit assertions: LPF info 0x27FF, LPF speed 0, LFO depth bytes 0 and disabled speed 0x80. These values reproduce the portable SWP00 core clear() state before the test explicitly starts the PCM voice; they are not claimed as a real CS1x per-preset register dump.

- Added exact CS1x Detune decoding: first-byte low nibble becomes the upper nibble, second-byte low nibble the lower nibble; subtract 0x80 to obtain a signed 0.1 Hz offset (-12.8..+12.7 Hz). This semantic value travels through LayerNoteRequest and Awm2VoicePlaybackPlan with raw bytes preserved. It is not yet applied to SWP00 pitch because that requires the sample's calibrated playback frequency.

- Applied decoded additive Detune to the SWP00 pitch increment using the physically linear sample-position step: base calibrated step × (equal-tempered output-note frequency plus Detune Hz) / base frequency. The helper accounts for zone fine-tune cents and rejects non-positive/unrepresentable results. This is a documented physical model, not claimed bit-exact CPU-firmware arithmetic.

- Hardened Detune integrity: PerformanceLayer, LayerNoteRequest and AWM2 voice-plan raw Detune defaults now use Yamaha's neutral 08 00 encoding. Voice preparation rejects a semantic Detune that does not match its two raw SysEx bytes; SWP00 pitch-register validators now recompute the final detuned pitch rather than rejecting it as a mismatch against the pre-Detune pitch.

- Added MIDI Note On velocity-zero handling through dispatchMidiNoteOn(), routing velocity 0 into the existing FIFO Note Off path. Added allNotesOff() to soft-release every held note group on one MIDI channel (CC 123 semantics), with tests for repeated handling, per-layer release and invalid channel/speed rejection. Immediate All Sounds Off / CC 120 remains separate.

- Added MIDI CC64 sustain state per input channel. Note Off is deferred while sustain is down, with release-speed bytes stored per held-note group; pedal-up flushes the pending groups and releases each layer. Tests cover two repeated same-key notes, per-note release values, envelope state and invalid channel handling.

- Sustain regression coverage now includes All Notes Off (CC123) while CC64 is engaged: all note groups become deferred, and pedal-up releases them without a premature envelope change.

- Added Swp00MidiEventQueue: fixed 256-event capacity, insertion ordering by absolute audio frame, stable ordering for equal frame positions, half-open block extraction with exact sample offsets, late-event clamping and MIDI payload validation. Added CTest coverage for sorting, equal-time order, block boundaries, late events, payload validation and capacity. The queue is an allocation-free ordering primitive only; dispatcher calls are still not real-time certified.

- Added renderSwp00MidiBlock(), which drains the fixed event queue, splits SWP00 rendering at each exact sample offset, dispatches MIDI Note On/Off, Sustain and All Notes Off, then renders the remaining block. A 32-frame integration test checks silence before frame 8, stereo PCM after Note On at frame 8, Release transition after Note Off at frame 24, and no rejected/late events. This is a deterministic integration path; full dispatcher real-time allocation safety remains a separate requirement.


### Full CS1x hardware inventory (service-manual cross-check)

- Added a full hardware requirements matrix from the 1996 Service Manual: main H8/3002 (16 MHz), separate MKS2 keyboard-side HD63B05V0D73P controller, SWP00 (33.8688 MHz), Main ROM, Wave ROM 1/2, SRAM/DRAM, DAC, LCD and board-level panel/keyboard assemblies.
- The H8/3002 LSI table explicitly maps RXD0/TXD0 to MIDI IN/OUT and RXD1 to keyboard receive data. The block diagram shows the MKS2 keyboard assembly on a separate 8 MHz resonator; the MKS2 BOM identifies HD63B05V0D73P / XR951A00 as a CPU. Its keyboard-scanner role is strongly indicated by the board topology but the serial scan protocol still needs to be traced.
- Hitachi's HD6305V0 family handbook specifies 4 KiB internal ROM and 192 bytes RAM. The CS1x-specific HD63B05V0D73P image is not present in this repository and must not be substituted with the distinct AN1x pks image.
- The full machine-boot target therefore has four distinct code/data requirements: 1 MiB H8 Main ROM, 4 KiB MKS2 MCU mask ROM, 4 MiB Wave ROM 1 and 512 KiB Wave ROM 2. Wave ROM 1 has a strong same-part-number MU10 reference candidate, not yet a verified CS1x physical dump.
- The recommended native AU/VST3 path does not need either original CPU firmware if we implement the documented CS1x controls directly and accept MIDI from the host. It does need genuine wave data, correct SWP00 bus mapping, exact Performance-to-register translation, effects, arpeggiator and real-time-safe rendering.

- MKS2 scanner cross-model research found a CS2x MKS2 with the same Yamaha custom part XR951A00 (MCU marking HD63B05V0F073P) and a PSR-520 MKS board with the exact CS1x Hitachi marking HD63B05V0D73P (different Yamaha part code XJ450A00). These are donor candidates for interface/logic-analyser comparison; no mask-ROM identity is assumed. See docs/MKS2_SCANNER_CROSS_MODEL_RESEARCH.md.

- Identified MAME MU10 as the closest H8/3002 + SWP00 host-reference driver and recorded its exact 4-MiB XR709A00 Wave ROM 1 checksum. Critical differences are documented: MU10 12 MHz/512-KiB Main ROM/32-KiB RAM/MIDI SCI1 versus CS1x 16 MHz/1-MiB Main ROM/two SRAM blocks/MIDI RXD0-TXD0 plus keyboard RXD1. See docs/MU10_HOST_REFERENCE.md.

- Added official Data List requirements for 16-part Multi Mode, XG System/Multi Effect/Multi Part/Drum Setup SysEx, 30 named arpeggiator patterns, tempo/subdivide/hold and Performance Scenes. The Type List has 30 named rows while the MIDI parameter table describes 0–31; the top codes remain unresolved. The 16-part MultiPartState is now implemented; an ArpeggiatorEngine is still outstanding. See docs/CS1X_MULTI_ARPEGGIATOR_EFFECT_REQUIREMENTS.md.

- Checked public search for the 1-MiB IC15 firmware: a Gearspace thread opened 2026-09-26 asks for any 8-Mbit CS1x Main ROM image and had zero replies when checked 2026-12-01. A claimed 1.05 version in the question is unverified; no dump was added. See the Main firmware note in docs/CS1X_FULL_HARDWARE_REQUIREMENTS.md.

- The initial XG MultiModeState and base-block Bulk Dump implementation were superseded by the 2026-12-01 extended Multi Part milestone below. Both per-Part blocks are now independently parsed and checksummed, and MIDI note/control routing reaches the common SWP00 allocator.


### XG Multi Part extended blocks and shared SWP00 routing (2026-12-01)

- Implemented both documented per-Part parameter blocks independently: Data List 1-5 at `08 pp 00` (0x29 / 41 bytes) and Data List 1-6 at `08 pp 30` (0x3F / 63 bytes). The reserved gap `29..2F` is not synthesized or serialized.
- Extended the XG Parameter Change parser to offsets `30..6E`, with validation for receive switches, pitch-control ranges, AC1/AC2 controller-number ranges, Portamento switch and velocity limits. The two bulk blocks are separately length-checked and Yamaha-checksum-checked; XG System On resets both.
- Added Data List defaults for all 63 extended bytes: 17 receive switches, equal-tempered scale offsets, aftertouch controls, AC1/AC2 controller mappings, Portamento, Pitch EG and velocity limits. Added raw-preserving getters and centered-value decoding.
- Added MIDI CC0/CC32 Bank Select and Program Change handling. Each message updates only Parts whose receive channel matches (or is Omni) and whose separate Receive Bank Select/Receive Program Change switch is enabled. Updated Bank MSB/LSB and Program selectors flow into the next `routeNoteOn()` request and `Awm2VoiceMap` lookup.
- Added standard Multi Part CC state with the general Receive Control Change switch plus per-family receive gates: Modulation (CC1), Portamento Time/Switch (CC5/65), Volume (CC7), Pan (CC10), Expression (CC11), Hold1 (CC64), Sostenuto (CC66) and Soft Pedal (CC67). Volume/Pan update the documented Part fields; runtime-only controller values are retained separately and copied into each routed note request. Program Change remains separately gated, not incorrectly blocked by the general CC switch.
- This layer preserves the controller values but does not yet translate Volume/Pan/Expression/Modulation/Portamento or effect sends to SWP00 registers. The SWP00 mixer model uses its own 8-bit attenuation and interpolated pan/gain codes; the XG-to-SWP00 transfer curves still need firmware/capture evidence.
- Added `MultiModeState::routeNoteOn()`: matches the part receive channel (including Omni/off), Receive Note Message, note and velocity windows, and Note Shift. It retains both raw block payloads plus Bank/Program, volume/pan, Detune and send metadata in each fixed-capacity request. Drum Thru/Drum 1/Drum 2 are deliberately excluded from the melodic path.
- Connected Multi Part requests to `Swp00VoiceDispatcher::noteOnMultiPart()` and the existing common 32-channel allocator. The dispatcher prepares the same explicit sample/pitch/control-profile playback plan as Performance mode, retains Part index per voice lease, and provides separate Multi Part Note Off, MIDI velocity-zero adapter, sustain/deferred release and CC123 handling with 16 caller-supplied release-speed values.
- This is an executable integration path, not yet a complete CS1x Multi sound implementation. It requires explicit AWM2 sample zones, calibrated root pitch words and provenance-tagged SWP00 0x20..0x2F control profiles. XG Element Reserve is now validated against the shared 32-element budget and enforced by the Multi allocator: each new Part element is admitted only if enough idle SWP00 channels remain for every other Part's unfilled reservation. Voice ownership persists through SWP00 Release tails, so a released-but-still-sounding element continues to satisfy its owner's reserve. No active voice is stolen. Current accounting maps one AWM2 zone to one SWP00 element/channel; original multi-element voice expansion, priority/stealing rules, exact velocity-sense curves, XG Part volume/pan/send/tone-control conversion, system effects routing and Drum Setup playback remain open. No sample or control values have been invented to fill those gaps.
- Added `cs1x_multi_part_dispatcher_test` with synthetic fixtures for one/two-Part allocation, Part-indexed Note Off release, sustain, velocity-zero Note Off and CC123. Synthetic fixtures validate software wiring only, not authentic CS1x sound data.
- Added `.github/workflows/cmake-core.yml` to configure/build the C++17 core and run CTest on pushes/PRs to `main`. Tests use `assert()` for some fixture operations, so CMake now explicitly keeps assertions enabled for test targets in Release builds.
- Release C++ CI run [46686824699](https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/46686824699): build succeeded and all 13/13 CTest targets passed. Coverage includes both XG Multi Part data blocks, Bank Select/Program Change receive switches, live CC receive filtering/state propagation, end-to-end Bank/Program → AWM2 zone → SWP00 selection, sustain/Note Off/CC123 and cross-mode Performance/Multi voice-pool isolation.

- Added tests for Bank Select MSB/LSB, Program Change normalization, receive-switch rejection, invalid MIDI values, Omni broadcast and end-to-end updated Bank/Program selection resolving into the SWP00 voice-zone path. The mixed-mode test also verifies that equal MIDI channel/note pairs allocated through Performance and Multi retain separate release ownership; mode-specific Note Off/CC123 do not cut the other mode's held note.

### Multi Part Pitch Bend, Aftertouch and frame-scheduled MIDI (2026-12-01)

- Added per-Part live 14-bit Pitch Bend state (center 8192), Channel Aftertouch and 128-key Polyphonic/Key Aftertouch state. Updates obey the separate XG Multi Part receive switches at offsets 30 (Pitch Bend), 31 (Channel Aftertouch) and 34 (Key Aftertouch), and are filtered by receive MIDI channel/Omni.
- Decoded the pitch-producing Data List controls: base Part offset 23 (Bend Pitch Control, default 42 = +2 semitones), extended offset 4D (Channel Aftertouch Pitch Control) and 53 (Key Aftertouch Pitch Control). Each is centered at 40; a live pitch contribution is derived as signed semitone depth × Bend/pressure amount. The Channel/Key Aftertouch paths currently implement their documented Pitch Control contribution only; FEG/AEG/LFO control destinations at the other offsets are retained but not yet translated to SWP00.
- Each routed note request now carries its current net pitch modulation in cents. AWM2 plan stores a canonical base pitch word after root transposition/fine tune/Detune and a separate final pitch word after live modulation. Both are revalidated against the canonical source before SWP00 register writes, preventing stale or cumulatively rounded pitch words.
- Swp00VoiceDispatcher applies Bend/Channel AT/Key AT changes to already-held Multi Part voices by writing the recalculated pitch pair to each active channel's SWP00 0x34/0x35 registers. New notes inherit the current live state on Key On. A dedicated refreshMultiPartPitch() applies XG SysEx changes to current held voices after a receive-switch or Pitch Control depth edit. Ignored-by-receive-switch events also trigger a refresh so a previously active bend is removed when the relevant switch is disabled.
- Extended Swp00MidiEventQueue with 14-bit Pitch Bend, Channel Aftertouch and Key Aftertouch event payloads, strict 7-/14-bit validation and per-Part 16-entry release-speed payloads. Added renderSwp00MultiPartMidiBlock() to render up to each event's exact sample-frame offset before dispatching the MIDI event, then continue the block. The original Performance renderer explicitly rejects the Multi-only Bend/Aftertouch event types instead of silently accepting them.
- Tests now cover minimum/center/maximum Pitch Bend, channel and per-key aftertouch, each receive switch, invalid MIDI values, dynamic depth edits, receive-switch disable during a held note, startup under already-held modulation, and frame-scheduled Note On → Bend → Channel AT → Key AT → Note Off through the shared SWP00 voice pool.
- Limits: these are host-side control semantics and SWP00 pitch-register writes. Exact Yamaha firmware interrupt timing, simultaneous-note arbitration, Aftertouch filter/amp/LFO depth mapping, sample-accurate hardware latency and real-CS1x audio response still need captures/firmware evidence. The block renderer is deterministic but is not yet certified real-time-safe because the voice dispatcher still uses dynamic containers.
- Yamaha source: CS1x Data List, MIDI Data Format and Multi Part tables, official PDF: https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf (Performance/Multi Part parameter tables around printed pages 16–17 and 23–24).

- Extended the fixed-capacity MIDI queue with timestamped Control Change and Program Change events. In Multi mode, CC0/CC32 Bank Select, supported Part CCs and Program Change are applied at their queued sample-frame positions before following Note On events. The frame-renderer integration test selects Bank 63 / Program 2, changes Part Volume, starts the note, applies Pitch Bend and both Aftertouch classes later in the same block, and then releases it through timestamped per-Part Hold1.

### XG Multi Part Hold1 and partial Note Off (2026-12-02)

- Each routed Multi Part voice lease now captures its owning Part's Receive Hold1 switch, current Hold1 state and release speed. XG CC64 is applied through the general Receive Control Change switch and the dedicated Receive Hold1 switch (extended offset 3C).
- Multi Part Note Off releases each voice independently. Parts with Hold1 disabled/down=false enter the SWP00 release envelope immediately; Parts with Hold1 enabled and down=true retain their individual leases until CC64 drops below 64. Note groups retain FIFO ownership for repeated same-key events while any Part voice remains pending.
- The Multi frame renderer maps both the generic Control Change CC64 event and the dedicated SustainPedal event to the per-Part XG Hold1 path. The Performance renderer continues to use the original channel-global SustainPedal handler; the two mode semantics are not mixed.
- Channel-wide host Sustain and Part Hold1 compose: channel pedal-up releases only Multi voices whose Part Hold1 is not still engaged. Remaining Part leases stay pending until their own CC64-up. XG SysEx edits to Receive Hold1 also require/can use refreshMultiPartHold1() to reconcile pending voices and release a Part whose Receive Hold1 was disabled while held.
- Added regressions for mixed Parts on one MIDI channel (one receives Hold1, one does not), per-Part release speed, SysEx disabling Receive Hold1 during a held note, global Sustain plus independent Part Hold1, and sample-frame CC64 down/Note Off/SustainPedal-up. The generic and dedicated CC64 queue paths both use validated per-Part release speed payloads.

### XG Multi Part Sostenuto capture (2026-12-02)

- Added the XG Receive Sostenuto switch (extended offset 3E) and routed CC66 through per-Part Receive Control Change filtering.
- At the CC66 rising edge, only currently key-held Multi Part voice leases for Parts that receive Sostenuto are captured. A note started after Sostenuto is already down is deliberately not captured, matching Sostenuto's latch-at-press semantics rather than Hold1's continuous state.
- Note Off now defers a lease when either that Part's Hold1 is engaged or the lease was captured by that Part's Sostenuto. CC66-up clears the capture flag and releases only leases no longer held by Part Hold1 or channel Sustain. SysEx disabling Receive Sostenuto can be reconciled using refreshMultiPartHold1(), which now refreshes both Hold1 and Sostenuto receive state.
- CC66 uses the timestamped Control Change route in renderSwp00MultiPartMidiBlock(), so capture and release occur at the queued frame. Performance Sustain remains on the channel-global path; Multi Sustain/CC64 and Sostenuto/CC66 use the XG per-Part path.
- Tests cover mixed Part receive switches, immediate release vs captured lease, notes played after Sostenuto-down not being captured, CC66-up flushing, and timestamped CC64/CC66 sequencing. The latest CTest run must pass before this milestone is marked verified.

### XG Multi Part Element Reserve allocation (2026-12-02)

- Added the per-Part Element Reserve accessor (base offset 00) and included its value in each routed Multi Part note request.
- Both XG Parameter Change at 08 pp 00 and base-block Bulk Dump now validate the new Part reserve against the sum already reserved by the other 15 Parts. The Data List default layout is 2 for Parts 1-9 and 11-16, 0 for Part 10 (30 reserved elements total). A new value is rejected when it would make the total exceed 32.
- The Multi dispatcher maintains a fixed 32-channel ownership table. After scanning SWP00 envelope state it counts active Multi elements per owning Part, including voices already in Release. Before allocating a free channel to Part P, it keeps at least max(0, reserve[i] - active[i]) idle elements for every other Part.
- If idle channels exist but are protected by another Part's unfilled reserve, the layer reports NoVoiceDueToElementReserve; if no idle channels exist, it reports NoIdleVoice. No active channel is stolen or interrupted. Performance mode continues using its original allocator.
- When an SWP00 envelope becomes inactive, ownership is cleared; the channel can then be reused and any stale held-key lease detached. A released voice retains its Part ownership until that point, so its tail counts toward the reserve.
- Tests cover default reserve values, the aggregate 32-element cap in Parameter Change and Bulk Dump, denial when another Part's reserve is still unmet, admission of that other Part's reserved elements, and reuse accounting for Part-owned Release tails.
- Fidelity limit: the current AWM2 zone model allocates one zone as one SWP00 element. Original CS1x voices composed of multiple simultaneous elements are not yet represented as multi-element allocations, so the reservation engine currently protects the number of modeled channels/elements rather than claiming fully reconstructed original voice element counts.

### XG Multi Part Velocity Sensitivity Depth/Offset (2026-12-02)

- Implemented the Part Data List base offsets 0C (Velocity Sensitivity Depth) and 0D (Velocity Sensitivity Offset) as a 7-bit velocity curve. Raw received velocity is first tested against the separate extended Velocity Limit Low/High (6D/6E); only accepted notes are transformed.
- Host curve: `scaled = floor((receivedVelocity - 1) * depth / 64)`; `result = clamp(1 + scaled + 2 * (offset - 64), 1, 127)`. Depth 64 / Offset 64 is identity, Depth 0 produces a fixed result determined by Offset, and low/high offsets shift the curve down/up. The slope and offset displacement follow Yamaha's XG-family diagrams; floor integer division is the deterministic host-side 7-bit rounding choice and still needs comparison against a hardware capture to confirm firmware rounding.
- `MultiPartNoteRequest` now preserves both the received velocity and the transformed Part velocity. The Multi dispatcher passes the transformed velocity into `LayerNoteRequest.inputVelocity` before `Awm2VoiceMap::prepareLayerNote()`, so velocity-layer selection is performed using the part-shaped value. Layer diagnostics report received/applied velocity and the selected AWM2 zone ID.
- Tests cover default passthrough (1/64/127), Depth32, Depth0 fixed velocity, offsets below/above 64, clipping, and the fact that Velocity Limit operates on the received MIDI velocity before the curve. An end-to-end dispatcher test proves received 100 becomes 36 under Depth64/Offset32 and selects the 1..63 AWM2 velocity zone rather than the 64..127 zone.
- Fidelity limit: this change feeds velocity-zone selection and records the transformed velocity in the playback plan; it does not yet scale amplitude for a single broad velocity zone. The exact mapping from transformed velocity to CS1x element AEG/level and native SWP00 voice control writes requires calibrated voice/firmware evidence. Do not treat this layer-selection test as proof of full velocity-to-volume response.
- Yamaha references: S03 Owner's Manual, Multi Part Velocity Sensitivity diagrams (https://usa.yamaha.com/files/download/other_assets/9/326229/S03SLE1.pdf, printed p.62); QY700 Owner's Manual, Voice Edit Depth/Offset descriptions and fixed-velocity example (https://www.midimanuals.com/manuals/yamaha/qy700/owners_manual/qy700e1.pdf, printed pp.178-179); MU50 Owner's Manual, Multi Mode Depth/Offset ranges/defaults (https://manualzz.com/doc/56510343/yamaha-mu50-owner-s-manual, printed pp.55-56).


### Native SWP00 mixer register characterization (2026-12-02)

- Confirmed the actual per-channel mixer register layout in the MAME-derived core: 0x2E GLO, 0x2F PAN, 0x2A REV, 0x2B DRY, 0x2C CHO and 0x2D VAR.
- Confirmed the mixer math: GLO and each send/dry field contribute their own attenuation terms. PAN is a packed nibble pair: upper nibble controls left attenuation, lower nibble right attenuation; nibble 0 means least attenuation, nibble 15 maps to mute. The core computes 12-bit targets and interpolates GLO/PAN per sample.
- Added synthetic PCM audio regressions for monotonic GLO attenuation, hard-left PAN 0x0F, hard-right PAN 0xF0, symmetric centre PAN 0x44, and dry-path attenuation. This validates the SWP00 side only, not the CS1x firmware's XG conversion.
- Still required: capture/reverse-engineer XG Part Volume and Expression to GLO attenuation delta, XG Pan to packed PAN law, and XG Effect Send / Dry Level to the SWP00 attenuation fields. Until grounded, live CC7/CC10/send values remain in Multi state and are not written into active voice mixer registers.


### CS1x Multi Mode Reset All Controllers (CC121) (2026-12-02)

- Implemented CC121 as a channel-mode message, not an ordinary CC. It is accepted even when the Part's general Receive Control Change switch is off, provided the Part is assigned to the incoming MIDI channel (or Omni). Data value must be zero; the fixed MIDI event queue rejects any non-zero CC121 value.
- The CS1x Data List Multi Mode table is used as the reset source: Pitch Bend center (8192), Channel/Key Aftertouch zero, Modulation zero, Expression 127, Hold1 off, Portamento off, Sostenuto off, Soft Pedal off and Portamento Control source-key latch cleared.
- CS1x-specific Multi Mode exceptions are preserved: Foot Controller is explicitly marked Not reset; Volume, Pan, Reverb/Chorus/Variation Depth and NRPN/RPN settings are not reset. Portamento Time is also preserved; only Portamento Switch is turned off. Bank/Program and Part Pitch Bend Sensitivity/Fine/Coarse tuning remain untouched.
- Live reset is applied to each matching Part; the dispatcher then returns held pitch to the base SWP00 pitch registers, clears channel Sustain plus per-Part Hold1/Sostenuto, and releases any pending leases no longer held by another source. The Multi sample-frame renderer handles CC121 at its queued sample offset, so the reset takes effect before subsequent Note Off/Note On events in the block.
- Tests verify default controller values, foot-controller/portamento-time preservation, bank/program/volume/pan/send/pitch-bend-depth preservation, bypass of Rcv CC, active voice pitch reset, combined Sustain/Hold1/Sostenuto release, zero data-value validation and sample-frame sequencing.
- Primary reference: Yamaha CS1x Data List, MIDI Data Format, Channel Mode Messages, section 3-2-2 Reset All Controllers; the Multi Mode-specific table explicitly distinguishes controllers that reset from Foot Controller/Volume/Pan/FX depths that do not: https://www.manualslib.com/manual/341072/Yamaha-Cs1x.html?page=20 (also mirrored at https://www.manualowl.com/m/Yamaha/CS1x/Manual/152340?page=20).


### XG Multi Part → native SWP00 mixer calibration interface (2026-12-02)

- Added Swp00MultiPartMixerCalibration as a separate calibration layer with six independent 128-entry curves: XG Part Volume 0B → GLO 2E, Pan 0E → PAN 2F, Dry Level 11 → DRY 2B, Chorus Send 12 → CHO 2C, Reverb Send 13 → REV 2A, Variation Send 14 → VAR 2D.
- Each table is accepted only with WaveMapEvidence::DumpVerified and a non-empty provenance note. Hypothesis or schematic-only evidence is rejected because the board schematic proves register wiring, not the XG-to-register nonlinear transfer law. There are no authentic CS1x conversion curves installed in the repository yet.
- The dispatcher accepts an optional calibration pointer. On Multi Part Key On, only the tables that are actually configured override their corresponding bytes in the selected voice's 16-byte SWP00 control profile. Missing tables leave the original profile bytes unchanged. Layer diagnostics report the number of calibrated mixer bytes applied.
- Live CC7 Volume and CC10 Pan call refreshMultiPartMixer() to update active Multi Part voices. After a SysEx edit to Part Dry/Chorus/Reverb/Variation depth, the host can call the same refresh method to apply any installed tables to the already-held voices. The Multi sample-frame event renderer routes timestamped CC7/CC10 through the dispatcher when those calibrations are installed.
- Added calibration API tests for rejection of Hypothesis/SchematicVerified evidence and empty source notes, accepted DumpVerified curves, lookup/clear semantics and independent parameter coverage. Added end-to-end dispatcher tests for six raw mixer register destinations at Key On, live Volume/Pan writes, and explicit SysEx send refresh.
- Test curves are deliberately synthetic and labelled as unit-test fixtures; they are not intended for sound production. Until firmware or a register/MIDI capture establishes the six conversion tables, the emulator does not invent XG volume, pan, dry, chorus, reverb or variation scaling.
- The native SWP00 mixer semantics are independently characterized in tests: GLO/Sends are attenuation inputs, PAN is packed left/right attenuation, and native mixer output is interpolated per sample. That characterization must not be mistaken for the CS1x firmware's mapping from 7-bit XG levels.


### Global XG EFFECT1 parameter state (2026-12-02)

- Added XgEffect1State to MultiModeState for the global XG Effect1 base address 02 01 xx. It stores the 0x00..0x75 address image with a per-byte presence bitmap, so known defaults can be distinguished from parameters whose defaults depend on the selected effect algorithm.
- Routed CS1x XG Parameter Change messages (model ID 4C) at 02 01 xx into this state; XG System On resets it. Multi Part (08 pp xx) routing remains separate.
- Reverb layout: type pair 00..01; main parameters/return/pan 02..0D; extension parameters 11..16 at 10..15. Chorus: type 20..21; main parameters, return/pan and Send Chorus To Reverb 22..2E; extension parameters 11..16 at 30..35. Variation: type 40..41; ten MSB/LSB parameter pairs 42..55; Return/Pan/sends/connection/Part/controller depths 56..60; optional parameters 11..16 at 70..75.
- Validation enforces parameter boundaries and sizes, 7-bit data, Pan 1..127, Variation connection 0..1, Variation Part 0..31 or 7F (off), and Variation controller depths 1..127. Unassigned gaps are rejected, not padded. Writes validate in full before any byte is committed.
- Explicit Data List defaults are represented for Reverb HALL1 (01 00), Chorus1 (41 00), Variation Delay L,C,R (05 00), published returns/pans/sends, Variation connection/Part and controller depths. Algorithm-dependent parameter defaults remain absent, not filled with zeros as if verified.
- Tests cover all three groups, type and 14-bit Variation parameter pairs, extension/optional blocks, known defaults and reset, reserved gaps, invalid lengths and values, and non-Effect1 addresses.
- This milestone is SysEx/state parsing only. It does not program the SWP00 MEG/DSP. The exact algorithm parameter maps and audible effect routing still require CS1x firmware/register captures or measured MEG writes. The existing per-Part mixer calibration path separately requires DumpVerified 128-entry curves before applying XG Volume/Pan/Dry/Send values to SWP00 voice registers.
- Primary reference: Yamaha CS1x Data List, MIDI Parameter Change table (EFFECT 1), official PDF pages 22-23: https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf . The Yamaha-hosted Japanese Data List also exposes the full parameter table: https://jp.yamaha.com/files/download/other_assets/1/316611/CS1xJ2.pdf .

- The frame-render integration test also installs synthetic Volume/Pan curves, schedules CC7 and CC10 after Note On at two distinct sample offsets, and verifies the active voice's GLO/PAN registers and Part state reflect the exact queued values.
- Added a partial-calibration regression: when only Volume/GLO has a verified curve, the dispatcher modifies only register 0x2E; PAN, DRY, CHO, REV and VAR remain exactly as supplied by the original AWM2 voice-control profile. This prevents incomplete calibration tables from silently overwriting unverified mixer bytes.


### XG EFFECT1 Bulk Dump and CS1x Effect Type List (2026-12-02)

- Extended MultiModeState::applyXgBulkDump() to recognize global Effect1 address 02 01 xx independently of Multi Part Bulk Dump addresses.
- Accepted only the six CS1x Data List block addresses/sizes: Reverb 00/0E and 10/06; Chorus 20/0F and 30/06; Variation 40/21 and 70/06. ByteCount, exact packet length, all 7-bit payload bytes and Yamaha checksum are verified before the global effect state is changed.
- Added xgEffectTypeName() and XgEffect1State::typeName() for exact CS1x Effect Type List MSB/LSB combinations. The map covers Reverb, Chorus and Variation names plus explicit No Effect/THRU cells. Unsupported LSB cells return an empty name while the raw type bytes remain preserved.
- Tests cover all six bulk blocks, their exact lengths and main fields, extension fields, wrong size/address, checksum failure, 8-bit payload rejection and atomic failure; separate type tests cover known named types, No Effect rows and unknown LSB combinations.
- Release CI: 14/14 CTest passed at commit 53cb32ff73a9ad4b796c020b3b6271a7d03515a4. Workflow: https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/46708747426 .
- Sources: official Yamaha CS1x Data List MIDI data format and Effect1 address/size/type tables: https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf (pp. 21–23, including XG Bulk Dump checksum and Effect Type List). A separate XG Effect Default Data PDF exists, but its parameter-value matrix is scanned at too small a resolution for a reliable import in this pass; no effect-parameter defaults have been inferred from unreadable cells.
- This is still parser/state support. It does not program MEG coefficients or claim audible reverb/chorus/variation emulation. Native algorithm parameter-to-MEG mapping and routing remain open.


### XG Effect1 → SWP00 MEG exact-image calibration (2026-12-02)

- Added `Swp00MegEffectImage`, containing the native MEG control byte, 0x80 raw offset-bank bytes (64 × 16-bit registers) and 0x180 raw constant-bank bytes (192 × 16-bit registers).
- Added `Swp00MegEffectCalibration`, with up to eight profiles keyed by the complete XgEffect1State snapshot: every raw parameter byte plus its presence bit. A profile is accepted only with DumpVerified evidence and a non-empty source note. Hypothesis and schematic-only profiles are rejected. A new profile with the same exact key replaces the existing one instead of creating ambiguity.
- Applying a matched profile writes offset bytes to SWP00 0x180..0x1FF, constant bytes to 0x200..0x37F, then writes the MEG control byte to 0x04 last. If the Effect1 raw bytes or the presence bitmap differ, the profile does not match and no register is written.
- Added `Swp00VoiceDispatcher::applyMultiPartSystemEffect1()` as the host-facing entry point. It reads the current global Effect1 state from MultiModeState and delegates to the exact-state calibration bank.
- Internal SWP00 MEG datapath selection is decoded in src/swp00.cpp from `control & 0xC0`: 0x00 covers the modulation/delay family (Auto Pan, Celeste, Chorus, Delays, Flanger, Rotary Speaker, Symphonic, Tremolo, 2-band EQ); 0x40 is Phaser; 0x80 covers 3-band EQ/Amp Simulation/Distortion/Gating; 0xC0 covers Auto Wah and reverb-family Hall/Karaoke/Plate/Room/Stage. These are native DSP structures, not a one-to-one map of the full CS1x XG Effect1 Type List.
- Tests verify provenance rejection, exact key matching including presence-state changes, no writes on mismatch, full offset/constant byte readback, MEG control write order/result, replacement by exact key, dispatcher integration and clear semantics.
- No authentic CS1x Effect1→MEG register images are present in the repository. Test images are synthetic and only prove exact byte routing. Real Variation/Reverb/Chorus algorithms still require firmware extraction or hardware register capture for their complete MEG images; no XG type has been assigned to a native MEG mode by guess.


### XG Drum Setup state and Drum1/Drum2 note routing (2026-12-02)

- Added a separate XgDrumSetupState for two setups, each with 92 note slots (0D..5B) and 16 raw per-note bytes. Every field has a presence bit; absent data does not imply a zero-valued drum parameter.
- Implemented XG Drum Setup Parameter Change at 3n rr xx, exact 16-byte per-note Bulk Dump at 3n rr 00 with ByteCount/checksum/7-bit validation, scoped setup reset at 00 00 7D n, and reset of both setups on XG System On/All Parameter Reset.
- Added XgDrumNoteRequest/XgDrumNoteRouteResult and separate routeDrumNoteOn()/routeDrumNoteOff(). Part mode 2 selects Setup 1 (index 0), mode 3 selects Setup 2 (index 1). The router filters channel/Omni, Receive Note Message, Part key and velocity limits, applies Part velocity sensitivity, and preserves the per-note override bytes/presence mask.
- Explicit per-note Rcv Note On/Off zero disables that event. An absent switch remains unknown/allowed pending the base Drum Voice/Kit defaults; it is not fabricated as zero. Key Assign is exposed semantically but its exclusive/alternate voice-group scheduling is not yet implemented.
- Drum Thru Part mode is intentionally not sent to the internal drum voice route. Normal melodic Parts remain on routeNoteOn()/AWM2 voice zones; no drum part is forced through this path.
- Tests cover Setup 1/2 selection, shared MIDI-channel drum Parts, per-note Rcv Note On/Off, Key Assign, Part velocity sensitivity, Receive Note Message, channel mismatch, invalid note range and unknown defaults.
- Release CI: 15/15 passed at commit ccbd74bece536a307a1554c7c1fde005641d073e; https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/46710281882 .
- Remaining: underlying XG Drum Voice bank/program defaults and sample/velocity-zone database; true Drum Thru MIDI forwarding; Key Assign alternate-group voice handling; drum sample playback allocation and native SWP00 control image. These must be built as a drum-specific voice resolver, not a reuse of melodic AWM2 program routing.


### XG Drum Setup note playback path (2026-12-02)

- Drum Setup note-address validation is restricted to the CS1x/XG range 0D..5B for both Parameter Change and Bulk Dump; hasValue()/noteData() use the same lower/upper bounds.
- Added `Swp00VoiceDispatcher::noteOnDrumSetup()`. It consumes the existing Drum1/Drum2 per-note route result, resolves the note through the DrumSetup-specific AWM2 zone lookup, applies Part velocity sensitivity and live pitch state, applies explicitly-present per-key Pitch Coarse/Fine, Level, Pan and Reverb/Chorus/Variation overrides, then sends the prepared AWM2 playback plan to the same SWP00 32-channel allocator.
- Per-key Receive Note On filters before allocation. Receive Note Off=1 uses the normal SWP00 envelope release. Receive Note Off=0 removes MIDI key tracking but deliberately leaves the one-shot envelope and voice ownership active until the SWP00 channel naturally becomes inactive; the still-sounding drum voice therefore continues to count against its owning Part's Element Reserve.
- A single MIDI Note On that addresses both melodic and Drum1/Drum2 Parts now merges the drum leases into the newly created melodic note group. One matching Note Off is therefore delivered to all participating Parts exactly once, rather than leaving a second same-key held-note group behind.
- No Drum Setup default per-key sample, pitch, level, pan or send values are fabricated when the note record is absent. An absent override remains distinguishable from an explicitly transmitted zero; the AWM2 drum zone/kit mapping must be populated from verified ROM/voice-map evidence.
- Current Drum path supports Receive Note On/Off, per-key Pitch Coarse/Fine, Level, Pan, Reverb/Chorus/Variation and Part-level velocity sensitivity. Incoming note-addressed Drum NRPNs MSB 14..1F now write the documented per-key Data List records: 14->0B Filter Cutoff; 15->0C Filter Resonance; 16->0D EG Attack; 17->0E+0F EG Decay1+Decay2 (the same NRPN value is applied to both); 18->00 Pitch Coarse; 19->01 Pitch Fine; 1A->02 Level; 1C->04 Pan; 1D->05 Reverb; 1E->06 Chorus; 1F->07 Variation. These are state writes; native SWP00 filter/EG/mixer conversion is still not verified. Live pitch refresh rereads per-key Pitch Coarse/Fine, so Part Bend/Aftertouch/RPN and Drum Pitch NRPN updates preserve the drum's local pitch offset. Alternate Group choking and Key Assign/polyphony arbitration are not yet implemented; the fields are carried in the voice lease for the next allocator stage.
- Drum1 and Drum2 use separate XG Drum Setup indices (0 and 1) and separate AWM2 Drum Setup zone keys. The tests use synthetic Drum zones/samples and validate plumbing only, not factory CS1x kit sound fidelity.


### CS1x Multi Effect Depth controllers and Foot Controller number (2026-12-02)

- Added received MIDI CC91 Reverb Depth -> XG Part Reverb Send offset 0x13; CC93 Chorus Depth -> Chorus Send offset 0x12; and CC94 Variation Depth -> Variation Send offset 0x14 only when global Effect1 Variation Connection 0x5A is System mode (01). Insertion mode returns the explicit valid-but-ineffective status IgnoredByEffectMode and does not mutate the Part send.
- CS1x's Extended Data List has only the general Rcv Control Change switch for these effect-depth CCs; the implementation does not invent per-effect receive switches. All three are accepted as timestamped MIDI-block events through dispatchMultiPartControlChange(). When DumpVerified per-parameter mixer curves are installed, the dispatcher refreshes active SWP00 voices for Reverb/Chorus/Variation sends. With no authentic transfer curves installed, Part state still updates but no raw mixer conversion is guessed.
- CC121 does not reset the three send values, consistent with the CS1x Multi Mode Reset All Controllers table.
- Corrected the CS1x Foot Controller MIDI assignment: Yamaha's CS1x Data List explicitly transmits/receives Foot Controller on CC16; CC4 is not the CS1x Foot Controller input. The Multi parser now accepts CC16 and leaves generic CC4 unsupported. Tests cover CC16 state and sample-block handling, and explicitly reject CC4 as a substitute.
- Official source: Yamaha CS1x Data List, printed page 19, MIDI Data Format: Received Control Numbers list (CC91/93/94), controller notes describing effect send depths and reset table; official PDF https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf . Yamaha CS1x Owner's Manual also identifies CC91 Reverb, CC93 Chorus and CC94 Variation send levels: https://www.manualowl.com/m/Yamaha/CS1x/Manual/152345?page=54 .


### CS1x Multi Channel Mode note-release messages (2026-12-02)

- The sample-accurate Multi MIDI block renderer routes raw CC123 All Notes Off, CC124 Omni Mode Off and CC125 Omni Mode On to Swp00VoiceDispatcher::allNotesOffMultiPart(). All require the CS1x Data List's data value 00; non-zero values are rejected without discarding active held-note groups.
- These Channel Mode messages bypass the per-Part Rcv Control Change switch. The existing Multi release path remains authoritative, so channel Sustain, per-Part Hold1 and Sostenuto continue to defer release as documented; Release tails keep SWP00 channel ownership and Element Reserve accounting.
- Do not alias CC120 All Sound Off or CC126/127 Mono/Poly to this function. The CS1x Data List documents CC120 as All Sound Off, while Mono/Poly perform All Sounds Off; they require distinct immediate-silence / mode-change semantics.
- Added sample-accurate MIDI-block tests for all three CCs, the disabled Rcv Control Change case, Release-envelope transition and invalid non-zero data. Each uses an isolated SWP00 pool so active Release tails do not violate Element Reserve in a later case.
- Release CI passed 15/15 at commit 2d25255d694c0456ab04c2bd1ce6bdbb86f6006e; workflow: https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/46718824095 .
- Official source: Yamaha CS1x Data List, Channel Mode Messages (printed pp. 19 and MIDI Data Format pp. 20-21): CC123 All Notes Off; CC124/125 perform the same function; CC120 All Sound Off; CC126/127 Mono/Poly perform All Sounds Off. https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf .


### CS1x Multi RPN/NRPN receive and data entry (2026-12-02)

- Added per-Part RPN/NRPN selector state (RPN MSB/LSB and NRPN MSB/LSB), initialized to Null 7F/7F. Selecting RPN clears that Part's NRPN selector; selecting NRPN clears its RPN selector.
- Respects the independent CS1x Part receive switches: Rcv RPN at extended offset 36 and Rcv NRPN at offset 37. Selector and Data Entry messages for a disabled family return IgnoredByReceiveSwitch. Data Entry with no parameter selected is an accepted IgnoredNoParameterSelected event; it does not mutate any Part parameter. Unsupported selected RPN/NRPN identifiers remain distinguishable from disabled/no-selection cases.
- Implemented RPN 00/00 Pitch Bend Sensitivity (CC6, 0..24 semitones) mapped to Part Bend Pitch Control at Data List offset 23 as raw 40h + semitone count. CC96/97 increment/decrement by one semitone within 0..24 and ignore their data byte. Null 7F/7F clears selector only. CC6 changes, CC96 and CC97 refresh already-held SWP00 voice pitch registers through the normal Multi dispatcher; a live-note test verifies the register word changes from the default 2-semitone response to 12 and 13 semitones without retriggering.
- Implemented the CS1x documented NRPN MSB 01 mappings, Data Entry MSB CC6 to raw Part Data List offsets: LSB 08/09/0A -> 15/16/17 (Vibrato Rate/Depth/Delay); 20/21 -> 18/19 (Filter Cutoff/Resonance); 63/64/66 -> 1A/1B/1C (EG Attack/Decay/Release). CC38 is ignored for these MSB-only parameters; unknown NRPNs are not written to arbitrary offsets.
- RPN 00/01 Master Fine Tune and 00/02 Master Coarse Tune are recognized as selected RPNs but remain explicitly unsupported for SWP00 conversion: their scope/encoding is not yet mapped to the current per-Part base-pitch lease. No speculative cents/transpose formula is used.
- NRPN values are now correctly preserved in the Part parameter record, but their effect on the sounding voice is not yet synthesized from the native SWP00 register map. Vibrato/filter/EG-to-voice-control conversion remains open; do not claim the NRPN tests prove audible timbre changes.
- Added state tests for selector nulling, per-Part receive switches, disabled-selected data entry, Bend Sensitivity range/step bounds, eight NRPN targets, CC121 selector reset with parameter retention, and a sample-accurate MIDI block test for selector/data-entry ordering. Added active SWP00 pitch register tests for RPN Bend Sensitivity updates.
- Release CI: 15/15 CTest passed at commit b40dd917c66dfcd0032790324c81e54c307b46f6; workflow https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/46720634585 .
- Sources: Yamaha CS1x Data List, Multi Part parameter table and Received RPN/NRPN / RPN Data Entry tables: https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf (Multi Part receive switches and parameter offsets; RPN 00/00, 00/01, 00/02). Yamaha CS1x Owner's Manual Data Increment/Decrement description: https://www.manualowl.com/m/Yamaha/CS1x/Manual/152345?page=54 .


### RPN Fine/Coarse Tune integrated into SWP00 pitch (2026-12-02)

- Completed the remaining CS1x RPN tuning entries: 00/01 Master Fine Tune and 00/02 Master Coarse Tune now update independent per-Part tuning state alongside 00/00 Pitch Bend Sensitivity.
- Fine Tune stores the packed 14-bit MSB:LSB value (centre 0x2000 from 00:00 through 7F:7F). The native step is 100/8192 cent, so the implementation carries the raw delta (-8192..8191) into pitch conversion instead of rounding to integer cents. RPN Coarse Tune MSB 28..58 maps to -24..+24 semitones; 40 is zero. CC96/97 increment/decrement by one native parameter step and ignore the data byte.
- Added transposeSwp00PitchWordWithRpnTuning(): it combines Part Coarse Tune, 14-bit Fine Tune delta and live pitch modulation in the same SWP00 pitch-step ratio calculation. The tuning values are carried through MultiPartNoteRequest, LayerNoteRequest and Awm2VoicePlaybackPlan; the same conversion is used for newly prepared voices and active held-voice pitch refresh.
- CC6 (Fine/Coarse Data Entry MSB), CC38 (Fine Tune LSB), CC96 and CC97 are routed through the sample-accurate Multi dispatcher. CC121 clears RPN/NRPN selectors while preserving the actual Fine/Coarse tuning values.
- Tests cover Fine Tune centre/min/max, preservation of sub-cent raw resolution, Coarse Tune -24/0/+24 boundaries, invalid range values, increment/decrement, combined pitch ratios, sample-accurate event order, active SWP00 register updates while a note remains held, and CC121 persistence.
- Release CI: 15/15 CTest passed at commit 507319e867a1ea1a2a08ece3c424dd1859a272db (workflow https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/46722227773). The additional repository inspection workflow also completed successfully (run https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/46722227623).
- Official source: Yamaha CS1x Data List, printed page 20: RPN 00/00 Pitch Bend Sensitivity; RPN 00/01 Fine Tune range 00:00–40:00–7F:7F = -100..0..+100 cents; RPN 00/02 Coarse Tune 28..40..58 = -24..0..+24 semitones; RPN Null 7F/7F cancels selection without changing internal value. https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf#page=20 .
- Remaining Multi sound-engine gap: NRPN MSB 01 changes the correct Part parameter offsets but these Vibrato/Filter/EG parameters are not yet translated to verified native SWP00 voice-control register writes. Their state parser should not be confused with audible timbre modulation.


### CS1x Multi Channel Mode CC120 All Sound Off (2026-12-02)

- Added an explicit SWP00 envelope terminal operation, silence_voice_immediately(channel), which sets envelope level to 0xFFF and mode to DECAY_DONE. This is not a register-GLO fade and does not run the normal release ramp; SWP00 render skips the voice at the next sample because its envelope is inactive.
- The Multi dispatcher tracks the originating MIDI channel in each Multi voice owner. allSoundsOffMultiPart(channel) immediately silences every active MultiPart-owned SWP00 channel assigned to that input channel, clears its active voice ownership so the allocator can reuse the channel, and counts already-inactive stale owners separately.
- The dispatcher deliberately retains HeldNote groups and does not reset Part Hold1/Sostenuto, channel Sustain or other controller state. A subsequent Note Off still consumes the original MIDI key group; when a silent channel is reused, the old lease is detached from the prior group before Key On, so an old Note Off cannot terminate the newly allocated voice.
- The sample-accurate MIDI block processor recognizes CC120 with data byte 00 and routes it to the immediate silence method. It bypasses Rcv Control Change. Non-zero data is rejected without changing the active voice.
- CC123 All Notes Off and CC124/125 Omni Mode Off/On continue to use the normal Note Off/release path; these are intentionally not aliases for CC120. CC126/127 Mono/Poly both have All Sounds Off semantics but also change channel mode; their mode state and monophonic allocation behavior are still unimplemented and remain a separate task.
- Release CI: 15/15 CTest passed at commit 7cd5b579bdf0c53ea0e1e27315bcddbb192c1349; workflow https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/46723642112 .
- Official source: Yamaha CS1x Data List, MIDI Channel Mode Messages (printed p.20): CC120 All Sound Off immediately mutes all current sounds, whereas CC123 All Notes Off retains Hold 1/Sostenuto behavior; CC126/127 additionally set Mono/Poly mode. https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf#page=20 .


### CS1x Multi Channel Mode Mono/Poly CC126/127 (2026-12-02)

- Added CC126 Mono and CC127 Poly to the sample-accurate Multi MIDI block path. Both use the immediate SWP00 envelope terminal operation already used by CC120 All Sound Off; they do not run an ordinary Note Off/Release ramp and preserve the host HeldNote key groups so later Note Off consumes the original key state.
- Valid CC126 data is 0..16 (CS1x Data List: Mode 4, m=1); the handler writes Multi Part Data List offset 05 Mono/Poly Mode=00 to every Part receiving the source MIDI channel. Valid CC127 data is exactly 00 and writes offset 05=01 (Mode 3/Poly). The ordinary Part Rcv Control Change switch does not gate Channel Mode messages.
- Invalid CC126 value >16 and CC127 non-zero values are rejected atomically: they do not silence currently active voices and do not change Part mode. Tests cover Mono number 0 and 16, Poly data 00, invalid values 17/01, receive-channel scoping, immediate SWP00 envelope termination, preservation/consumption of the held key group, and bypass of Rcv Control Change.
- Release CI: 15/15 CTest passed at commit b884c2aa9f3eaf91964dda77d50507f7dad30212; workflow https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/46725463141 .
- Official source: Yamaha CS1x Data List, MIDI Channel Mode Messages, printed p.20: CC126 has Data 0..16 and sets Mode4(m=1); CC127 requires Data 00 and sets Mode3; both perform the same All Sounds Off action as CC120. Yamaha Multi Part table, printed p.23: address 08 nn 05 is Mono/Poly Mode (00 mono, 01 poly). https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf#page=20 and https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf#page=23 .
- Remaining gap: the raw Multi Part mode byte is tracked, but noteOnMultiPart() does not yet enforce Mode4's one-note-per-Part monophonic allocator or captured note-priority/return behaviour. Do not report full monophonic sound behaviour as implemented; the present milestone covers the incoming channel-mode protocol, immediate mute, and Data List state only.


### CS1x note-addressed Drum NRPNs (2026-12-02)

- Implemented note-addressed Drum NRPNs in MultiModeState::applyMidiControlChange(). NRPN MSB is the control parameter, NRPN LSB is the MIDI note (rr), and the matching Part's Part Mode chooses Drum1 Setup index 0 or Drum2 Setup index 1. The Part's dedicated Rcv NRPN switch gates selector/data updates; the general Rcv Control Change switch does not gate NRPN.
- Exact mapping cross-checked against the CS1x Owner's Manual p.56 NRPN table and Data List p.23 Drum Setup table: MSB 14->offset 0B Filter Cutoff; 15->0C Filter Resonance; 16->0D EG Attack; 17->offsets 0E and 0F (EG Decay1 and EG Decay2 receive the same Data Entry MSB value); 18->00 Pitch Coarse; 19->01 Pitch Fine; 1A->02 Level; 1C->04 Pan; 1D->05 Reverb Send; 1E->06 Chorus Send; 1F->07 Variation Send. MSB 1B is not assigned. Note number must be in the implemented Drum Setup range 0D..5B.
- CC6 writes the selected parameter byte. CC38 is a no-op because these Drum NRPN entries are single-byte parameters. CC96/97 step the selected value by one only when that per-key field has been explicitly supplied; no absent kit default is invented. NRPN 17 writes both decay stages atomically, as one NRPN controls both Decay1 and Decay2 even though XG SysEx can set them separately.
- Drum NRPN Data Entry updates XgDrumSetupState, and routeDrumNoteOn() carries the new values into its per-key overrides. For Pitch Coarse/Fine, active SWP00 held Drum voices now recompute the live pitch from the canonical base + current Part Bend/Aftertouch/RPN + the currently present per-key Drum Setup Pitch Coarse/Fine. Regression tests verify the live pitch register 0x34/0x35 pair changes on both Bend and a Drum Pitch NRPN change without dropping local per-key offsets.
- Tests cover all 11 NRPN MSB assignments, Drum1 vs Drum2 Setup isolation, the two-stage Decay write, Increment/Decrement, single-byte Data Entry LSB handling, invalid rr note numbers, Rcv NRPN gating, downstream Drum note routing and active SWP00 pitch refresh.
- Release CI passed 15/15 CTest at commit dbc776590185c15adc43f55bb0e9f0c15757bb74; workflow https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/46727180915 .
- Sources: Yamaha CS1x Owner's Manual p.56, NRPN MSB 14..1F table (https://www.manualowl.com/m/Yamaha/CS1x/Manual/152345?page=56); Yamaha CS1x Data List p.23, Drum Setup offsets 3n rr 00..0F (https://www.manualowl.com/m/Yamaha/CS1x/Manual/152340?page=23); Yamaha XG Reading Page section "Drum EG Decay Rate" states the NRPN updates both Decay1 and Decay2 (https://data.yamaha.com/files/download/other_assets/9/321739/read_aoyama.pdf#page=138).


### Active per-key Drum mixer refresh (2026-12-02)

- Extended refreshMultiPartMixer() for held Drum Setup voices. It reads the active held MIDI note's current Drum Setup values and maps them through the same Swp00MultiPartMixerCalibration curves used by melodic XG Parts. Only configured DumpVerified curves write registers; no synthetic/default/estimated curve is installed by production code.
- Per-key Drum Level (offset 02) overrides Part Volume -> SWP00 GLO 2E; per-key Pan (04) overrides Part Pan -> PAN 2F; per-key Reverb (05), Chorus (06) and Variation (07) override Part sends -> REV 2A, CHO 2C and VAR 2D. Dry (SWP00 DRY 2B) remains sourced from Part offset 11 because Drum Setup has no per-key Dry field. An absent per-key value falls back to its owning Part, not a guessed kit default.
- Incoming Drum NRPN 1A/1C/1D/1E/1F mark the result as requiring a mixer refresh; active Drum voices update their calibrated registers after CC6 Data Entry. Pitch-refresh is now separately flagged and only runs for pitch-affecting RPN and Drum NRPN 18/19, preventing mixer-only events from rewriting pitch or double-counting a voice update.
- Added synthetic calibration-driven tests for Drum note-on mixer profile and all five live Level/Pan/Reverb/Chorus/Variation changes. These verify the register routing and priority of per-key vs Part values; they do not claim the test curves are authentic CS1x transfer laws. Production refresh remains a no-op for any parameter without a DumpVerified calibration table.
- Release CI passed 15/15 CTest at commit 287cd610d2fe151971b6d39e9d7294d38436ebb0; workflow https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/46728174191 .


### XG Multi Mono/Poly voice allocation and last-note priority (2026-12-02)

- The dispatcher now reads Multi Part Mono/Poly Data List offset 05. Value 01 (Poly) preserves independent voice allocation; value 00 (Mono) reuses the Part's currently active SWP00 channel on each new Note On.
- Each held Mono key stores a playback snapshot containing the prepared AWM2/SWP00 sample, voice-control and pitch plan, plus its original voice lease. This forms a per-Part last-note-priority stack across the existing held-note groups.
- When the top Mono key is released, the dispatcher restores the closest older key group that is still physically held by reapplying its stored playback plan and Key On to the same SWP00 channel. A Note Off for a superseded lower key only removes that key group and cannot stop the current top note. Multiple held keys unwind in last-note-priority order.
- Sustain and per-Part Hold1/Sostenuto deferrals are checked before fallback. The previous key is restored only when the top key is actually released. Suspended snapshots are kept synchronized with RPN/Bend/Aftertouch pitch, Hold1 and dump-verified mixer values while they are inactive.
- A Poly-to-Mono transition selects the most recent active Part voice, reuses that channel for the next key and immediately silences other active voices owned by that Part after the replacement playback has been prepared and keyed on. Old key groups lose the silenced/reassigned leases so stale Note Off messages cannot affect the new Mono voice. If a silence write fails, its old lease is retained rather than orphaned.
- Tests cover one-channel takeover, last-note fallback, Note Off of a superseded key, Sustain-delayed fallback, Poly-to-Mono collapse and unchanged Poly multi-voice allocation.
- Release CI: 15/15 CTest passed at commit e0db1de3d7e3cfabde98d501647e40310412d551; workflow https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/46735352449 .
- At the time of this original Multi Mode implementation, only Portamento Switch/Time/Control state was retained. The later frame-based glide implementation and its CC65/CC121 cancellation are documented in `### XG Multi Part Portamento glide and cancellation (2026-12-15)` below.


### Same Note Key On Assign and Mono priority integration (2026-12-02)

- Implemented Multi Part Data List offset 06 in the SWP00 allocator. Value 00 (Single) reuses the currently active Part channel only when another Note On arrives for the same MIDI key; other keys remain polyphonic. Value 01 (Multi) allocates a separate SWP00 voice for each duplicate-key Note On.
- The dispatcher retains a prepared AWM2/SWP00 playback snapshot for each held melodic Part key. This snapshot supports Mono last-note priority, Single same-note key assignment and return from a Poly-to-Mono transition. Pitch/RPN, Hold1 and calibrated mixer refreshes keep suspended plans current.
- In Single same-note assignment, repeated Note Ons share one active SWP00 channel. The first corresponding Note Off consumes the older key-down group without releasing the shared sound; the final Note Off releases the active voice. Multi assignment keeps separate channels and releases each independently.
- CC120 All Sound Off immediately silences active channel voices and clears suspended priority snapshots for the affected input MIDI channel. Host held-key groups remain intact for subsequent Note Off accounting, but a lower Mono key cannot be re-keyed after All Sound Off.
- Tests cover Poly Single same-note retrigger and FIFO Note Off consumption, Multi duplicate-key independent voices, and CC120 followed by both held Mono Note Offs without fallback resurrection.
- Release CI: 15/15 CTest passed at commit 06e4acdfdabfca915001c7099b7c97282ea01f7e; workflow https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/46737430995 .



## Seller contact and public dump status (checked 2026-12-15)

Studio Supplies' official Contact page exposes a contact form and lists `shop@studio.supplies` for order-update communication. Use the contact form or verify that address on the seller's website before sending product questions: https://www.studio.supplies/contact/

The Gearspace thread specifically requesting a CS1x IC15 8-Mbit firmware dump remains at **0 replies** when checked 2026-12-15. The request is dated 2026-09-26 and explicitly distinguishes IC15 main firmware from waveform ROMs. No public IC15 binary has been located in this check: https://gearspace.com/threads/yamaha-cs1x-firmware-dump.1469082/

Next evidence action: ask the seller for the actual replacement chip's marking/package and an optional raw 1-MiB dump with checksum. Do not claim that a file exists or that the listing's V1.05 binary has been verified.
### XG Multi Part Portamento glide and cancellation (2026-12-15)

- The dispatcher already had an evidence-gated frame-based glide path; earlier status bullets saying Portamento interpolation was unimplemented were stale. It uses a 128-entry `Swp00PortamentoCalibration` curve accepted only with `DumpVerified` provenance and monotonic duration values, plus logarithmic SWP00 pitch-word interpolation.
- CC65 Portamento Switch + CC5 Time + optional CC84 source key can start a destination voice at the source Part voice's current pitch and glide it to the destination pitch over output frames. The sample-frame renderer advances one frame at a time only while a glide is active.
- Found and fixed a live-state bug: CC65 Off previously left an in-flight `PortamentoRamp` active; CC121 previously reset the Part pitch/state but could let the old ramp rewrite pitch on the next rendered frame. CC65 Off now cancels the ramp at its current pitch; CC121 cancels first and then refreshes the voice to its canonical base pitch. Mono fallback snapshots receive the canceled ramp state.
- Added dispatcher regression cases for CC65 Off and CC121 while a glide is halfway complete. Existing tests still cover source-key selection, midpoint/end interpolation, frame-accurate MIDI block scheduling and no-calibration immediate target pitch.
- Validation: C++ Core Build and Tests passed at commit `4e6124927ecbc392a7042fe2339eab2dbca5c0e1`: 16/16 CTest tests passed and 12 MU50 metadata extractor Python tests passed. Workflow: https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/49364828014 .
- Production limitation remains: no authentic 128-point CS1x Portamento Time -> output-frame curve is available. Without that table the runtime safely disables glide rather than guessing milliseconds. No new OS ROM, SWP00 register capture or Logic AU hardware validation was produced in this change.

- A second integration bug was found by adding sample-frame tests: `renderSwp00MultiPartMidiBlock()` routed CC65 directly to `MultiModeState`, bypassing the dispatcher that owns active SWP00 ramps. Added CC65 to the dispatch list so Portamento Off at a queued sample offset cancels the running lease ramp; CC121 already used that route. New MIDI block tests cover both cancellations at frame 25 of a 64-frame block.
- Final validation after the routing fix: C++ Core Build and Tests run `49365917192` passed at commit `f1f4b0e9e0a6092f00462894ec5dc06f1ffdc0a6`; 16/16 CTest passed, including `cs1x_midi_block_processor_test`, and 12/12 MU50 metadata extractor Python tests passed. Workflow: https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/49365917192.

### Performance Mode Portamento data-layout gap (2026-12-15)

- Yamaha Owner's Manual page 26 says Performance Portamento Switch is independently set per Layer, while Portamento Time is shared by all Layers.
- The strict native Performance SysEx parser currently receives a single nine-byte Common Controller block at `0x60 00 50` with one Portamento Switch (`0x57`) and one Time (`0x58`) value, plus four 41-byte Layer blocks at `0x60 0L 00` / `0x7L pp 00`. The Data List 2-4 mapping for those 41 bytes (offsets 00..28) does not list a Portamento Switch field.
- XG Multi Part extended offsets `nn 67/68` are a separate mode and must not be copied into native Performance Layer bytes by assumption. Multi Portamento is implemented; Performance glide remains intentionally unimplemented until per-Layer switch storage and common-time semantics are reconciled against real checksum-valid Performance dumps or firmware.
- Added `docs/CS1X_PERFORMANCE_PORTAMENTO_GAP.md` with the Owner's Manual/Data List discrepancy, current parser layout, and the four specific evidence steps required before implementing Performance glide.

### Performance Mode Portamento — controlled SysEx comparison tooling (2026-12-15)

- Rechecked the official CS1x Data List against the Owner's Manual. Table 2-3 documents one Common Controller block at `60 00 50`, with `0x57` Portamento Switch and `0x58` Portamento Time. Table 2-4 lists the full 41-byte Current Performance Layer block at `60 0L 00` and does not document a Portamento field. Table 2-6 gives the same field layout for User Performance Layers at `71..74 pp 00`.
- The Owner's Manual still explicitly says Performance Switch is per Layer and Time is shared across Layers. The Data List Reset All Controllers table separately specifies CC65 resets OFF in Multi Mode but ON in Performance Mode. This CC reset state is not to be confused with the stored Common Controller 0x57 value.
- Found a public SysexDB CS1x catalog listing several single-patch `.syx` files, but the FileProvider download links redirect to login. The catalog is a lead only; no SysexDB binary was downloaded or decoded in this work.
- Added `tools/compare_cs1x_performance_portamento.py` and six tests. It validates raw Yamaha CS1x SysEx framing, count and checksum; requires the seven documented Common/Layer blocks; compares Common 0x57/0x58; annotates changes in 41-byte layer blocks; and reports undocumented per-layer controller blocks such as `60 01 50` as candidates only. It does not assign hidden parameter semantics.
- Added `docs/CS1X_PERFORMANCE_PORTAMENTO_CAPTURE.md` with the precise one-change-at-a-time 1Perf capture procedure and evidence boundary. Performance Portamento remains unimplemented until a real layer-toggle-only dump difference is captured and repeated.

### Performance Mode Portamento capture analyzer added (2026-12-15)

- Added `tools/compare_cs1x_performance_portamento.py` and `tools/test_compare_cs1x_performance_portamento.py`. The analyzer splits raw CS1x SysEx streams, validates manufacturer/model, 7-bit data, 14-bit byte count, checksum, full 7-block Performance dump structure, and address-keyed packet pairs.
- It reports differences in the documented Common Controller bytes `0x57` (Portamento Switch) and `0x58` (Portamento Time), labels all changed bytes in the 41-byte layer blocks, and reports unknown per-layer extension blocks such as `60 0L 50` or `7L pp 50` as candidates only. It never assigns hidden semantics based on address alone.
- Added a controlled `1Perf` capture procedure in `docs/CS1X_PERFORMANCE_PORTAMENTO_CAPTURE.md`. Capture before/after changing only one Layer's PORTA SWITCH, repeat for all four layers, then separately change only common TIME.
- Yamaha Data List Reset All Controllers shows CC65 reset OFF in Multi Mode but ON in Performance Mode. This is a separate live MIDI controller default and is not the same as the saved Common Controller byte `0x57` (default OFF).
- SysexDB lists several CS1x single-patch SysEx files, but its FileProvider links redirect to login; no sample file was downloaded or decoded. Real hardware captures are still needed.
- Python reverse-engineering CI passed on Python 3.11 and 3.12 at commit `47607e8322fc28b0e45038a112c898775794e630`: 68/68 tests in each job. Workflow: https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/49378345670.
- No Performance voice/audio code was changed because no per-Layer Porta Switch storage has been verified. Multi frame-based Portamento and CC65/CC121 cancellation remain unchanged.

### MDK.CAB / MAME Yamaha comparison pass (2026-12-15)

- Identified MDK.CAB as a browsable MAME 0.289 ROM/machine catalogue. It indexes MU10, MU50 and QS300; it does not expose a CS1x-specific MAME machine entry or a CS1x IC15 dump in this pass.
- MU10 MAME ROM metadata confirmed: `xs289a0.ic07` is a 512-KiB Main ROM (CRC32 `6438c5a7`, SHA-1 `4c2bb0c53a756d64cf6315b85642cab3b86e39fc`), labelled Ver0.05 94-Nov-24 and loaded `ROM_LOAD16_WORD_SWAP`; `xr709a0.ic11` is a 4-MiB SWP00 ROM (CRC32 `4261c0bc`, SHA-1 `5286b933976f9e3a9ca82523b8d591b616cf9479`).
- MAME MU10 address map: Main ROM `000000–07FFFF`, SWP00 registers `400000–4007FF`, 32-KiB RAM `600000–607FFF`; SWP00-local wave region `000000–3FFFFF`. This is an emulator reference, not the CS1x physical map.
- MAME MU50 source documents BIOS alternatives v1.05 (`xr174c0.ic7`, CRC32 `902520a4`), v1.04 (`yamaha_mu50.bin`, `507168ad`) and v1.02 (`xq332e0.bin`, `6fe5bdf5`), all 512 KiB. These are MU50 H8/3003 ROMs; **MU50 v1.05 is not CS1x V1.05 / IC15**.
- QS300 MAME driver configures two H8/3002 CPUs at 16 MHz, one SWP00 and external MIDI through SCI0; its 4-MiB SWP00 region uses the same two 2-MiB ROMs as MU50, with exact CRC/SHA-1 matches. This is a second host/device comparison but the QS300 dual-CPU and memory map are not transferred to CS1x.
- Full report: `docs/MDK_CAB_MAME_YAMAHA_ROM_INDEX.md`. No ROM binaries were downloaded or added; this pass records public metadata and source declarations only.


### IC21 MSM534021B organization and Wave ROM 2 audit (2026-12-15)

- CS1x Service Manual parts list confirms IC21 = Yamaha XS291A00 / OKI MSM534021B, ROM 4M (WAVE2), qty 1. The available OKI datasheet record describes MSM534021B as 524,288 words × 8 bits, single 5.0-V supply, TTL-compatible. This confirms the device's logical 512-KiB capacity and 8-bit width; exact package pin numbers are not yet verified.
- Its 8-bit output organization is logically consistent with SWP00 MD0–MD7, but does not prove the physical data-lane wiring, MA0–MA18 order, decoder output or CE/OE polarity. IC21's SWP00 base and complete chip-select map remain unresolved.
- Added docs/CS1X_WAVE2_MSM534021B_DOSSIER.md with evidence, open hardware questions and raw-dump workflow.
- Extended tools/compare_cs1x_wave1_reference.py: IC21 audit now includes byte histogram, distinct-value count, Shannon entropy, zero/FF counts and a uniform-fill warning. All-0xFF/all-0x00 512-KiB images are tagged uniform-fill-pattern-placeholder-suspected instead of size-valid-content-not-yet-catalogued.
- Added tests for all-0xFF placeholder detection and a non-uniform 256-value test image. This is a plausibility check only; it does not certify a non-uniform dump as genuine.
- Primary evidence: CS1x service parts list https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=60 ; OKI datasheet record https://www.datasheetarchive.com/?q=msm534021b288-wordb724240 .

- CI validation for the IC21 profile change: Python reverse-engineering tools passed at run `49453156063` on both Python 3.11 and 3.12, with 70 tests in each job: https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/49453156063 .
- C++ Core Build and Tests passed after the documentation/inventory updates at run `49453305173`; the build, full CTest suite and MU50 v1.05 metadata extractor step all completed successfully: https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/49453305173 .

### IC21 exact part vs OKI family data book (2026-12-15)

- Found an indexed OCR record for the exact OKI MSM534021B: 524,288-word × 8-bit CMOS mask ROM, single 5.0-V supply and TTL-compatible. This is the source supporting IC21 logical organization.
- Cross-checked the accessible 1990 OKI Memory Data Book: it does not list MSM534021B. It lists related MSM534001A (512K×8, 32 pins, 150 ns, +5 V) and MSM534002A (262K×16 / 524K×8, 40 pins, 150 ns, +5 V). These details must not be transferred to IC21; its exact package, pinout and access time remain unknown.
- C++ `WaveRomChipAudit` now reports `distinctByteValues`, `zeroByteCount`, `ffByteCount`, `uniformFillPatternSuspected` and `uniformFillByte`. The loader still allows uniform files for diagnostics, but the C++ inventory no longer silently reports an all-FF placeholder as an ordinary loaded image.
- Added a regression test loading a 512-KiB all-FF Wave ROM 2 placeholder and checking that the audit flags it while preserving the loaded data. Non-uniform synthetic ROM tests check that normal test images are not flagged.
- Exact-part indexed source: https://www.datasheetarchive.com/?q=4031b ; family-comparator source: https://deramp.com/downloads/mfe_archive/050-Component%20Specifications/OKI/1990_OKI_Memory_Data_Book.pdf ; CS1x part identity: Yamaha service-manual parts list.
- Final C++ verification after adding `WaveRomChipAudit` content-profile fields passed at commit `dc0f001622ad7bb803e51084408a15c33c9b5547` (workflow run 49519827460): portable core built; 16/16 CTest tests passed, including `cs1x_wave_rom_set_test`; 12/12 MU50 metadata-extractor Python tests passed. Run: https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/49519827460 .


### IC21 package evidence update (2026-12-18)

- Found a distributor record for the exact base part with full orderable suffix **OKI MSM534021BGS-K**. The record describes it as a 512K×8 CMOS Mask ROM in a 32-pin plastic SOP: https://www.oemsemi.com/ic/MSM534021BGS-K/673420.html
- The CS1x service-manual BOM names IC21 only as **MSM534021B / Yamaha XS291A00**, without GS-K. Record this as a high-value package lead, not proof of the fitted physical package or pinout.
- Reviewed two related OKI datasheet comparators without transferring their pin numbers: MSM534001E is a separate 5-V 512K×8 device with 32-pin DIP/SOP/TSOP options and 4MEPROM pin compatibility; MSM534031E is a separate 3.0/3.3-V 512K×8 device with a published 32-pin DIP/SOP pin diagram. Sources: https://www.alldatasheet.com/datasheet-pdf/pdf/11207/OKI/MSM534001E.html and https://pdf.dzsc.com/MSM/MSM534031E_1249062.pdf
- Next physical task: inspect the arrived IC21's complete marking, package and pin-1 orientation before adopting any pinout. IC21 CE/OE/address wiring and its SWP00 window remain unresolved.


### CS1x arpeggiator selector catalog (2026-12-18)

- Added a typed 30-entry arpeggiator catalog to the portable core. Raw selector 0..29 maps to printed Data List row 1..30; the Yamaha default raw value 0x09 maps to Type List row 10, UpDwBOct1.
- Raw selector values 0x1E and 0x1F remain in-range 5-bit values but are intentionally returned as unnamed. The catalog does not invent the two missing pattern names or special-pattern step data.
- The cs1x_inspect CLI now prints the decoded arpeggiator name and Type List row when known.
- Added a dedicated CTest for selector boundaries, row mapping, the default selector and unknown values. The actual note scheduler, Techno/House/Bass phrase tables, velocity accents and gate timing remain outstanding and require further documentation or a real-device capture.
