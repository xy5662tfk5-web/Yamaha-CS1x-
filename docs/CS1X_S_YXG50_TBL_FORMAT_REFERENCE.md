# S-YXG50 TBL and MU50 conversion reference for CS1x research

**Purpose:** preserve the current software-side reverse-engineering evidence for Yamaha S-YXG50 and the MU50-to-S-YXG50 conversion path. These formats are useful comparison references; they are not CS1x DM-board schematics, a CS1x ROM dump, or a physical SWP00 address map.

## 1. SXGBIN41.TBL container

The March 2025 TAT reverse-engineering thread describes a 16-byte header, a stored waveform-file name, a decoded/encrypted flag and 17 segment lengths:
- `0x00..0x0F`: ASCII header, example `MU50 4MB V2.0`.
- `0x10..0x1D`: waveform table filename, example `SXGWAVE4.TBL`.
- `0x1F`: decoded flag (the thread reports 1=decoded, 0=encoded).
- `0x20..0x63`: 17 little-endian 32-bit segment lengths.
- `0x64`: first segment payload.

The currently documented segment order is:

| Segment | Start | Example length | Role |
|---|---:|---:|---|
| 00 | `0x000064` | `0x0080` | GS drum-kit selector table |
| 01 | `0x0000E4` | `0x0080` | XG drum-kit selector table |
| 02 | `0x000164` | `0x0080` | XG SFX drum-kit selector table |
| 03 | `0x0001E4` | `0x0080` | GM2 drum-kit selector table |
| 04 | `0x000264` | `0x1F00` | Drum key maps (16-bit entries) |
| 05 | `0x002164` | `0x2490` | 30-byte drum setup records |
| 06 | `0x0045F4` | `0x00AE` | SFX index table |
| 07 | `0x0046A2` | `0x0080` | GS bank MSB selectors |
| 08 | `0x004722` | `0x0080` | XG bank MSB selectors |
| 09 | `0x0047A2` | `0x0080` | XG bank LSB selectors |
| 10 | `0x004822` | `0x0080` | XG melody-voice LSB selectors |
| 11 | `0x0048A2` | `0x1800` | GS/GM program index table |
| 12 | `0x0060A2` | `0x3800` | XG program index table |
| 13 | `0x0098A2` | `0xFB2A` | Base pre-voice records |
| 14 | `0x0193CC` | `0x5CAE` | Extended pre-voice records |
| 15 | `0x01F07A` | `0x01EC` | 16-bit offsets into segment 16 |
| 16 | `0x01F266` | varies | 16-byte multisample/sample metadata records |

The segment lengths in the header, rather than these example constants, determine the next start address in a robust parser. The example values above are from the 4-MiB S-YXG50 layout described in the TAT thread and cross-check the segment offsets in Madaha's parser.

## 2. Voice-to-sample lookup path

The software table lookup chain reported by TAT and visible in Madaha is:

1. MIDI bank MSB/LSB and program select a row in the GS/XG bank and program maps.
2. The selected program-table entry points to a pre-voice record in segment 13 or 14.
3. A pre-voice has a 2-byte header and one or two 78-byte elements. The element stores key/velocity limits and a sample-list index.
4. The element sample index addresses segment 15. The segment-15 16-bit entry is a byte offset into segment 16 (the table loader divides by 16 to get a record index).
5. Sample records in segment 16 are consecutive 16-byte zones. The high bit of byte 15 marks the last zone in the chain; otherwise the next 16-byte record is read.

This is a software instrument-bank path. It does not describe how CS1x PRE Performance voice selectors or the DM board's physical ROM chip selects work.

## 3. S-YXG50 16-byte sample record

Madaha's `sample_meta.rs` and the TAT structure description agree on the high-level fields and 24-bit big-endian values:

| Offset | Field | Meaning |
|---|---|---|
| 0 | velocity | Velocity layer; 0 is maximum sensitivity in Madaha's parser |
| 1 | base key | Sample's root/base key |
| 2 | tone | Fine pitch adjustment |
| 3–5 | start-point offset | 24-bit big-endian pre-loop distance |
| 6–8 | loop length | 24-bit big-endian loop length |
| 9–11 | loop anchor | 24-bit big-endian address of the loop/sample anchor |
| 12 | sample format / input stride flag | See the unresolved semantics below |
| 13 | reserved / output-rate field | TAT example documents 0x00 as 44100-Hz output |
| 14 | key start | Lower key boundary |
| 15 | key end / last marker | Upper key boundary; bit 7 indicates the last zone in the chain |

Address arithmetic:
- `start_addr = loop_anchor - start_point_offset`
- `loop_end = loop_anchor + loop_length`
- `stored_byte_span = [start_addr, loop_end)`

A TAT example for a Snare Roll record gives the 24-bit fields and reports a waveform start of `0x4DED` and a byte length of `0x2957`. This is a concrete software-table example, not a CS1x hardware address.

