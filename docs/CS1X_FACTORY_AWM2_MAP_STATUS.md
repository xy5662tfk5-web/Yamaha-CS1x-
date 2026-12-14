# CS1x factory AWM2 map: evidence inventory and remaining reconstruction

## Uploaded MU50 reference archive and factory-bank clarification

A user-supplied `mu50.zip` contains `xq057c0.ic18` and `xq058c0.ic19`, two 2 MiB SWP00 waveform ROM members. Concatenated in MAME's declared order (offsets `0x000000` and `0x200000`), the 4 MiB result matches MAME MU10 `xr709a0.ic11` exactly by CRC32 `4261c0bc` and SHA-1 `5286b933976f9e3a9ca82523b8d591b616cf9479`. CS1x IC20 is specified as the same XR709A00 / MX23C3210MC-12 part, so the MU50 pair is now a high-confidence waveform reference candidate. It is not a physical dump from a particular CS1x board.

The three 512 KiB files in `mu50.zip` are MAME's alternative MU50 CPU/firmware BIOS images in the `mu50cpu` region, not the `swp00` waveform region. The archive does not supply CS1x IC21 / XS291A00 / MSM534021B. The 4 KiB ROM in `mulcd.zip` is for the LCD controller, not the sound engine.

The supplied `CS1xEdit.zip` contains CS1x-Edit V1.24 application/help files but no Performance bank payloads. Its help documents loading/saving User Performances 1–128, Current Performance and Utility data as `.syx` or `.mid`; its Bank Compiler creates a User Bank from the existing User Bank and sends its result to the User Bank. This is a different upload from `CS1xEdit12.lha`, which does contain native editor bank files; those are documented separately below.

The factory Preset MIDI-file route is independently documented in Yamaha's CS2x SilverBook: Tool Disk folder `CS1xFact` lists `CSPreset.MID` as 128 CS1x Preset Performances (alongside `CSUser.MID` and `CSExtra.MID`). That file is not included in the supplied CS1xEdit archive. Yamaha's CS1x Data List native bulk-dump types list System Data, User Performance Common/Layer Data and Current Performance Data; it does not define a Preset-bank bulk dump. The documentation does not explicitly identify IC15 as the physical storage chip for the Preset Bank.

See [Uploaded Archives and Architecture Audit](CS1X_UPLOADED_ARCHIVES_AND_ARCHITECTURE_AUDIT.md) for the complete archive inventory and fact-check of the three Google claims.

## CS1xEdit 1.2 native bank files: factory Preset candidate

A separate user-supplied archive, `CS1xEdit12.lha` (Realtime CS1x Editor v1.2 for AmigaOS), contains four native 128-entry bank files: `default.bank`, `Preset.bank`, `User.bank` and `Extra.bank`. Do not confuse this archive with the separate `CS1xEdit.zip`, which contains the V1.24 application/help distribution but no bank payload.

The four files are each 40,576 bytes (128 × 317 bytes). Each 317-byte record is seven contiguous CS1x 0x4B SysEx messages with packet sizes 57, 32, 20, 52, 52, 52 and 52 bytes. All 512 records across the four banks pass the CS1x packet checksum checks. The source archive and per-bank digests are recorded in `Yamaha-CS1x-upload-review-full.md` / the generated performance catalog.

`Preset.bank` is a strong factory-Preset-bank candidate:
- It contains 128 ordered records, beginning with slot 0 / P001 `um Trax1`, matching the official Yamaha CS1x Preset Performance List.
- The extracted Preset-name sequence matches `Preset_Perf.PFN` 127/128 after whitespace normalization; the single noted text discrepancy is slot 2, `SinArp` in the PFN versus official `Sin*Arp` in the Yamaha Data List.
- The recorded Preset.bank CRC32 is `0A3FA776`; SHA-256 is `ebbe08e7ad5efac5bead4e9179e033cfd3df7502eecb352c031c8f00b0b96600`.

A repeatable CI scan on 2026-12-04 confirmed that this exact archive member contains 896 structurally valid CS1x bulk packets: 128 Common headers × seven packets, with all 896 checksums valid. All first ten official Data List names matched the scanned Common headers in order. The report is `td01-review/cs1x-preset-bank-scan.json` in workflow run 47333849835 (artifact 15839951749). A subsequent strict CI run (run 47334322745, commit `be274589b86d13db13bcf5fba77b9c53ce64ee3e`) passed the native C++ `cs1x_inspect` check on the extracted `Preset.bank`: `bank_records=128`, `complete=yes`, `checksum_failures=0`, and **zero** `parameter_decode=FAILED` records. The full decoded output is retained in `td01-review/preset-bank-cxx-inspection.txt` in artifact 15841076753.

