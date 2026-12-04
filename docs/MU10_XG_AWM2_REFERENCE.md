# MU10 XG/AWM2 table reference (cross-model only)

## Purpose and evidence boundary

The MU10 is a useful Yamaha SWP00 comparison platform because MAME maps a 4-MiB waveform image into its SWP00 region, and the MU10 Wave ROM 1 file is marked XR709A00, the same Yamaha part number listed for CS1x Wave ROM 1. The MU10 firmware and descriptor layout are **not** asserted to be the CS1x firmware format or the CS1x factory voice map.

This note records a reproducible reference layout from the open-source TaleTN/MUTable source. The parser added to this repository accepts a local MU10 firmware image only, identifies it by fingerprints when it matches MAME, and exports the documented table records. It does not download, patch, or redistribute ROMs.

## MU10 source files and identities

The current MAME MU10 driver defines:
- Main CPU firmware: `xs289a0.ic07`, 0x80000 bytes (512 KiB), CRC32 `6438C5A7`, SHA-1 `4C2BB0C53A756D64CF6315B85642CAB3B86E39FC`.
- SWP00 waveform ROM: `xr709a0.ic11`, 0x400000 bytes (4 MiB), CRC32 `4261C0BC`, SHA-1 `5286B933976F9E3A9CA82523B8D591B616CF9479`.

MAME labels the 4-MiB SWP00 image as data from the MU10 ROMs grouped into one ROM. The 4-MiB XR709A00 part identity is a direct comparison candidate for the CS1x IC20 chip; the separate 512-KiB MU10 firmware file is **not** the CS1x Wave ROM 2 (XS291A00 / IC21).

Sources:
- MAME MU10 ROM declarations: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu10.cpp#L188-L196
- TaleTN/MUTable MU10 table offsets and record layouts: https://github.com/TaleTN/MUTable/blob/main/mu10.cpp
- TaleTN/MUTable overview and supported extraction model: https://github.com/TaleTN/MUTable/blob/main/Readme.md

## Firmware normalization and fixed table locations

MUTable's `read_firmware()` loads a 512-KiB MU10 firmware image and swaps bytes within each 16-bit word before inspecting its data tables. The parser in this repository performs that same word swap in memory; it never writes the normalized bytes back over the input.

Offsets below refer to that normalized firmware buffer:

| Table | Offset | Count | Record size | End (exclusive) |
|---|---:|---:|---:|---:|
| Normal voice records | `0x246FA` | 743 | Variable | — |
| Drum voice records | `0x42A12` | 353 | 30 bytes | — |
| Sample descriptors | `0x46A70` | 1,141 | 16 bytes | `0x4B1C0` |
| Sample-set reference words | `0x4B1C0` | 247 | 2 bytes | `0x4B3AE` |
| Drum bank selectors | `0x42890` | 3 × 128 | 1 byte | `0x42A10` |
| Drum voice records | `0x42A12` | 353 | 30 bytes | `0x45370` |
| Drum kits | `0x45370` | 23 × 128 | 2 bytes/note | `0x46A70` |
| SFX voice references | `0x4E324` | 87 | 4 bytes | `0x4E480` |

The sample-descriptor table ends exactly where the sample-set reference words begin. The reference words are emitted as raw big-endian 16-bit values. Their final semantic relationship to Wave IDs is not inferred by this parser.

MUTable documents normal voice records as a 10-byte header followed by one or two 80-byte elements. The parser now walks all 743 variable-length records, preserving the voice name/level and decoding each element's 7-bit Wave ID (MSB/LSB), key range, velocity range, selected LFO fields, note shift and detune.

The bank lookup chain is also decoded from the MU10 firmware layout:
- Program bank table at `0x3D600`: 71 banks × 128 programs × 2-byte big-endian voice reference. MUTable shifts each word left one bit to form a byte offset **relative to the start of the normal-voice table**, not an absolute firmware address.
- Three bank-family lists at `0x41D00`: 128 program-to-program-bank selectors for each of TG300B, XG and SFX.
- For each family/program pair, the parser resolves the selected program-bank entry against each parsed voice's table-relative offset, then reports the absolute firmware location separately.

