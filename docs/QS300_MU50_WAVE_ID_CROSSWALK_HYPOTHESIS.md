# QS300 ↔ MU50 AWM2 directory and Wave Number crosswalk

**Status: numeric Wave Number ↔ Wave ID directory mapping is confirmed by firmware lookup code and byte-identical directory tables.** This is not yet a CS1x factory PRE map or a complete QS300/CS1x voice conversion.

## 1. Exact shared waveform ROM data

The supplied QS300 archive contains:
- `xq057c0.ic10` — 2 MiB;
- `xq058c0.ic11` — 2 MiB.

The supplied MU50 archive contains:
- `xq057c0.ic18` — 2 MiB;
- `xq058c0.ic19` — 2 MiB.

Concatenating each pair in MAME's declared order produces two byte-identical 4-MiB images:

| Fingerprint | Combined result |
|---|---|
| Size | 4,194,304 bytes |
| CRC32 | `4261C0BC` |
| SHA-1 | `5286b933976f9e3a9ca82523b8d591b616cf9479` |
| SHA-256 | `9756a9371d3c057b6fd7e1d6716c5e31fac9515356d056ab1ce651306a53ace9` |

MAME's QS300 driver explicitly comments that the QS300 pair is identical to the MU50 waveform ROMs. The independent comparison of the supplied archives confirms byte identity.

This establishes waveform-content identity between those QS300 and MU50 dumps. It does not prove a physical CS1x IC20 readback, even though IC20 has the same XR709A00 part identity.

## 2. QS300's actual AWM2 directory in SubCPU ROM

The QS300 SubCPU ROM is `xq056e0.ic09`:
- Size: 512 KiB;
- CRC32: `FF0ED0F9`;
- SHA-1: `be80b5e7c701db708e435c2c825d562cf20a284e`;
- normalization: 16-bit word swap as specified by MAME's `ROM_LOAD16_WORD_SWAP`.

The normalized QS300 image contains:

| Table | Normalized ROM address | Entries | Layout |
|---|---:|---:|---|
| Sample descriptor array | `0x3F748` | 1,141 | 16 bytes each |
| Wave Number lookup | `0x43E98` | 247 | 16-bit offsets, including terminal sentinel |

The 247 pointer words partition the 1,141 sample descriptors into 246 Wave Number groups (indices 0–245). Each pointer is a byte offset from the beginning of the descriptor array; each is aligned to a 16-byte record. The terminal word equals `0x4750`, exactly `1141 × 16`.

### Firmware routine that consumes the directory

The H8/3002 routine at `0x005C82` provides direct code evidence of the lookup:

1. It reads the two element Wave Number bytes.
2. It constructs the 14-bit selector as `(high << 7) | low`.
3. It reads the corresponding 16-bit entry from the table at `0x43E98 + 2 × WaveNumber`.
4. It adds `0x3F748` to obtain a pointer into the descriptor array.
5. It checks the current note against descriptor bytes `+0x0E` and `+0x0F` (the upper bound is masked to seven bits).
6. If the note does not fit and the record is not marked terminal, it advances by 16 bytes and tests the next sample descriptor in that Wave Number group.

The routine is called by QS300 voice-processing paths at `0x0061C6` and `0x006778`, after element/part checks. Thus Wave Number is not merely a workbook label: the QS300 firmware itself uses it as the selector into this exact directory.

## 3. Exact cross-model table comparison

The MU50 v1.05 firmware places the corresponding arrays at different locations:

| Table | QS300 normalized address | MU50 normalized address |
|---|---:|---:|
| 1,141 × 16-byte descriptors | `0x3F748` | `0x707E6` |
| 247 × 16-bit pointers | `0x43E98` | `0x74F36` |

After normalizing each ROM using its declared 16-bit word-swap order, the complete tables compare byte-for-byte:

- Descriptor array SHA-256: `9969ef15c87c84eb0c63ab7e02d582288f45c71349e20a74e90046d32b275887`.
- Wave Number / Wave ID pointer array SHA-256: `3865083fac70ee9a7da01e5f8b2c42a7c0a32d8fecebedbe90b0fe8bd34b9659`.

Both hashes are identical in QS300 and MU50. Therefore the numeric Wave Number used by QS300 and the Wave ID group index used by MU50 address the same descriptor group in these firmware versions. This is stronger than matching selector ranges or names: the lookup arrays and every 16-byte record are identical.