The same CI artifact contains the 128 separate `Performances/Preset_Perf/*.SYX` files. A byte-for-byte comparison of each seven-packet record against the corresponding 317-byte `Preset.bank` record found 127 exact matches. The sole mismatch is slot 1 / P002: the bank has the official name `Sin*Arp`, while the separate file is named/stored as `SinArp`; the Common header differs in the name bytes and one additional parameter byte (plus the resulting checksum). The other six packets in P002 are identical. Do not normalize or overwrite this one record without an independent source.

This gives the project a much stronger 128-entry preset-data source than the previously missing `CSPreset.MID` lead. It is still an editor-distribution bank file, not a physical read of the CS1x Preset ROM and not the SilverBook `CSPreset.MID` file. Preserve the original archive/hash and keep this provenance label until compared against an instrument-side capture or another independent factory source. It contains Performance parameter SysEx, not Wave ROM data, Wave IDs or AWM2 sample addresses.

The new `tools/scan_cs1x_performance_archives.py` scans `.bank` files as well as `.syx`, `.sx`, `.mid`, `.midi` and `.bin`. It parses SMF event framing correctly, validates CS1x bulk packet length/checksum, and treats factory-name matches as search evidence rather than proof of physical ROM provenance.

## Scope

The term “factory AWM2 map” has several distinct layers. The CS1x documentation provides the voice selectors and Performance catalogue. The Preset Performance List publishes layer counts, effects and knob assignments, but not every full per-layer voice assignment. The instrument can return a selected Current Performance through the documented Yamaha SysEx bulk-dump request (outside Multi Mode). Neither source publishes the physical Wave ROM sample directory. Keep these layers separate:

1. **Voice selector catalogue:** Bank MSB/LSB, Program number, PRE voice names and XG bank names.
2. **Performance layer assignment:** bank/program, note and velocity splits, note shift, detune and layer controls.
3. **AWM2 element/sample directory:** each voice element's Wave ID/sample reference, key/velocity zones and root pitch.
4. **Physical SWP00 stream layout:** ROM chip, bus address, encoded format, loop anchor, pre-loop/loop lengths and interpolation guard.
5. **Native SWP00 per-voice registers:** calibrated envelope/filter/LFO/pitch/mix control values.

Voice selector metadata is documented for CS1x; the complete factory Performance layer assignments can be obtained from an actual unit through the Current Performance dump request. The archived edit-buffer collection is useful supporting evidence but is not itself a verified factory PRE collection. Layers 3–5 are not reconstructed for factory presets.

## What the Yamaha Data List proves

The official Yamaha CS1x Data List lists:
- PRE00–PRE03 as Preset Performance voice banks, PRE04–PRE07 as User Performance banks and PRE08–PRE11 as Additions banks;
- PRE00–PRE11 use Bank MSB 63 (0x3F), Bank LSB 0–11 and Program numbers 1–128;
- PRE12 uses MSB 63, LSB 12 and six named factory drum kits at Programs 1–6;
- XG Normal Bank 0 and named alternative banks with 1-based Program numbers;
- XG Normal Bank 0 publishes an `EL` field for all 128 Program numbers; the catalog records 76 one-element and 52 two-element voices.
- The Data List also publishes independent `EL` values for named alternative entries in the Bank 0–24, 25–40 and 41–71 tables; the project now transcribes and tests every alternative selector currently represented in its named-voice catalog. The complete alternative-bank table matrix is still broader than the current C++ name catalog.
- PRE00–PRE12 do not publish the XG `EL` field. The Preset Performance List separately publishes a `Layers` count for each listed factory Performance; this is the number of Performance layers, **not** the number of AWM2 elements inside each selected voice. These fields are not interchangeable.
- The MIDI Data Format documents a `CURRENT PERFORMANCE` native bulk-dump request: `F0 43 2n 4B 60 00 00 F7` (Model ID 0x4B, base address `60 00 00`, with `n` matching the MIDI Device Number). The address table lists Current Performance Common at `60 00 00` and its four layer blocks at `60 01 00` through `60 04 00`. A request to the Current Performance base returns the seven-packet edit-buffer snapshot accepted by the existing parser: three Common packets and four 0x29-byte Layer packets. The unit transmits Current Performance Data only outside Multi Mode. This gives a practical instrument-side capture path for recovering selected PRE Performance parameters/layer assignments: select one factory Performance, remain in Performance Mode, send the native bulk-dump request, and save the raw MIDI OUT reply before parsing. `tools/make_cs1x_current_performance_request.py` generates the exact request; see `docs/CS1X_SYSEX_FORMAT.md`.
- the PRE12 drum assignment table, including the Capital drum-note names and kit-specific substitutions;
- the XG and TG300B drum voice/kit lists.