Each parsed voice element is linked to its Wave ID's raw 16-bit sample-set reference word. This preserves the MU10 relationship **family → program → normal voice → element → Wave ID → sample-set reference**, without assuming the reference word is a CS1x sample index.

The MU10 drum tables are also decoded separately:
- Three drum-bank selector maps (TG300B, XG, SFX) each contain 128 Program → Drum Kit selectors.
- The 23 Drum Kit records each contain 128 big-endian note references. The parser preserves the raw drum-voice offset and emits a **candidate** record index only when the value is an in-range multiple of the 30-byte drum-voice record size; the raw offset is the authoritative field.
- Each 30-byte Drum Voice record contains pitch, level, Alternate Group, pan/effect sends, Key Assign, Receive Note On/Off, filter/amp-EG controls and an SFX voice number. SFX number `0xFFFF` selects the embedded drum sample block; values 0..86 reference the 87-entry SFX table.
- Embedded drum sample metadata contains Attack length, Loop length, a 22-bit-effective Wave ROM address (the top two bits are masked by MUTable's extractor), format/loop-fraction or DPCM controls, and pitch fine/coarse values.
- The 87 SFX table entries store absolute normal-voice firmware addresses; the parser resolves them to normal voice records and names when the address is inside the known MU10 normal-voice table. Drum Voice records carrying an SFX number also receive the resolved normal-voice record index and name.

This is MU10 structure only. The drum-kit note offsets and SFX voice mapping are not asserted to match the CS1x Drum Setup tables or its factory kits.


## MU10 sample descriptor (16 bytes)

The field layout transcribed from MUTable's `print_samples()` table is:

| Byte(s) | Field | Interpretation |
|---|---|---|
| 0 | Attenuation | Raw attenuation parameter |
| 1 | Pitch coarse | Signed 8-bit semitone offset |
| 2 | Pitch fine | Signed 8-bit cent offset |
| 3 | Reserved | Unused in the MU10 reference table |
| 4–5 | Attack length | Big-endian sample count |
| 6 | Reserved | Unused in the MU10 reference table |
| 7–8 | Loop length | Big-endian sample count |
| 9–11 | Loop point address | Big-endian 24-bit address in the MU10 4-MiB Wave ROM |
| 12 | Sample control | Top two bits select format; lower six bits hold format-specific fraction/DPCM controls |
| 13 | Unknown | Retained raw |
| 14 | Note limit low | Raw lower key limit |
| 15 | Note limit high | Raw upper key limit; MUTable notes 0xFF as an all-notes sentinel |

The MU10 sample-control high bits are described as: 1 = 12-bit, 2 = 8-bit, 3 = DPCM. Code 0 is retained as unknown. For PCM formats the low six bits are the loop fraction; for DPCM, bits 2–4 are the scale code and bits 0–1 the offset code. The parser preserves the raw byte and exports those subfields separately without pretending the same low-bit interpretation applies to all formats.

The 24-bit loop point is a MU10 SWP00 waveform address. It is not automatically a CS1x SWP00 bus base or a CS1x IC21 chip-select address. Likewise, attack and loop lengths are sample counts; translating them into encoded byte spans requires the selected sample format.

## What the new local parser does

Run with a locally obtained MU10 firmware file:

```sh
python3 tools/mu10_reference_parser.py /path/to/xs289a0.ic07 \
  --json-report ./mu10-reference-tables.json

# For a smaller report containing hashes and table layout only:
python3 tools/mu10_reference_parser.py /path/to/xs289a0.ic07 \
  --summary-only --json-report ./mu10-reference-summary.json
```

The tool:
- requires exactly 512 KiB;
- calculates CRC32, SHA-1 and SHA-256 on the raw input;
- compares CRC32/SHA-1 with the published MAME MU10 firmware identity;
- performs the same 16-bit word swap as MUTable for table parsing;
- reports cross-reference statistics: parsed voice/elements, resolved bank/program pointers, Wave IDs outside the sample-set table, sample-format counts, embedded drum samples and resolved SFX pointers;
- exports 743 variable-length normal voices, 71 program banks, three melodic bank-family maps, three drum-bank maps, 23 drum kits, 353 drum voices, 87 SFX voice references, 1,141 sample descriptors and 247 raw sample-set reference words;
- resolves MU10 bank/program entries to normal voices, then maps each voice element's Wave ID to its sample-set reference word;
- records the model scope as `MU10_REFERENCE_ONLY` and leaves the target model unset;
- refuses to overwrite the source firmware, including when the report path is the same file.

Regression coverage checks the word swap, big-endian fields, signed pitch, the four sample-format codes, normal voice records with one/two elements, relative bank/program offsets, the voice/Wave ID/sample-reference chain, drum voice embedded sample controls, drum kit note offsets, SFX pointer resolution, table boundaries, output scope and input-file safety.

## MU10 sample byte windows (new extraction cross-check)

The descriptor's 24-bit address is treated by MUTable as the **loop-point byte address** in the 4-MiB Wave ROM. The attack portion is read immediately before that point. MUTable's extractor uses these byte-address calculations:

- 12-bit packed PCM: pre-loop byte offset is `(attack_samples >> 1) * 3`; two samples occupy three bytes. For the extractor's `attack + loop + 3` sample reads, the exact byte footprint is `(sample_count // 2) * 3 + (2 if sample_count is odd else 0)`.
- 8-bit PCM and DPCM: pre-loop byte offset is `attack_samples`; each extracted sample consumes one byte.
- The three extra samples are retained in the reported window because the reference extractor reads them as guard/interpolation data. They are not included in the published attack/loop lengths.

The parser now reports, for each MU10 sample descriptor and each embedded drum sample, the loop point, attack pre-roll in bytes, start address, end-exclusive address, payload byte count and range status (`in_range`, `underflow`, `overflow`, `empty` or `unsupported_format`). Summary statistics count the in-range and invalid windows. This flags descriptor windows that fall outside the documented 4-MiB MU10 Wave ROM address region without silently clipping invalid addresses. The current parser computes bounds only; it does not yet open, hash, decode or compare the bytes of a supplied Wave ROM image.

The same byte-window arithmetic is based on the *MU10 reference extractor*, not an independent hardware trace. It does not prove CS1x IC20/IC21 chip-select mapping, address translation, or byte-layout equivalence. In particular, keep the 22-bit drum-sample address and 24-bit melodic descriptor address in their original model-specific fields.

### Wave ID → sample descriptor is still unresolved

The open MUTable source does **not** decode the 247-entry Sample Sets table for MU10. Its `print_sample_sets()` routine prints each 16-bit value as a numeric value, while `extract_samples()` walks all 1,141 descriptors by record index and writes files named from that descriptor ordinal (`sample_00000.wav`, etc.); it never consults Wave ID when choosing a descriptor. Therefore the MU10 parser keeps each 16-bit Sample Set word as `raw_reference_word` and reports both an ordinal candidate and a 16-byte-offset candidate. It does not automatically select either interpretation.

A crucial new cross-model result is now available from **three real MU50 firmware images in the supplied `mu50.zip`**: `xq332e0.bin`, `yamaha_mu50.bin` and `xr174c0.ic7`. After the word-swap used by MUTable, the 1,141 × 16-byte Sample Descriptor table and the 247 × 2-byte Sample Sets table are byte-identical across all three images. In every image:
- Sample Descriptor table begins at 460,774 (`0x707E6`) and ends at 479,030 (`0x74F36`), exactly where Sample Sets begins.
- Wave IDs 0–245 contain strictly ascending, 16-byte-aligned relative byte offsets into that 18,256-byte descriptor array. Dividing each raw word by 16 gives the descriptor start index for that Wave ID.
- Wave ID 246 contains `0x4750` (18,256), exactly the byte size of the descriptor array. It is an end-of-table sentinel, not a live sample set.
- The 246 live Wave ID ranges partition all 1,141 descriptors. Every one of their descriptor groups has note limits covering MIDI notes 0–127 without gaps or overlaps; group sizes range from 1 to 72 descriptors (two groups contain 72).
- The 743 normal voices contain 1,184 elements and use 186 distinct Wave IDs (2–245); no voice references sentinel Wave ID 246.

The descriptor-array SHA-256 is `9969EF15C87C84EB0C63AB7E02D582288F45C71349E20A74E90046D32B275887`; the Sample Sets SHA-256 is `3865083FAC70EE9A7DA01E5F8B2C42A7C0A32D8FECEBEDBE90B0FE8BD34B9659` in all three images. This is direct evidence that **MU50 uses relative byte offsets, not descriptor ordinals**, and that each Wave ID selects a contiguous group of one or more multisample descriptors. It is not a direct MU10 firmware read, even though MU10 uses the same table counts, record widths and adjacent table layout in MUTable. Accordingly, the MU10 report now marks the 16-byte-relative-offset rule as the *most supported cross-model hypothesis* and exposes a candidate descriptor index for each raw value, but keeps the interpretation `not_directly_verified_for_mu10` until the actual `xs289a0.ic07` bytes have been parsed.

The same MU50 archive also contains the two 2-MiB Wave ROM members `xq057c0.ic18` and `xq058c0.ic19`. The pinned MAME MU50 driver loads `xq057c0.ic18` at SWP00 offset `0x000000` and `xq058c0.ic19` at `0x200000`; concatenating in that exact order produces CRC32 `4261C0BC` and SHA-1 `5286B933976F9E3A9CA82523B8D591B616CF9479`, byte-identical to the MAME MU10 `xr709a0.ic11` image. The ROM order is therefore source-confirmed, not inferred from the member names.

The audit now reproduces the **actual MAME SWP00 streaming-block read footprints**, including the two-point interpolation neighbour:
- PCM16: the two adjacent 16-bit words read at the current sample position;
- PCM8: the current and next bytes;
- packed PCM12: the precise four-way `read_12()` word-access pattern. This matters at boundaries: a position with remainder 3 reads the following 16-bit word, so simply rounding the number of samples to six-byte groups can overstate the accessed span;
- DPCM: the encoded cursor starts at `1 - attack`, advances at `m_pos + 1`, and is reset to byte 1 after loop wrap.
- PCM loop fractions: when any low-six-bit loop adjustment is set, a fractional accumulator can cross one whole-sample boundary at wrap. The span audit conservatively includes the skipped-to position and its interpolation neighbour. DPCM is excluded because its low bits select predictor smoothing, not loop-phase adjustment.

All 1,141 MU50 sample descriptors were checked against the resulting 4-MiB byte image:
- 519 packed PCM12, 254 PCM8 and 368 DPCM descriptors (no PCM16 descriptors in this firmware);
- every exact read footprint lies inside the 4-MiB image;
- zero underflows, zero overflows, zero all-`0x00` windows and zero all-`0xFF` windows.

The audit's address windows are scoped to the nominal source-position sweep, MAME's format-specific memory reads, interpolation neighbours and the possible extra PCM position after a fractional loop wrap. They do not claim a worst-case address bound across every MIDI pitch ratio or external pitch modulation; that requires tracing the exact per-voice pitch values and maximum phase step.

This confirms that the MU50 descriptor addresses and nominal format-specific read footprints are internally consistent with its physical Wave ROM image. It does not prove CS1x IC20/IC21 decoding, and the shared MU50/MU10 Wave ROM hash alone does not establish that their firmware Sample Set directories are identical.

Pinned implementation sources:
- MAME MU50 ROM load order: [ymmu50.cpp at a66f101](https://github.com/mamedev/mame/blob/a66f101c924ed315f0c3dfe12aa2d5a3b7ede99a/src/mame/yamaha/ymmu50.cpp)
- MAME SWP00 PCM/DPCM read and loop code: [swp00.cpp at a66f101](https://github.com/mamedev/mame/blob/a66f101c924ed315f0c3dfe12aa2d5a3b7ede99a/src/devices/sound/swp00.cpp)

The reproducible implementation is `tools/audit_mu50_sample_set_offsets.py`; its synthetic tests are in `tools/test_audit_mu50_sample_set_offsets.py`. Run it against the local archive:

```sh
python3 tools/audit_mu50_sample_set_offsets.py /path/to/mu50.zip \
  --json-report ./mu50-wave-id-audit.json
```

When the input is a MAME ZIP, the auditor automatically reads both Wave ROM members without extracting them. For raw firmware input, pass the archive or a combined 4-MiB Wave ROM image with `--wave-rom-pair`. The JSON records firmware/table hashes, descriptor-index groups, physical byte ranges and per-window hashes; it never embeds ROM bytes. The source layout and sample extraction implementation are in [TaleTN/MUTable mu50.cpp](https://github.com/TaleTN/MUTable/blob/main/mu50.cpp).


Source implementation: https://github.com/TaleTN/MUTable/blob/main/mu10.cpp (`write_sample()`, `extract_sample()`, `extract_samples()`, `extract_drum_samples()`).

## SWP00 device-level cross-check against the MU10 table decoder

The MAME SWP00 device model independently documents the AWM2 waveform path. Its streaming block describes a byte-addressed Wave ROM interface, an address register, a count of samples before the loop point, a loop length in samples, and four format selectors:

| Format bits | SWP00 interpretation | Read behavior |
|---|---|---|
| `00` | 16-bit PCM | 2 bytes per sample |
| `01` | 12-bit packed PCM | 4 samples per 6 bytes, with phase-dependent nibble extraction |
| `10` | 8-bit PCM | 1 byte per sample |
| `11` | 8-bit logarithmic DPCM | 1 byte per encoded sample |

The emulator code's fetch paths are explicit: `read_16()` advances by `pos * 2`, `read_12()` reads six-byte blocks for four samples and selects the current packed phase, `read_8()` reads successive bytes, and `read_8c()` feeds the DPCM expander. The block also stores the sample address, start-before-loop count, loop length and pitch separately. These semantics are much more useful for our SWP00 implementation than assuming every sample format is a flat 16-bit PCM array.

**Important format-zero discrepancy:** MUTable's sample extractor supports formats 1, 2 and 3 only; its `write_sample()` falls through to an assertion for format 0. The SWP00 device model, however, maps selector `00` to 16-bit PCM. The parser therefore keeps `sample_format="unknown"` in its MUTable-extractor view for format zero, while separately reporting `swp00_device_format_interpretation="pcm16"`. Do not treat those two fields as contradictory: they describe different source implementations and capabilities.

The lower six bits of the format/control byte are interpreted as loop-fraction adjustment for all non-DPCM formats (`00/01/10`), matching the MAME streaming-block loop-step code. For DPCM (`11`), the upper three of those six bits carry the scale in both implementations, but the low two bits have **different meanings**:

- MUTable's offline WAV exporter applies a small signed offset table (`0→-7, 1→-6, 2→-4, 3→0`) while converting the encoded stream to linear WAV.
- The SWP00 hardware/ MAME device model uses those bits as delta-smoothing modes (`0→7/8, 1→3/4, 2→1/2, 3→0`) in its DPCM predictor.

The parser therefore reports `mutable_dpcm_offset_code` and `swp00_dpcm_smoothing_mode` / `swp00_dpcm_smoothing` separately. It does not label the hardware mode as an offset and does not expose DPCM bits as loop fraction. The old JSON field `dpcm_offset_code` remains as a backward-compatible alias for `mutable_dpcm_offset_code`; new SWP00-facing code should use `swp00_dpcm_smoothing_mode`. The full raw control byte is always retained.

This is a device-model cross-check, not proof of the CS1x board's complete address decoder. The CS1x service-manual identity of the tone generator as SWP00 supports using this as an engine reference, but the actual CS1x Wave ROM chip-select windows, IC20/IC21 mapping and board-level address translation still require schematic/bus-trace confirmation.

Source: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp (streaming-block comment, `read_16()`, `read_12()`, `read_8()`, `read_8c()` and `step()`).

## Export bridge to the existing SWP00 sample-map model

The MU10 parser now also builds a separate `swp00_sample_candidate_records` array from the 1,141 sample descriptors. This uses the same device-level sizing rules as the project's `Awm2SampleMap`, not the MUTable extractor-window calculation above:

- 16-bit PCM: 2 bytes per sample;
- packed 12-bit PCM: round each pre-loop and post-anchor side independently to four-sample/six-byte groups;
- 8-bit PCM and compressed 8-bit DPCM: 1 byte per sample;
- interpolation coverage includes the sample adjacent to the loop/one-shot boundary; a zero-start, zero-loop one-shot still reserves positions 0 and 1.

Each melodic exported record contains a synthetic MU10-only ID, format-control byte, format interpretation, loop anchor, pre-loop/loop sample counts, candidate data address and conservative encoded byte span. Embedded drum samples (`SFX#=0xFFFF`) are exported separately as `swp00_embedded_drum_sample_candidate_records`; their effective loop anchor is kept as 22-bit, alongside the original raw 24-bit field. Both families are always labelled `evidence="Hypothesis"`, `source_model="Yamaha MU10"`, and `target_model=null`. Address underflow, addresses outside the MU10 4-MiB Wave ROM, unsupported formats and invalid spans are retained as explicit non-ready statuses rather than clipped or repaired.

This output is intentionally **not inserted into the C++ `Awm2SampleMap` or `Awm2VoiceMap`**. The sample candidates lack a verified CS1x logical bus window, the original Wave ID → descriptor/group relationship is still unresolved, and no verified CS1x voice-zone references point to these descriptor IDs. The exporter is a bridge for comparison and future conversion when an actual local MU10 firmware dump is supplied; it does not make MU10 sound data a CS1x preset bank.

## Running the parser from a MAME ZIP

The parser accepts either a raw 512-KiB `xs289a0.ic07` dump or a local MAME `mu10.zip`. ZIP input is read in place: it looks for exactly one member whose basename is `xs289a0.ic07`, checks its uncompressed size, and reads it directly into memory. It does not extract the member or modify the archive. The 4-MiB `xr709a0.ic11` Wave ROM member is ignored by this firmware-table parser.

```sh
python3 tools/mu10_reference_parser.py /path/to/mu10.zip \
  --json-report ./mu10-awm2-reference.json
```

The JSON contains firmware hashes, parsed table records, sample candidates and Wave ID reference diagnostics; it does not contain copied firmware bytes. The tool compares the input against the known MAME firmware CRC32/SHA-1 and reports whether the hashes match. A hash match is an identity/integrity check against that reference image, not proof of a CS1x dump or a CS1x-compatible sample map.

### Optional sample-span check against Wave ROM 1

To verify that calculated sample windows actually address non-empty bytes in the matching MU10 Wave ROM image, pass the same archive twice (or pass separate raw dumps):

```sh
python3 tools/mu10_reference_parser.py /path/to/mu10.zip \
  --wave-rom1 /path/to/mu10.zip \
  --json-report ./mu10-awm2-reference.json
```

For every ready melodic and embedded-drum candidate, the report hashes the corresponding Wave ROM byte slice (CRC32, SHA-1, SHA-256), records its byte range and distinct-byte count, and flags all-zero/all-0xFF spans. The full Wave ROM hash is checked against the known MU10 reference fingerprint. This is a strong cross-check of the MU10 firmware addresses against the matching MU10 Wave ROM bytes, but it does not decode audio, prove the Sample Set indirection, or map those addresses onto the CS1x IC20/IC21 bus. No ROM bytes are written into the report or repository.

## Related Yamaha SXGWAVE table: a structural lead, not a MU10 decode

A community reverse-engineering note for the separate Yamaha `SXGWAVE4.TBL / SXGWAVE2.TBL` format documents a two-stage waveform lookup: a `dataSeg15` table of 16-bit values points by byte offset into a `dataSeg16` array of 16-byte `WaveEntry` records. Its voice-resolution path is program → prevoice/element → `seg15_idx` → `seg16` WaveEntry, and the WaveEntry contains 24-bit sample-base, negative pre-loop offset, loop offset, format flags and key-range fields. This is useful as an **architectural analogy** for the currently unresolved MU10 indirection, not as a decoding specification for MU10.

The counts are suggestive but not identical: this SXGWAVE note describes 246 offset entries and 1,089 WaveEntry records; the MU10 reference parser has 247 Sample Set words and 1,141 16-byte sample descriptors. Those differences are exactly why the SXGWAVE rule must not be copied into the MU10 parser. The new `sample_set_reference_analysis` report compares only two falsifiable candidates for each MU10 raw word—descriptor ordinal versus aligned byte offset into the 1,141 × 16-byte descriptor area—and reports range/alignment/duplicate counts without assigning meaning.

When a genuine local `xs289a0.ic07` dump is available, the decisive next test is to inspect the resulting 247 raw words:
1. Are they all descriptor ordinals, aligned byte offsets, scaled offsets, or a mixture?
2. Do duplicate words imply shared sample groups?
3. Do word values land on contiguous descriptor runs whose note-limit fields form coherent multisample key zones?
4. Can element Wave IDs from the 743 normal voices resolve consistently to those runs, including multi-element and velocity-layer cases?

Only if those checks agree with the source layout and the sample descriptor boundaries should an explicit MU10 lookup be implemented. Even a successful MU10 decode would remain a cross-model reference until the CS1x firmware/data path independently confirms the same layout.

Reference: community SXGWAVE reverse-engineering note, [“SXGWAVE4.TBL or SXGWAVE2.TBL decode”](https://gist.github.com/senseab/545ef2745a2c8cfbfd60540dd48ca343), especially its `dataSeg15/dataSeg16` structure and `resolve_note()` chain. It is not Yamaha official documentation and does not claim to describe MU10 firmware.

## Applicability to CS1x

This is a **format/semantics reference**, not a CS1x production asset:
- It may help interpret the common Yamaha XG/SWP00 concepts of key zones, velocity zones, pitch offsets, sample attack lengths, loop lengths, 24-bit waveform addresses and format-specific sample data.
- It may help build a future comparator if a lawful CS1x system firmware dump becomes available.
- It does not establish that the CS1x firmware uses these MU10 offsets, that its normal voice records are 80-byte elements, that its sample descriptors number 1,141, or that its Wave ROM 2 is addressed like the MU10 firmware's Wave ROM.
- The current production runtime still requires evidence-tagged CS1x bus windows, sample spans, voice zones and root-pitch/control records. MU10-only data must remain marked as cross-model reference/hypothesis until a CS1x dump or service evidence confirms it.

For additional cross-model software table context, see:
- SXG-Create (MU50/MU80 conversion and AWM2 table investigation): https://github.com/Soundshock/SXG-Create
- Madaha (S-YXG50 TBL voice/sample metadata parser): https://github.com/madaha-dev/madaha