## 4. Sample byte 12: what is known and what is not

Three independent software references provide different levels of interpretation:

- Madaha's `sample_meta.rs` calls byte 12 `sample_rate_for_sample`; if bit 7 is set, it reads every byte. If bit 7 is clear, it walks 2-byte chunks and extracts the first byte, commenting that the second byte is an SMID index which Madaha does not use.
- TAT documents byte 12 as `inputSampleRate` with `0x80 = 22050`, and byte 13 as `outputSampleRate` with `0x00 = 44100`.
- SXG-Create classifies S-YXG50 byte `0x80` as `U8` and `0x00` as `U16`, and writes those values into newly generated S-YXG50 sample records.

These statements consistently establish two different storage/read paths (one-byte stride versus two-byte stride), but they do **not** prove that the second byte in the two-byte path is a second PCM16 sample. Madaha explicitly says it is an SMID index. The label `U16` in SXG-Create is a target-format abstraction for the S-YXG50 data path; do not equate it automatically with the MU50 firmware's signed 16-bit PCM or SWP00's internal PCM12/DPCM stream formats.

Keep the distinction explicit:
- MU50 IC7 firmware byte 12: high two bits identify 12-bit PCM (`0x40`), 8-bit PCM (`0x80`) and DPCM/ADPCM (`0xC0)); `0x00` is reserved/unused in the supported MU50 descriptor set.
- S-YXG50 TBL byte 12: software sample storage/input-stride flag (`0x80` versus `0x00)); exact meaning of the second byte in the two-byte path remains to be validated against original table/wave files.
- CS1x SWP00 hardware sample-format controls: separate hardware interface; do not infer them from either software flag.

## 5. SXGWAVE4.TBL decoder discrepancy

The original TAT C routine and the linked senseab Gist both show this byte transformation:
1. Initial key `0x5D`, then complement the key after each byte (`0x5D` / `0xA2`).
2. XOR input byte with the byte index and the alternating key.
3. Nibble-swap the result.
4. XOR the output with `0x5C`.

Equivalent byte-level expression (for an 8-bit index):
```text
x = input_byte XOR (index & 0xFF) XOR key
decoded = nibble_swap(x) XOR 0x5C
key = NOT key
```

**Important unresolved discrepancy:** Madaha's current `descramble_wave.rs` implements the index/key/input XOR and nibble swap, but does not apply the final `XOR 0x5C`. Its `decrypt.rs` calls the function with start key `0x5D` and the source still has a TODO saying the transform needs testing.

Do not silently patch or prefer one implementation without an actual original `SXGWAVE4.TBL` sample. The TAT/Gist code is a reverse-engineered implementation; it is stronger evidence for the missing operation but still needs a known encrypted/decrypted byte sequence or checksum test. The original file's decoded flag in `SXGBIN41.TBL` also matters: do not decrypt a file already marked decoded.

## 6. SXG-Create-NF as an independent MU50 conversion reference

Repository: https://github.com/NightFright2k19/SXG-Create-NF  
Latest inspected release: Autobuild r67 (published 2026-11-05). The release includes a macOS Intel patcher package. The project reads MAME/Yamaha MU ROM sets, converts them into S-YXG50-compatible tables and waveform data, and patches a 32-bit Windows S-YXG50 engine. It is an independent *software conversion reference*, not a native macOS AU and not a CS1x emulator.

For MU50 it explicitly expects the same files already present in the user's Library:
- Program ROM: `xr174c0.ic7`
- Wave ROM 1: `xq057c0.ic18`
- Wave ROM 2: `xq058c0.ic19`

Its MU50 table layout includes:
- Program/voice maps and voice records in the program ROM.
- Wave metadata records at `0x707E6..0x74F35`.
- Wave offset table at `0x74F36..0x75125`.
- 16-byte wave metadata records with 24-bit pre-loop, loop length and loop-address fields.

Its sample conversion paths provide useful cross-checks:
- MU50 8-bit signed PCM is converted to S-YXG50 unsigned 8-bit PCM.
- MU50 12-bit packed PCM is unpacked into 16-bit output.
- MU50 16-bit signed PCM is converted to unsigned 16-bit.
- MU50 DPCM/ADPCM is decoded using a stepper based on MAME; for looped streams it carries decoder state across repeated passes and may write a lead-in so the loop is steady-state.
- S-YXG50 target metadata is written with 16-byte records; standard output uses `0x80` for U8 and `0x00` for U16. A larger patched layout uses 32-bit sample addresses and places the format byte at +13 instead of +12.

The converter's verification notes claim that MU50 converted voice/drum parameters match Yamaha's S-YXG50 table for all 438 XG voices and 303 drum keys, with tuning differences within 1–2 cents; its DLL render comparison reports 80% of 1,313 notes within 0.1 dB and three notes over 3 dB from its reference. These are the converter author's own test results, useful as a reference but not an independent measurement by this CS1x project.