The project's `docs/CS1X_VOICE_BANK_MAP.md` already catalogs PRE voice names, categories, XG Normal Bank 0, documented alternative-bank names and the six PRE12 kit names. Its metadata is exact at the selector/name level; a valid name does not imply a waveform address is known.

Official Yamaha source:
- CS1x Data List: https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf
- ManualsLib Data List page 14 (PRE12 drum assignments): https://www.manualslib.com/manual/341072/yamaha-cs1x.html?page=14
- CS1x Owner's Manual, Bank selection and PRE voice-bank conversion table: https://www.manualslib.com/manual/196672/Yamaha-Cs1x.html?page=38

## Existing Current Performance capture collection (separate from factory ROM data)

The repository already contains uploaded CS1x Editor and Performance SysEx collections. The strict catalogue build in workflow run 47290935201 (artifact ID 15818679024, commit `f8292265905a53cace31340ee0b7f084c08ab52f`) scanned 1,022 files and found 226 page-0x60 Current Performance candidates. Of these, 181 complete seven-packet snapshots pass all Yamaha checksums; 45 are rejected (36 checksum-invalid and 9 structurally invalid). The strict set contains 724 Layer rows, 475 enabled Layer rows, 321 distinct 41-byte Layer payloads, 247 distinct Bank MSB/LSB/Program selectors and 87 unique source SHA-256 hashes. Multiple files are byte-identical copies under different archive paths.

This is a useful real-format Performance/layer dataset, but it is an editor/user Performance collection, not a verified factory PRE bank or sound ROM dump. Its selector/range rows can be used for parser/runtime regression and as leads for instrument-side comparison. Do not promote them to a factory preset list without confirming provenance, and do not infer sample IDs or AWM2 element counts from the layer records.

The new [Current Performance capture catalogue](CS1X_CURRENT_PERFORMANCE_CAPTURE_CATALOG.md) documents this evidence boundary. The workflow runs `tools/build_cs1x_current_performance_catalog.py` to regenerate a strict JSON report and layer CSV from the extracted archive. The detailed source records retain packet bytes, checksum status, hashes, and the original 41-byte Layer payload.

## What the Service Manual proves

- SWP00 is the TC170C120SF-003 tone generator.
- SWP00 provides MA0–MA23 as a 24-bit Wave Memory Address Bus and MD0–MD7 as an 8-bit Wave Memory Data Bus.
- The DM board contains separate Wave ROMs: IC20 / XR709A00 / MX23C3210MC-12 (32 Mbit, 4 MiB) and IC21 / XS291A00 / MSM534021B (4 Mbit, 512 KiB).
- The DM circuit sheet shows the sound ASIC, both Wave ROM devices and decoder IC9 in the same sound-memory section.

The component pinout of IC20 is exact from the Macronix MX23C3210 datasheet and is coded/tested. For IC21, the exact-marking OKI MSM534021B indexed description confirms 524,288 × 8 organization, a single 5.0-V supply, TTL compatibility and asynchronous I/O. In addition, the CS1x DM schematic now provides the direct 32-terminal terminal map for IC21 (A0–A18, D0–D7, CE, OE, VCC, VSS), which is encoded and tested separately from the related MSM534001E comparison table. The physical package outline/lead geometry, pin-1 orientation, CE/OE active polarity and all board net connections remain unresolved.

## What is *not* in the Data List

The Data List does **not** specify:
- a mapping from those element counts to their actual Wave IDs; the Data List's `EL` value is not a Wave ID or a sample address;
- a Wave ID-to-IC20/IC21 offset table;
- per-element sample addresses or encoded byte lengths;
- PCM16/PCM12/PCM8/compressed-8 choices for each factory voice element;
- loop-anchor addresses, pre-loop sample counts or loop lengths;
- root keys calibrated to SWP00 pitch words;
- factory per-voice raw SWP00 register profiles 0x20–0x2F;
- the physical MA-to-ROM address wiring or IC9 chip-select decode.