### Example: Grand — Wave Number 37 (`0x25`)

The QS300 community voice workbook labels Wave Number 37 as Grand. The shared directory resolves it to:
- first descriptor: 179;
- descriptor count: 14;
- descriptor indices: 179–192.

This group covers the full 0–127 key range in the MU50 descriptor audit. The Wave Number-to-directory mapping is confirmed. The human-readable "Grand" label still comes from the community workbook and is not a Yamaha-published waveform-name table.

## 4. QS300 voice data connection

The supplied `qs300Voices.zip` workbook contains 1,088 complete QS300 voice dumps. The validated database consists of 392-byte framed SysEx messages carrying a 381-byte data block:
- 61-byte Voice Common;
- four 80-byte Element records.

Across the 1,088 voices there are 2,213 active elements and 164 distinct active Wave Numbers. Every active Wave Number is inside the confirmed 0–245 directory range. The voice records include per-element Wave Number, key and velocity ranges, Note Shift, Detune, envelope/filter parameters and an Address Offset field.

This gives a concrete end-to-end data relationship:

`QS300 Voice SysEx → active Element → 14-bit Wave Number → QS300 pointer table → one or more 16-byte sample descriptors → 4-MiB shared SWP00 Wave ROM`.

The element's Address Offset field at element address `0x4D` remains a separate parameter. Do not reinterpret it as a raw physical sample-ROM address; its use in the complete host-side setup calculation still needs tracing.

## 5. What this means for the CS1x project

### Safe to reuse now

1. **SWP00 device model:** the existing portable SWP00 renderer remains the common sound-chip layer.
2. **Wave ROM 1 candidate:** the QS300/MU50 4-MiB image is a strong data reference for CS1x IC20 because it matches the XR709A00 same-part candidate. It is still not a physical CS1x IC20 dump.
3. **AWM2 sample directory schema:** the 16-byte records, 1,141 descriptor count, and Wave ID pointer index are a proven common directory format between these QS300 and MU50 firmware images.
4. **Sample decoding and read-footprint code:** the existing SWP00 PCM16/PCM12/PCM8/DPCM decoders and read-footprint validator can be reused for records decoded from this directory.
5. **Voice-parser fixtures:** QS300 Voice Common + four 80-byte elements give a concrete multi-element format for a separate QS300 reference front end.

### Must remain model-specific

- QS300 has two H8/3002 CPUs and maps the SWP00 register block at `0x200000–0x2007FF` in its SubCPU space.
- CS1x has one H8/3002 main CPU, a separate MKS2 controller and a different candidate SWP00 host window (`0x400000–0x4007FF`); it must not inherit the QS300 dual-CPU/mailbox map.
- QS300 host code that converts voice parameters into SWP00 pitch, AEG/FEG, LFO and mixer bytes must be traced as QS300 behavior first. Do not silently copy those numbers into CS1x PRE performances.
- QS300 MEG profile tables select register indices; coefficient values are assembled from QS300 runtime RAM. They are not directly transferable CS1x effect presets.
- CS1x's second Wave ROM IC21 (512 KiB) remains undumped, and the CS1x factory PRE element-to-wave mapping still requires CS1x-specific evidence.

## 6. Correction to the earlier search note

An earlier search checked the MU50 table addresses directly inside the QS300 ROM and concluded that no complete directory existed there. That conclusion was based on the wrong offsets and is superseded. The actual QS300 directory is at `0x3F748` and `0x43E98`; at those locations it matches the MU50 arrays exactly.

## 7. Reproducible extraction

The repository tool:

```sh
python3 tools/extract_qs300_awm2_tables.py /path/to/qs300.zip \
  --mu50-rom /path/to/mu50.zip \
  --json-out qs300-awm2-directory-audit.json
```

checks both ROM fingerprints, performs each 16-bit word swap in memory, validates pointer ordering/alignment/terminal range, exports all 246 Wave Number groups and compares the full tables. It writes metadata only; it does not copy ROM bytes into the repository.

Tests:
```sh
python3 -m unittest discover -s tools -p 'test_extract_qs300_awm2_tables.py' -v
```

Sources:
- MAME QS300 ROM declaration and CPU maps: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymqs300.cpp
- MAME MU50 ROM declaration: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu50.cpp
- MAME SWP00 device/register model: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp
- Official Yamaha QS300 Sound Lists and MIDI Data: https://data.yamaha.com/files/download/other_assets/6/320956/QS300E2.pdf