The repository's latest Autobuild r67 workflow was reported successful on 2026-11-05. The macOS Intel patcher is available, but the generated instruments are 32-bit Windows VST2 engines; the macOS CLAP route uses a bridge/Wine and is not a native AU. It can serve as a listening and conversion reference on a compatible setup, not a replacement for our AU.

Useful links:
- https://github.com/NightFright2k19/SXG-Create-NF
- https://github.com/NightFright2k19/SXG-Create-NF/blob/main/utility/decMU50.py
- https://github.com/NightFright2k19/SXG-Create-NF/blob/main/utility/decBase.py
- https://github.com/NightFright2k19/SXG-Create-NF/blob/main/utility/SampleConvert.py
- https://github.com/NightFright2k19/SXG-Create-NF/blob/main/utility/makeSYXG50.py
- https://github.com/NightFright2k19/SXG-Create-NF/blob/main/docs/verification.md
- https://veg.by/ru/projects/syxg50/comment-page-9/
- https://tat.midishow.com/t/topic/44439
- https://gist.github.com/senseab/545ef2745a2c8cfbfd60540dd48ca343

## 7. Resource extraction from the portable S-YXG50 DLL

A second independent tool, [spessasus/syxg2sfe](https://github.com/spessasus/syxg2sfe), includes `src/convert/extract_rom.py`. It extracts the original two TBL resources from a user-supplied 32-bit `syxg50.dll` with PE resource parsing:

1. Enumerate PE resource entries and read each resource's bytes.
2. Identify the voice-table resource by checking that it is longer than `0x64` and that the sum of the 17 little-endian DWORD lengths at `0x20..0x63`, plus the 100-byte header, equals the resource length.
3. Read the associated waveform-resource name from the voice-table header at `0x10..0x1F`.
4. Extract both resources as `voice.tbl` and `wave.pcm`; record resource names and the loaded waveform resource base address in `resources.json`.

The script comments that the original resources are named `SXGBIN41.TBL` / `SXGWAVE4.TBL`, while converted MU50 builds may name them `SXGMU50A1.TBL` / `SXGMU50A1.UPCM`. This is the most direct reproducible path for obtaining the exact original table pair once a legally obtained copy of the DLL is available. The repo does **not** include the DLL or either Yamaha resource.

The CS1x repository now includes a small extraction helper that implements this resource-matching approach without performing any data transformation:

```sh
python3 -m pip install pefile
python3 tools/extract_syxg50_tables_from_dll.py /path/to/syxg50.dll --out-dir syxg50-extracted
python3 -m unittest tools/test_extract_syxg50_tables_from_dll.py
```

It writes the matching voice-table and waveform resources byte-for-byte plus `syxg50_resources.json`, including the decoded flag, segment lengths, resource names, file sizes and CRC32 values. It reports whether the pair matches one of the known SXG-Create CRC fingerprints, but does not decrypt, unscramble or guess when multiple pairs exist. Five synthetic tests cover header validation, pair matching, ambiguous resources and missing matches. The helper has not yet been tested against a real Yamaha DLL because none of the available local files contains that DLL.

Source: https://github.com/spessasus/syxg2sfe/blob/master/src/convert/extract_rom.py

## 8. Known CRC32 fingerprints

SXG-Create's `utility/dataCRCs.py` records these reference fingerprints:

| Variant | Voice table CRC32 | Wave file CRC32 | State |
|---|---:|---:|---|
| S-YXG50 2.0 MB | `B23C8878` | `BC2AA577` | Encrypted |
| S-YXG50 4.1 MB | `32919DF0` | `10F63E24` | Decrypted |
| Vampire.dll / BSM | `6D4930CC` | `8E49DE70` | Separate derivative format |

These checksums are more reliable than filenames. When a candidate pair becomes available, calculate CRC32 for both files before attempting decoding or comparing sample addresses. A decrypted-looking file with the wrong checksum should not be silently accepted as the reference pair.

Source: https://github.com/Soundshock/SXG-Create/blob/main/dataCRCs.py

## 9. Boundaries for the CS1x reconstruction

This evidence can support future software-side comparison of MU-family voices, sample zones, loop metadata and sample conversion. It cannot establish:
- CS1x-specific PRE Performance voice records or layer control values.
- Physical CS1x IC20/IC21 chip-select polarity, address-line wiring or ROM windows.
- That the MU50 4 MiB waveform candidate is a direct physical read of CS1x IC20.
- The content of CS1x Wave ROM 2 (IC21 / MSM534021B).
- SWP00 register calibration for the CS1x board.

Keep `Swp00WaveBusMap` empty until physical traces or genuine CS1x dumps establish the IC20/IC21 windows. Do not populate CS1x AWM2 sample descriptors directly from S-YXG50 TBL entries without an explicit conversion and source provenance.