Consequently, bank/program names and PRE12 note assignments cannot be converted into playable sample zones by themselves.

## Cross-model material: useful but not CS1x factory data

The local `tools/mu10_reference_parser.py` extracts a complete MU10-only reference chain: bank family → program → normal voice record → element key/velocity zone → Wave ID → sample-set reference. It also extracts MU10 drum voices, kits and SFX links. This is valuable for understanding Yamaha/SWP00 data structures, but those offsets and records remain `MU10_REFERENCE_ONLY`; they must not be copied into the CS1x production bundle without a CS1x-specific dump or independent corroboration.

## Multi-element runtime status (updated 2026-12-04)

The Data List EL field is exposed as `VoiceResolution::elementCount` for XG Normal Bank 0 and for documented alternative selectors represented in the named-voice catalogue. PRE Performance selectors do not publish the same EL field.

The runtime implementation now supports grouped AWM2 elements rather than only describing them:

- `Awm2VoiceZone` and `Awm2VoicePlaybackPlan` retain the zero-based `elementIndex` (0–3).
- Runtime Bundle V3 adds a final `elementIndex` field to each `voices.psv` record. V2 remains backward-compatible and loads existing rows as element 0.
- `Awm2VoiceMap::prepareLayerNotes()` resolves the matching key/velocity zone independently for each element, rejects overlapping zones within one element, and returns the selected elements in ascending element order.
- Performance `Swp00VoiceDispatcher::noteOnInto()` reserves one inactive SWP00 channel per matching element, validates every selected sample/pitch/control plan before issuing Key On, and retains all element leases in one held-note group.
- Performance Note Off, sustain release and live Pitch Bend operate on each element lease in the group. Synthetic dispatcher regressions now cover independent key/velocity splits across two elements, all four simultaneous elements on four distinct channels, grouped Note Off and Sustain release, and live Pitch Bend on both elements.
- The runtime bundle loader uses the documented EL count as a completeness gate for selectors where Yamaha publishes it. For example, XG Bank 0 Program 3 requires zones for element 0 and element 1; a bundle missing either is rejected before it can replace the live session.
- Failure-path tests confirm that a two-element voice does not partially key-on when only one channel is free or when a later element lacks a required SWP00 control profile. A prepared real-time grouped Note On/Off path also has a zero-heap-allocation regression.

These are verified software capabilities, not factory voice data. No genuine CS1x factory AWM2 element/sample zones, Wave IDs, ROM offsets, root-pitch words or measured 0x20–0x2F control profiles are populated yet. PRE selector element counts remain unverified where Yamaha does not publish EL. Synthetic fixtures validate dispatcher plumbing only and must not be presented as original CS1x sound mappings.

## Reconstruction plan

1. Complete the DM board pin-to-net trace for SWP00 MA/MD, IC9 decode, IC20 BYTE/CE/OE and IC21 address/CE/OE.
2. Obtain or create lawful, provenance-recorded binary reads of IC20 and IC21; record size, CRC32, SHA-1 and SHA-256 independently.
3. Compare IC20 against the same-part-number MU10 XR709A00 reference before treating bytes as identical. Keep IC21 separate.
4. Capture the Current Performance SysEx dump for each required factory PRE Performance from the physical CS1x (Performance Mode, not Multi Mode) to recover its actual layer settings and bank/program assignments. Separately recover the CS1x host voice/sample directory from a lawful IC15 firmware dump or an instrument-side memory/trace capture; identify the parser structure through pointer bounds, repeated records and cross references, not by importing MU10 offsets.
5. Resolve each CS1x voice element to Wave ID/sample offset, format, key/velocity zones, attack/loop span and root pitch; validate against the two physical ROM images and the explicit SWP00 bus map.
6. Recover the SWP00 16-register voice profile and release behaviour for each required voice family; cross-check against original CS1x audio captures.
7. Populate `runtime.ini`, `wave_windows.psv`, `samples.psv` and `voices.psv` only with `schematic_verified` or `dump_verified` evidence. Hypothesis-only profiles remain blocked by the normal runtime loader.

Until those inputs exist, the runtime must continue to display/use the clearly labelled Audition Tone fallback. No synthetic or MU10-derived sample table should be presented as an original CS1x factory map.

## Runtime EL completeness gate (2026-12-04)

