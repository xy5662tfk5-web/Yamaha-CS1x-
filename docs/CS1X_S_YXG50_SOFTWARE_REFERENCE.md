# S-YXG50 / MU50 software-table research reference for CS1x

**Purpose:** compare software-derived Yamaha AWM/XG metadata with the CS1x AWM2 reconstruction. This is a software-format reference, not a CS1x schematic or physical ROM dump.

## 1. VEG.BY findings

VEG.BY's S-YXG50 page documents the two external software assets:
- `SXGBIN41.TBL`: instrument/bank/voice tables.
- `SXGWAVE4.TBL`: waveform data.
The portable VSTi page says its decrypted table assets are embedded into the DLL resources, but can be supplied externally under those filenames. It also provides an experimental package with external 2-MiB and 4-MiB wavetable variants.

The 2017 comment discussion contains reverse-engineering notes for the related YMF724/S-YXG software ecosystem:
- `WF_STRUCTURE.BIN` is described as the instrument sample-configuration table; `DRW_STRUCTURE.BIN` as the drum sample-configuration table.
- In the 2017 YMF724 discussion, Wlad reports `0x80` as a 22,050-Hz one-byte-stride sample-read mode and `0x00` as a 44,100-Hz two-byte-stride mode. In a later clarification he explicitly says he is still observing 8-bit samples in both modes; do **not** interpret this flag by itself as an 8-bit/16-bit selector.
- VEG's reply says the engine has separate function pointers for 8-bit and 16-bit readers, with two variants for each width, and a further post-processing function. VEG had not established which table-derived flags select those readers. These comments concern the YMF724 software path and are not a CS1x or SWP00 specification.
- Wlad speculated that an MU100 wave-ROM dump found online might have been read in-circuit and could contain interference if multiple devices shared address/control wiring. The author explicitly framed this as a hypothesis, not a demonstrated diagnosis.

The portable VSTi page also provides a useful **software-renderer reference pair**: `bi2_polkovnik.mid` and `bi2_polkovnik_syxg50.ogg`. VEG states that the portable patch does not alter the original synthesis code and that its output was tested as bit-identical to the original S-YXG50 under the same settings. This can be used as a baseline for reproducing the S-YXG50 software engine, not as a CS1x hardware reference.

Treat these as historical reverse-engineering observations, not definitive specifications for CS1x, SWP00 or the MU50 physical ROM chips.

Sources:
- https://veg.by/ru/projects/syxg50/comment-page-9/
- https://veg.by/ru/projects/syxg50/comment-page-8/
- Reference render pair: https://veg.by/ru/projects/syxg50/ (files `bi2_polkovnik.mid` and `bi2_polkovnik_syxg50.ogg`).
- https://veg.by/en/blog/2016/04/25/yamaha-midi-synth-history/

### Historical YMF724 flag caveat

The exact comment thread distinguishes the sample-rate/stride choice from bit depth:
- Wlad's clarification says `0x80` = 8-bit / 22,050-Hz path and `0x00` = 8-bit / 44,100-Hz path in the YMF724 table experiment.
- VEG separately identifies two 8-bit and two 16-bit sample-reader functions. The source flags selecting bit depth were not recovered in that discussion.
- The YMF724 thread therefore cannot be used to infer the meanings of the S-YXG50 or MU50 sample-format fields, still less the CS1x SWP00 format-control register.

Source: https://veg.by/ru/projects/syxg50/comment-page-9/ (comments #28–30, 2017-02-23/24).

## 2. Binary-layout reference

The detailed segment map, sample-record offsets, lookup chain, decoder discrepancy and SXG-Create-NF cross-check are now captured in [CS1X_S_YXG50_TBL_FORMAT_REFERENCE.md](CS1X_S_YXG50_TBL_FORMAT_REFERENCE.md). The key clarification is that S-YXG50 byte 12 has a one-byte versus two-byte storage/read path; calling its `0x00` mode U16 does not prove the second byte is a second PCM sample, because Madaha describes it as an SMID index.

## 2. Madaha: an inspectable parser for S-YXG50 TBL assets

Repository: https://github.com/madaha-dev/madaha  
The README describes a Rust implementation of the S-YXG50 / S-YXG2006 LE software synth. It reads original user-supplied `sxgbin41.tbl` and `sxgwave4.tbl`; the Yamaha table/wave files themselves are not included. The README reports 123 tests and a working MIDI-to-audio path, but the repository TODO still records unimplemented/approximated behaviors and the S-YXG2006LE-specific table family is not yet loaded.

