# S-YXG50 / MU50 software-table research reference for CS1x

**Purpose:** compare software-derived Yamaha AWM/XG metadata with the CS1x AWM2 reconstruction. This is a software-format reference, not a CS1x schematic or physical ROM dump.

## 1. VEG.BY findings

VEG.BY's S-YXG50 page documents the two external software assets:
- `SXGBIN41.TBL`: instrument/bank/voice tables.
- `SXGWAVE4.TBL`: waveform data.
The portable VSTi page says its decrypted table assets are embedded into the DLL resources, but can be supplied externally under those filenames. It also provides an experimental package with external 2-MiB and 4-MiB wavetable variants.

The 2017 comment discussion contains reverse-engineering notes for the related YMF724/S-YXG software ecosystem:
- `WF_STRUCTURE.BIN` is described as the instrument sample-configuration table; `DRW_STRUCTURE.BIN` as the drum sample-configuration table.
- A sample config byte `0x80` is reported to select a 22,050-Hz, one-byte sample read path; `0x00` selects a 44,100-Hz/two-byte-stride path. The surrounding discussion explicitly shows that the exact 8-/16-bit path selection was not fully solved.
- A VEG disassembly screenshot shows separate reader-function pointers for two 8-bit and two 16-bit paths, plus a later function called after sample reading. The exact flag source and semantics are not fully established in the thread.
- Wlad speculated that an MU100 wave-ROM dump found online might have been read in-circuit and could contain interference if multiple devices shared address/control wiring. The author explicitly framed this as a hypothesis, not a demonstrated diagnosis.

Treat these as historical reverse-engineering observations, not definitive specifications for CS1x, SWP00 or the MU50 physical ROM chips.

Sources:
- https://veg.by/ru/projects/syxg50/comment-page-9/
- https://veg.by/ru/projects/syxg50/comment-page-8/
- https://veg.by/en/blog/2016/04/25/yamaha-midi-synth-history/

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

Madaha's current waveform reader uses a distinct path depending on the high bit of the sample-rate flag: when set, it reads individual bytes; when clear, it walks two-byte groups and selects the first byte (the source comments say the second byte is an SMID index and is not used by Madaha). This is a software-engine interpretation; it must not be equated with SWP00 PCM16/PCM12/DPCM formats.

The current wave-table descrambler uses initial key `0x5D`, XORs each byte with the alternating key and byte index, swaps nibbles, and complements the key for the next byte. The source still carries a TODO saying this needs testing, so treat the transformation as a candidate pending validation against a known table.

Useful source files:
- https://github.com/madaha-dev/madaha/blob/main/libmadaha/src/yxg50/bintbl.rs
- https://github.com/madaha-dev/madaha/blob/main/libmadaha/src/yxg50/pre_voice.rs
- https://github.com/madaha-dev/madaha/blob/main/libmadaha/src/yxg50/sample_meta.rs
- https://github.com/madaha-dev/madaha/blob/main/libmadaha/src/descramble_wave.rs
- https://github.com/madaha-dev/madaha/blob/main/src/voice_manager/parser/parser_yxg50.rs
- https://github.com/madaha-dev/madaha/blob/main/docs/TODO.md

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

## 5. Proposed follow-up experiment

If original S-YXG50 TBL files are available locally, parse them with Madaha and SXG-Create and compare:
1. S-YXG50's 4-MiB waveform content against the MAME MU10 `xr709a0.ic11` 4-MiB image (same Yamaha part-number candidate as CS1x Wave ROM 1).
2. Sample-meta loop anchors, pre-loop lengths, key splits and velocity layers against MU50 v1.05 descriptors extracted by the existing CS1x project tools.
3. Candidate byte transforms and hashes against untouched physical CS1x IC20/IC21 dumps when available.

A match could provide a useful bridge from software tables to known MU-family wave data. It would still be only a candidate until an actual CS1x physical read confirms byte identity and the CS1x-specific 512-KiB IC21 placement is independently recovered.