The runtime bundle loader now consults the CS1x selector catalogue for any documented Yamaha Data List EL count. For each active Performance layer with a known count, it requires at least one runtime voice zone for every zero-based element index from 0 through EL - 1. A bank/program match with only element 0 is no longer accepted as a complete voice when the Data List says the voice has two elements. PRE Performance selectors remain presence-checked only because the Data List does not publish their per-selector AWM2 element count.

This is a metadata completeness gate, not a claim that a bundle's sample IDs, root pitch words or SWP00 register profiles are factory-authentic. Those fields still require independent schematic_verified or dump_verified evidence. The runtime-session tests now exercise XG Bank 0 Program 3 (EL=2), verify that the complete two-element bundle loads, and verify that removing element 1 causes the loader to reject the bundle before live state is committed.


## Factory Preset bank layer selectors (verified against the 128-slot SysEx bank, 2026-12-11)

The 128 factory Performances were re-read at the actual seven-packet layer level, not just from their names and layer-count summary. Every active layer selector is a CS1x PRE bank selector:

- Bank MSB is always 63 (0x3F).
- Bank LSB equals the zero-based layer index: layer 0 uses PRE00/LSB 0, layer 1 uses PRE01/LSB 1, layer 2 uses PRE02/LSB 2, layer 3 uses PRE03/LSB 3.
- Program Change equals the zero-based Performance slot. In the one-based Yamaha Data List convention, each active layer therefore selects Program Number = Performance slot + 1.
- Active layers are always a contiguous prefix beginning at layer 0; there are no gaps such as layer 0 disabled while layer 2 is enabled.

| PRE bank | LSB | Active layer references | Programs |
|---|---:|---:|---|
| PRE00 | 0 | 128 | 1–128 |
| PRE01 | 1 | 111 | subset of 1–128 |
| PRE02 | 2 | 51 | subset of 1–128 |
| PRE03 | 3 | 24 | subset of 1–128 |
| **Total** | | **314** | |

The 128 Performance layer-count distribution is 17 one-layer, 60 two-layer, 27 three-layer and 24 four-layer Performances. The 314 active layer references have zero bank/program/layer-index mismatches.

### Seven missing PRE catalogue entries corrected

A cross-check between those 314 active selectors, the existing C++ PRE catalogue and Yamaha's Data List pages 12–13 found seven voice-name rows that the previous transcription had omitted. They have now been added to src/voice_map.cpp and are covered by voice-map tests:

| PRE bank | Program | Category | Data List voice name |
|---|---:|---|---|
| PRE01 | 24 | Sc | Minora B |
| PRE02 | 24 | Sc | Minora C |
| PRE01 | 27 | Sc | Quadra B |
| PRE01 | 28 | Sc | DstArp B |
| PRE01 | 68 | Ld | OldMni B |
| PRE01 | 85 | Pf | Hard B |
| PRE02 | 93 | Pd | AnglSt C |

After these additions, the catalogue covers every active PRE00–PRE03 selector used by the verified factory Performance bank. Extra catalogued PRE01/PRE02 cells remain valid even when no factory Preset Performance references them.

### What this establishes — and what it does not

The MU50 XG Normal Bank 0 program map is **not** the bank map used by the factory CS1x Performance layers. The factory bank selects MSB 0x3F / LSB 0–3 (PRE00–PRE03); the MU50 XG voice selectors are MSB 0x00 and XG LSB values. SXG-Create-NF's MU50 decoder is therefore valuable for common SWP00/Wave ROM/sample descriptors, but it must not be used to replace the CS1x PRE bank voice definitions.

The PRE voice names and bank/program selectors are now resolved, but Yamaha's Data List does not publish each PRE voice's AWM2 element count, Wave IDs, sample offsets, key/velocity zones or SWP00 register profile. Those remain the main missing audio map and require CS1x IC15 firmware analysis or a controlled register capture. IC20 Wave ROM identity/candidate data alone does not provide the missing host-side PRE voice-to-Wave-ID directory.

Source: Yamaha CS1x Data List, “Voices for Performances (Bank PRE 0–11),” pp. 12–13:
https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf#page=12


PRE01 Program 93 is also normalized to category Pd (it had previously been labelled Or); PRE02 Program 93 is the distinct AnglSt C variant. Both labels now match the official table.


## IC15 main ROM requirement for the missing PRE AWM2 map