The current `libmadaha/src/yxg50/bintbl.rs` parser documents this S-YXG50 software table layout:
- Header starts with `MU50`.
- Byte `0x1F` records whether the wave file is already decrypted.
- `0x20..0x63` contains 17 little-endian 32-bit segment lengths.
- The segment payload begins at `0x64`.
- The 17 segments contain GS/XG/SFX/GM2 drum bank selectors, drum key maps and 30-byte drum records, SFX indices, GS/XG bank selectors, GS/XG program maps, base and extended pre-voice tables, a sample-meta offset table, and sample-meta records.

The S-YXG50 software pre-voice parser documents:
- A pre-voice has a 2-byte header.
- Each element occupies 78 bytes.
- A pre-voice contains one or two elements; the current parser uses header flag bit 1 to detect the second element.
- Element fields cover key/velocity windows, pitch, filter, LFO, PEG/AEG/FEG and other DSP-control bytes.
- The element's first byte selects a sample-meta chain.

The sample-meta parser documents a 16-byte record:
- Velocity, base key and fine tone.
- 24-bit big-endian pre-loop offset, loop length and loop-anchor address.
- Sample-rate/format flag, reserved byte, key split information and last-record marker.
- The declared byte range is `loop_start - start_point_offset` through `loop_start + loop_length`.

The 16-byte S-YXG50 TBL sample record must not be mistaken for the 16-byte MU50 IC7 firmware descriptor parsed by `tools/extract_mu50_tables.py`. Although the records have the same size and both contain a 24-bit loop address, their byte-12 semantics differ:

| Byte(s) | S-YXG50 TBL (Madaha) | MU50 IC7 firmware (MUTable / this project) |
|---|---|---|
| 0 | Velocity / attenuation field | Attenuation |
| 1–2 | Base key, fine tone | Pitch coarse, pitch fine |
| 3–5 | Pre-loop start offset | Unused at 3; attack count at 4–5 |
| 6–8 | Loop length | Unused at 6; loop count at 7–8 |
| 9–11 | 24-bit loop anchor | 24-bit loop-point address |
| 12 | Sample-rate / reader-stride flag (Madaha interpretation) | Format code in bits 7–6: 1=12-bit PCM, 2=8-bit PCM, 3=DPCM/ADPCM; 0 is reserved/unused |
| 13 | Reserved | Unknown |
| 14–15 | Pitch/key-end fields | Key low/high |

The common record size and matching loop-address position are not evidence that the two byte-12 fields or sample encodings are interchangeable.

Madaha's current waveform reader uses a distinct path depending on the high bit of the sample-rate flag: when set, it reads individual bytes; when clear, it walks two-byte groups and selects the first byte (the source comments say the second byte is an SMID index and is not used by Madaha). This is a software-engine interpretation; it must not be equated with SWP00 PCM16/PCM12/DPCM formats.

The current wave-table descrambler uses initial key `0x5D`, XORs each byte with the alternating key and byte index, swaps nibbles, and complements the key for the next byte. The source still carries a TODO saying this needs testing, so treat the transformation as a candidate pending validation against a known table.

Useful source files:
- https://github.com/madaha-dev/madaha/blob/main/libmadaha/src/yxg50/bintbl.rs
- https://github.com/madaha-dev/madaha/blob/main/libmadaha/src/yxg50/pre_voice.rs
- https://github.com/madaha-dev/madaha/blob/main/libmadaha/src/yxg50/sample_meta.rs
- https://github.com/madaha-dev/madaha/blob/main/libmadaha/src/descramble_wave.rs
- https://github.com/madaha-dev/madaha/blob/main/src/voice_manager/parser/parser_yxg50.rs
- https://github.com/madaha-dev/madaha/blob/main/docs/TODO.md

### Important field-interpretation discrepancy to keep open

The references agree that byte 12 selects a one-byte versus two-byte storage/read path, but they use different names for the latter:
- Madaha calls byte 12 `sample_rate_for_sample`; if bit 7 is clear, it reads 2-byte chunks and extracts the first byte, commenting that the second byte is an SMID index it does not use.
- SXG-Create's `Byte_To_SampleFormat(MU.SYXG50, ...)` names `0x80` U8 and `0x00` U16 for its conversion target.

