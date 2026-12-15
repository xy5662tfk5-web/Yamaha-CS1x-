# QS300 ↔ MU50 Wave Number / Wave ID crosswalk hypothesis

**Status: promising numeric crosswalk candidate; not yet proven.** This note keeps the QS300 user-voice selectors separate from MU50 firmware descriptors and from the CS1x factory AWM2 catalogue.

## 1. Exact shared Wave ROM bytes

The supplied QS300 archive contains:
- xq057c0.ic10 — 2 MiB;
- xq058c0.ic11 — 2 MiB.

The supplied MU50 archive contains:
- xq057c0.ic18 — 2 MiB;
- xq058c0.ic19 — 2 MiB.

Concatenating each pair in MAME's declared order produces two byte-identical 4-MiB images:

| Fingerprint | Combined result |
|---|---|
| Size | 4,194,304 bytes |
| CRC32 | 4261C0BC |
| SHA-1 | 5286b933976f9e3a9ca82523b8d591b616cf9479 |
| SHA-256 | 9756a9371d3c057b6fd7e1d6716c5e31fac9515356d056ab1ce651306a53ace9 |

MAME's QS300 driver explicitly comments that the QS300 pair is identical to the MU50 waveform ROMs. The local comparison of the two user-supplied archives independently confirms byte-for-byte identity.

This is waveform-content evidence. It does not by itself prove that the host firmware uses identical Wave Number tables or bus-base addresses.

## 2. QS300 voice-database Wave Numbers

The 1,088 records in qs300Voices.zip contain 2-byte 14-bit Wave Numbers in each element. The associated workbook's Used Tables sheet supplies the names for the active selectors.

Audit of the active element records:
- 2,213 active elements across 1,088 voices;
- 164 unique Wave Numbers;
- used values range from 1 through 243;
- all 164 active values have a name in the workbook lookup table;
- examples: 0x25 = Grand, 0x5F = Saw, 0xE3 = Pad 2, 0xEC = Itopia.

The workbook is an enthusiast collection of user-created/downloaded QS300 voices, not a factory-only voice ROM dump. Its Wave Number names are QS300 workbook labels.

## 3. MU50 firmware Wave ID groups

The MU50 v1.05 parser extracts:
- 1,141 sample descriptors;
- 247 16-bit sample-set pointer entries (including the terminal sentinel);
- 246 Wave ID groups, numbered 0–245;
- 186 unique Wave IDs referenced by the MU50 Normal Voice records.

A separate audit across three supplied MU50 firmware images reports that the sample-descriptor tables and sample-set pointer tables are byte-identical across all three versions.

All 164 unique active QS300 Wave Number values fall inside the MU50 Wave ID group range 0–245. There are no numeric selector values missing from the MU50 group index.

### Example: QS300 Grand, Wave Number 0x25

The corresponding MU50 numeric group candidate is Wave ID 37. Its group contains 14 descriptors (indices 179–192), and the audited MU50 sample set covers the full 0–127 note range without gaps or overlaps. In the user-supplied MU50 firmware reference, these descriptors resolve to actual byte spans inside the exact shared 4-MiB Wave ROM image.

This makes Grand / 0x25 → MU50 Wave ID 37 → MU50 descriptors 179–192 an excellent first experiment. It is not yet a proven cross-model mapping.

## 4. Why this is not yet proof of identical numbering

The current evidence establishes:
1. the physical 4-MiB Wave ROM contents are byte-identical;
2. QS300 voice records contain 14-bit Wave Numbers;
3. MU50 firmware contains 14-bit Wave ID set indices;
4. every active QS300 numeric Wave Number has a corresponding MU50 Wave ID group.

It does **not** establish that Yamaha deliberately assigned the same semantic number to each waveform in both models. Matching ranges and set membership are a strong clue, but they are not a documented cross-model table. The QS300 Address Offset field is also a separate per-element parameter; do not reinterpret it as a raw SWP00 sample start address. The official QS300 parameter table gives it its own 14-bit field at element address 0x4D.

## 5. Recommended validation experiment

Validate a small set of named QS300 waves before generating a broad audition library:

1. Start with Grand (0x25 / decimal 37), Saw (0x5F / decimal 95), Square (0x5E / decimal 94), and Aah (0x35 / decimal 53).
2. Resolve each candidate numeric ID through the MU50 sample-set table.
3. Build sample spans using the MU50 descriptors and the exact shared Wave ROM bytes.
4. Compare the decoded sample material and key-zone splits with the expected QS300 source names/behaviour; retain the per-wave evidence and a pass/fail result.
5. Only after that, use the crosswalk as an explicitly labelled QS300 reference map. Do not promote it to a CS1x factory map.

If confirmed, this crosswalk can provide a practical route from a QS300 voice record (element switch, Wave Number, key/velocity limits, note shift and detune) to MU50 descriptor sets and real SWP00 sample spans. The QS300-specific envelope/filter/LFO parameter conversion still requires its own host-firmware trace, and neither it nor the MU50 conversion should be silently copied into the CS1x preset engine.

Sources:
- Official Yamaha QS300 Sound Lists and MIDI Data: https://data.yamaha.com/files/download/other_assets/6/320956/QS300E2.pdf
- MAME QS300 ROM region declaration: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymqs300.cpp
- MAME MU50 ROM region declaration: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu50.cpp


## 6. Direct firmware-table reuse audit (2026-12-16)

The MU50 v1.05 normalized firmware tables were searched against both QS300 CPU firmware images supplied in qs300.zip:

- QS300 SubCPU xq056e0.ic09: 512 KiB, word-swapped using MAME's ROM_LOAD16_WORD_SWAP order.
- QS300 MainCPU xq055e0.ic04 + xq320e0.ic24: 2 MiB combined in MAME's declared region order, each 1-MiB member word-swapped.

Results:
- The complete MU50 1,141 × 16-byte sample-descriptor table is not present as one contiguous byte sequence in either QS300 CPU image.
- The complete MU50 247-entry sample-set pointer table is not present as one contiguous byte sequence in either QS300 CPU image.
- No complete MU50 normal-voice table is present as one contiguous byte sequence in either QS300 CPU image.
- In the QS300 SubCPU image, 127 individual MU50 16-byte descriptor records had at least one exact byte match somewhere in the ROM (182 match instances counting repeated locations). Every matched 16-byte span is fully covered by instruction bytes emitted by the static H8 disassembly. These are executable-code byte coincidences/common instruction patterns, not a located QS300 sample-descriptor table.
- In the 2-MiB QS300 MainCPU image, only five individual 16-byte records matched somewhere; no full descriptor or pointer table was found.

This rules out the easy shortcut of copying the MU50 descriptor and Wave-ID pointer tables directly from QS300 ROM. It does **not** rule out a different QS300-specific directory format or runtime-computed sample descriptors. The current H8 direct-call walk is static and incomplete; indirect calls, computed tables and data references remain possible.

**Consequence:** keep the numeric QS300 Wave Number → MU50 Wave ID relation as a hypothesis only. The next useful reverse-engineering target is the QS300 host code that consumes a voice element's Wave Number and its Address Offset, then prepares the SWP00 streaming registers (format, 24-bit sample address, pitch, loop and start). The 16-byte MU50 records are a reference model, not verified QS300 descriptors.