The Yamaha CS1x service manual identifies the host CPU as H8/3002 (IC11, HD6413002FP16) and the main program ROM as IC15, marked 272AV*** / XR725C00, 8 Mbit (1 MiB). This is separate from IC20 (32-Mbit Wave ROM 1, XR709A00) and IC21 (4-Mbit Wave ROM 2, XS291A00). The factory Performance bank and Wave ROMs therefore cannot, by themselves, reveal the host-side PRE00–PRE03 voice-to-element/Wave-ID directory.

A public search on 2026-12-11 did not locate a verified XR725C00/CS1x IC15 binary. A forum thread specifically requesting a CS1x H8/3002 firmware dump was found but had no replies at the time of review. This is not proof that no dump exists; it means we should not invent the missing PRE map from MU50's XG Bank 0.

The H8 disassembler now includes a generic 1-MiB H8/300H Advanced-mode input profile for a future user-supplied IC15 dump. It records the actual file hash and accepts either raw or 16-bit word-swapped byte order; it does not claim that the image identity or byte order is already verified.

Source: Yamaha CS1x Service Manual, circuit/parts diagrams (IC11, IC15, IC20 and IC21):
https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=52


## Archive payload cross-check update — 2026-12-11

The strict Current Performance collection was compared with the recovered factory Preset bank. 52 of 314 factory PRE selectors have an active Current-snapshot archive example (16.56%); seven active 41-byte layer records across six selectors are byte-identical. This validates only the layer payloads. It does not infer Wave IDs or AWM2 elements. See [CS1x PRE layer payload cross-check](CS1X_PRE_LAYER_PAYLOAD_CROSSCHECK.md); the `inspect-assets.yml` workflow now regenerates the report on every relevant asset or tool change.


## Expanded factory PRE selector coverage — 2026-12-11

The full Performance Library archive was added to the factory-layer comparison. Eleven non-factory 128-slot banks yield 1,188 unique 317-byte records after SHA-256 deduplication and 2,512 active layer references. Together with strict individual Current Performance captures, 226 of the 314 factory PRE00–PRE03 selectors are now represented (71.97%); 88 still lack archive examples. There are 14 exact 41-byte factory layer payload matches across 13 selectors. This improves validation of the selector/layer parser, not the AWM2 Wave ID map. See [CS1x PRE library coverage](CS1X_PRE_LIBRARY_COVERAGE.md).


## PRE voice-map reconciliation — 2026-12-11

The full archive audit exposed 62 selectors that were not classified by the earlier PRE map. The official Data List identifies two as omitted named voices (PRE04/21 `SwepnRn A`, PRE05/21 `SwepnRn B`) and the other 60 as cells marked No Sound. Only five of those silent selectors occur in enabled-layer evidence; the other 55 occur only in muted/unused layer records. The resolver has an explicit `NoSound` status for all 60 cells. PRE12 (LSB 12) is recognized as the documented six-kit drum bank; two LSB 127 active selectors remain outside the documented PRE range. Active-only accounting now covers 848 PRE00–PRE12 selectors: 843 named, five No Sound, zero unresolved. This still does not supply AWM2 Wave IDs or sample addresses.


## PRE layer-parameter variation — 2026-12-11

Across 831 archived active layer rows for the 226 factory PRE selectors represented in the archive, there are 783 unique 41-byte payloads; 136 selectors have multiple payload variants. Reverb Send, Chorus Send, Volume, Filter Cutoff and Resonance are the five most commonly varying fields within the same PRE selector. This confirms Performance-layer overrides, not changes to the voice's AWM2 sample map. See [CS1x PRE layer parameter variation](CS1X_PRE_LAYER_PARAMETER_VARIATION.md).


## Active-layer evidence correction — 2026-12-11

The individual Current Performance snapshot audit now filters out layers with Receive Note/Mute byte 0x16 disabled. Its active-only intersection with the 314 factory selectors is 52/314 (16.56%), with 156 active layer rows and seven exact factory payload matches across six selectors. The full-bank archive covers 209 selectors; 17 additional selectors from active Current captures bring the combined coverage to 226/314 (71.97%). This correction changes the Current-only statistic, not the combined factory coverage.


Current snapshot audits now exclude disabled layer records from voice-usage evidence. This leaves 52 active Current-snapshot/factory overlaps (156 active layer rows); full-bank archives cover 209 factory selectors and the combined active-source coverage remains 226/314 (71.97%).


The archived layer inventory contains 60 referenced empty cells, but only five are enabled in the collected Performances. This distinction prevents silent/muted layer placeholders from inflating active voice coverage while retaining explicit No Sound classification for the runtime.
