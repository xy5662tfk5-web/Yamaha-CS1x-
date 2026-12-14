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

The two modern S-YXG50 software references do not describe byte 12 in the same way:
- Madaha calls byte 12 `sample_rate_for_sample`; its reader uses bit 7 to choose one-byte versus two-byte stride, and in the two-byte-stride path takes the first byte of each pair while ignoring the second byte as an SMID index.
- SXG-Create's `Byte_To_SampleFormat(MU.SYXG50, ...)` classifies `0x80` as U8 and `0x00` as U16.

These interpretations are not safely interchangeable. They may reflect different versions/assumptions about the S-YXG50 wave-table contract, or an unresolved reverse-engineering difference. The 2017 YMF724 comments do not settle it because they discuss a different software data path. Do not resolve this by assumption; verify against untouched matching `sxgbin41.tbl` + `sxgwave4.tbl`, the actual reader implementation, and a known sample render.

This discrepancy is specific to the S-YXG50 software table format. It is not the MU50 firmware descriptor's byte-12 format code: MUTable documents MU50 values `0x40` = 12-bit PCM, `0x80` = 8-bit PCM, `0xC0` = DPCM/ADPCM, with `0x00` unused/reserved on MU50. The CS1x SWP00 sample-format control is a separate hardware interface again.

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

## 6.1 MU50 parser update in the CS1x repository

The existing metadata-only MU50 v1.05 extractor now emits the complete byte-12 format byte, decoded format code, loop-fraction code for PCM formats, and DPCM scale/offset fields. It also reports a review flag for 12-bit PCM records with an odd pre-loop sample count, where nibble-phase alignment must be verified against a real sample/render before exact address claims are made.

Regression tests were added for MU50 format codes `0x40` / `0x80` / `0xC0`, their respective guarded spans, DPCM scale/offset decoding, the reserved `0x00` format code, and the odd-attack nibble-review warning. These are synthetic metadata tests; they do not validate any CS1x physical ROM address.

## 7. Proposed follow-up experiment

If original S-YXG50 TBL files are available locally, parse them with Madaha and SXG-Create and compare:
1. S-YXG50's 4-MiB waveform content against the MAME MU10 `xr709a0.ic11` 4-MiB image (same Yamaha part-number candidate as CS1x Wave ROM 1).
2. Sample-meta loop anchors, pre-loop lengths, key splits and velocity layers against MU50 v1.05 descriptors extracted by the existing CS1x project tools.
3. Candidate byte transforms and hashes against untouched physical CS1x IC20/IC21 dumps when available.

A match could provide a useful bridge from software tables to known MU-family wave data. It would still be only a candidate until an actual CS1x physical read confirms byte identity and the CS1x-specific 512-KiB IC21 placement is independently recovered.