This is a naming/semantics issue, not sufficient evidence that the two-byte path is ordinary PCM16. TAT's reverse-engineering notes call the fields input/output sample rate (0x80=22050 input; 0x00=44100 output), while Madaha says the second byte is SMID. Resolve only against original matching `sxgbin41.tbl` + `sxgwave4.tbl`, the actual engine, and a known sample render. See the detailed note and unresolved decoder XOR discrepancy in [CS1X_S_YXG50_TBL_FORMAT_REFERENCE.md](CS1X_S_YXG50_TBL_FORMAT_REFERENCE.md).

This S-YXG50 TBL convention is separate from the MU50 IC7 firmware descriptor's byte-12 format code (`0x40`=12-bit PCM, `0x80`=8-bit PCM, `0xC0`=DPCM/ADPCM, `0x00` reserved/unused in the supported MU50 set) and separate again from CS1x SWP00 hardware sample-format controls.

## 3. SXG-Create: cross-model wave/table conversion reference

Repository: https://github.com/Soundshock/SXG-Create  
The README describes conversion of MU50/MU80/MU90 data into the S-YXG50 table format. It lists the MU50 as using S12/ADPCM/S8 source sample families and MU80 as S16/ADPCM, while S-YXG50 output is constrained to its own U8/U16-style storage paths. These are model-specific software conversion formats, not a specification of CS1x physical Wave ROM encoding.

The S-YXG50 writer notes several software-format ceilings:
- Sample data addresses are 24-bit (16-MiB address space).
- Sample offset/loop counters in the table are 16-bit.
- Voice offsets are split across two 16-bit pre-voice banks.
- Wave-data selector entries are limited to 255.
- Some MU80 loop lengths exceed the S-YXG50 16-bit loop-offset limit and are clamped by the converter.

This is valuable for understanding the common MU-family sample metadata lineage and table conversion, but it does not establish how CS1x SWP00 MA0–MA23 is connected to IC20 or IC21.

Sources:
- https://github.com/Soundshock/SXG-Create
- https://github.com/Soundshock/SXG-Create/blob/main/decSYXG50.py
- https://github.com/Soundshock/SXG-Create/blob/main/decMU50.py
- https://github.com/Soundshock/SXG-Create/blob/main/makeSYXG50.py

## 4. Relevance and strict boundaries for CS1x

| Question | What this source contributes | What it does not prove |
|---|---|---|
| XG/MU voice and bank selection | Parsed bank selectors, GS/XG program maps and voice elements | CS1x PRE00–PRE12 bank contents or physical ROM identity |
| Sample descriptors | A concrete S-YXG50 16-byte sample-meta structure and loop-anchor arithmetic | CS1x AWM2 descriptor layout or SWP00-native sample addresses |
| Multi-element voices | Software pre-voice headers and 78-byte element records | CS1x's 41-byte Performance layer payload or its register conversion |
| Waveform encoding | A candidate S-YXG50 wave descramble path and software read modes | Physical IC20/IC21 bit/byte wiring or SWP00 PCM format selection |
| Wave address width | S-YXG50's software sample address is 24-bit | Actual IC20/IC21 chip-select boundaries and offsets on the CS1x DM PCB |
| Physical dumping | Historical warning that an in-circuit ROM dump may need isolation checks | Proof that any particular MU/CS1x dump is corrupt |

**Engineering decision:** use Madaha and SXG-Create as secondary software-format references for a later cross-check of MU50-derived data. Do not import their sample addresses, format flags or software table offsets into the CS1x production `Awm2SampleMap` or `Swp00WaveBusMap` without an independent CS1x dump or a board-level schematic trace.

**License note:** Madaha is GPL-3.0-or-later. The CS1x project should treat it as a research reference and avoid copying implementation code into the current C++ plugin unless the project deliberately accepts the GPL-3.0-or-later licensing consequences. SXG-Create declares BSD-3-Clause for its code; bundled/reference contributions retain their stated attributions.


## 6. Exact page-9 comment reading and correction

The linked page `comment-page-9` is a 2017 YMF724 / Power YMF discussion. It is not the page where Madaha was announced; that later announcement is on another page of the same VEG.BY topic. The page-9 thread provides useful historical YMF724 reader-path clues, including the separate 8-/16-bit function pointers and the `0x80` / `0x00` stride/rate experiment. It does not reveal CS1x DM wiring, IC20/IC21 chip-selects, or an SWP00 address map.

A later comment on page 9 also reports that MU50.dll silently fell back to its installed S-YXG50 table directory when a local test table was missing. This is a useful warning for A/B tests: isolate or rename the fallback directory and verify the loaded asset path before concluding that two different table sets render identically. This is a software-test hygiene observation, not a ROM-format fact.

## 6.1 MU50 parser and SWP00 read-footprint update in the CS1x repository

The existing metadata-only MU50 v1.05 extractor was revised to calculate the nominal byte interval actually fetched by the SWP00 streaming-block readers, instead of estimating a generic pre-loop/loop span with a broad interpolation guard.

The revised logic follows MAME's reader paths:
- DPCM begins at `loop_anchor + 1 - attack`; it consumes `attack + loop` bytes over the nominal source-position sweep, with one priming byte for the zero-attack/zero-loop one-shot edge case. Its low format bits are decoder controls, not PCM loop adjustment.
- PCM8 reads the current byte and the adjacent next byte at each nominal source position.
- PCM12 computes the actual packed-word reads for each `sample_pos & 3` phase (four samples per six-byte group). It no longer approximates the pre-loop start as `floor(attack / 2) * 3`.
- For PCM12/PCM8 records with nonzero lower-six-bit loop-phase adjustment and a nonempty loop, the audit retains one additional sample at the loop boundary. The uploaded MU50 table contains 61 such descriptors.
- Reserved MU50 descriptor format `0x00` has no inferred footprint and is marked unsupported.

The uploaded MU50 v1.05 data was independently re-audited against the saved `mu50-exact-swp00-read-footprint-audit.json`:
- 1,141 descriptors: 519 PCM12, 254 PCM8, 368 DPCM.
- All nominal read intervals are inside the 4 MiB MU50 Wave ROM reference pair.
- The smallest read address is byte 0; the largest end-exclusive address is 4,192,496.
- Wave ID 37 zones 179, 180, 191 and 192 match the saved audit's exact start/end byte vectors.

The updated regression tests include those four descriptor vectors and a nonzero PCM loop-adjustment vector (MU50 descriptor 39), plus separate format and packed-read cases. The uploaded-data calculation yields 61 one-sample loop-phase guards and still places all 1,141 intervals inside the 4 MiB MU50 Wave ROM pair. These are parser/unit-test fixtures and do not establish CS1x board-level chip-select wiring. The footprint intentionally covers nominal source positions, not every possible dynamic pitch overshoot.

The complete parser description and run command are in [MU50_V105_TABLE_EXTRACTION.md](MU50_V105_TABLE_EXTRACTION.md). The current production `Swp00WaveBusMap` remains empty until the real CS1x IC20/IC21 windows are traced.

## 6.2 Independent MU50 converter reference

The latest inspected SXG-Create-NF source supports MU50 v1.05 using the same ROM names already present in the Library (`xr174c0.ic7`, `xq057c0.ic18`, `xq058c0.ic19`) and converts them into S-YXG50-compatible table/wave files. Its verification document reports matching MU50/S-YXG50 voice and drum parameters for 438 XG voices and 303 drum keys, with its own rendered comparison against the Yamaha software table. This is a valuable independent software-side cross-check, not a CS1x hardware proof. Full scope and converter limitations are recorded in [CS1X_S_YXG50_TBL_FORMAT_REFERENCE.md](CS1X_S_YXG50_TBL_FORMAT_REFERENCE.md).

## 7. Proposed follow-up experiment

If original S-YXG50 TBL files are available locally, parse them with Madaha and SXG-Create and compare:
1. S-YXG50's 4-MiB waveform content against the MAME MU10 `xr709a0.ic11` 4-MiB image (same Yamaha part-number candidate as CS1x Wave ROM 1).
2. Sample-meta loop anchors, pre-loop lengths, key splits and velocity layers against MU50 v1.05 descriptors extracted by the existing CS1x project tools.
3. Candidate byte transforms and hashes against untouched physical CS1x IC20/IC21 dumps when available.

A match could provide a useful bridge from software tables to known MU-family wave data. It would still be only a candidate until an actual CS1x physical read confirms byte identity and the CS1x-specific 512-KiB IC21 placement is independently recovered.
