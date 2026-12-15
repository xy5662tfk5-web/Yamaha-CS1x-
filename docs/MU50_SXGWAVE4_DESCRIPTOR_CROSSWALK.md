# MU50 firmware sample descriptors vs S-YXG50 SXGBIN41/SXGWAVE4

## Why compare these layouts

The TAT reverse-engineering post and the later SenseAB Gist both describe 16-byte S-YXG50 dataSeg16 records. The repository's MU50 v1.05 firmware extractor also parses 16-byte sample descriptors. The offsets align, but the field widths/semantics are not fully settled and the table populations differ. This is a crosswalk, not an assertion that the tables are identical.

## Current 16-byte S-YXG50 candidate layout

The later Gist parser's WAVE_FIELDS uses the following layout:

| Byte offset | Gist parser label | Width | Interpretation / confidence |
|---:|---|---:|---|
| 0 | velocity | 1 | parser comment: 0 = most sensitive; gain/velocity semantics not independently validated |
| 1 | baseKey | 1 | signed root/base key |
| 2 | tone | 1 | cents/fine tuning candidate |
| 3–5 | sampleNegOffset | 3 | 24-bit big-endian pre-start offset |
| 6–8 | loopStart | 3 | 24-bit big-endian offset from base address to loop point |
| 9–11 | sampleBaseAddr | 3 | 24-bit big-endian sample/loop anchor |
| 12 | sampleFlags | 1 | conflicting interpretations; see below |
| 13 | unknown_13 | 1 | unknown |
| 14 | keyStart | 1 | lower key bound |
| 15 | keyEnd | 1 | upper key bound; parser uses bit 7 as “last entry in layer” |

The TAT article's earlier partial structure labels bytes 4–5 as a 16-bit sampleNegOffset, byte 6 reserved, bytes 7–8 as a 16-bit loopEnd, bytes 9–11 as sampleBaseAddr, byte 12 as inputSampleRate and byte 13 as outputSampleRate. Its worked example has zero in bytes 3 and 6, so both the 16-bit and 24-bit offset readings produce the same values. The later Gist parser treats bytes 3–5 and 6–8 as full 24-bit values; this is the more general candidate, but it still needs validation against an original table and DLL behavior.

**Byte 12 is internally inconsistent in the Gist:** its WAVE_FIELDS comment describes bit 0 as an 8/16-bit selector and bits 1/2 as possible loop/interpolation flags, while parse_wave_entry() actually tests bit 7 (0x80) to choose 8-bit versus 16-bit data. The older TAT article calls 0x80 an input sample rate (22,050 Hz) and 0x00 an output sample rate (44,100 Hz). These are competing interpretations, not a resolved field definition. Preserve the raw byte and do not activate a production bit mask from this evidence alone.

## MU50 v1.05 extractor crosswalk

| Byte offset | S-YXG50 candidate | MU50 v1.05 parser | Assessment |
|---:|---|---|---|
| 0 | velocity | attenuation | related scalar; exact transfer not proven |
| 1 | baseKey | signed root_key | strong offset/meaning match |
| 2 | tone | signed fine_tune | plausible match |
| 3–5 | 24-bit sampleNegOffset | parser currently reads bytes 4–5 as attack_samples | parser may be missing the high byte at offset 3; do not silently change MU50 extraction without validating firmware layout |
| 6–8 | 24-bit loopStart | parser currently reads bytes 7–8 as loop_samples | parser may be missing the high byte at offset 6 |
| 9–11 | sampleBaseAddr | loop_anchor | strong offset match |
| 12 | sampleFlags / conflicting rate interpretation | format_code = byte >> 6; low six bits retained | semantic conflict; preserve raw byte |
| 13 | unknown_13 / conflicting output-rate interpretation | unknown_byte_13 | unknown |
| 14–15 | keyStart/keyEnd | key_low/key_high | offsets match; bit-7 terminator semantics need to be preserved separately |

The current MU50 extractor is pinned to the MU50 v1.05 program-ROM fingerprint and was built from its own documented table offsets. The crosswalk does not prove that its parser should be changed to the S-YXG50 interpretation. It does identify an audit target: compare the raw MU50 descriptor bytes and source firmware table definition to determine whether offsets 3 and 6 carry meaningful high bytes or are reserved/zero in that firmware revision.

## Concrete TAT sample arithmetic

The TAT post gives a Snare Roll entry:

`00 2C 30 00 10 89 00 18 CC 00 5E 76 80 00 1D 1D`

Using the TAT interpretation:

- baseKey = 0x2C;
- sampleNegOffset = 0x001089 = 4,233 (24-bit candidate; earlier 16-bit reading uses bytes 4–5 and gives the same value because byte 3 is zero);
- loopStart/loopEnd = 0x0018CC = 6,348 (24-bit candidate; earlier 16-bit reading uses bytes 7–8 and gives the same value because byte 6 is zero);
- sampleBaseAddr = 0x005E76 = 24,182;
- key range = 0x1D..0x1D (MIDI note 29 only).

The published formulas yield:

- data start = 0x5E76 - 0x1089 = **0x4DED**;
- loop offset = 0x5E76 + 0x18CC = **0x7742**;
- calculated span = 0x7742 - 0x4DED = **0x2955** bytes.

The same post reports a wave length of 0x2957, two bytes longer than the simple subtraction. That difference may be endpoint/guard handling, but it is not explained conclusively. Do not bake a +2 rule into CS1x sample-map code from this one example.

## Important population mismatch

- TAT's published S-YXG50 dataSeg16 length is 0x4410 bytes = 1,089 records of 16 bytes.
- The repository's MU50 v1.05 firmware extractor parses 1,141 sample descriptors.
- The MU50 extractor finds 247 Wave-ID sample-set pointers. The TAT dataSeg15 index is 0x01EC bytes = 246 16-bit entries by raw length; exact boundary interpretation remains open.
- Therefore the arrays are not proven identical even though the records are 16 bytes and several offsets align.

## Consequences for CS1x research

1. Preserve all 16 raw bytes and source provenance.
2. Keep SXGBIN41.TBL, MU50 v1.05 firmware descriptors and CS1x factory Performance selectors in separate namespaces.
3. Do not copy S-YXG50 22,050-Hz unsigned mono PCM assumptions into the CS1x physical SWP00 ROM map.
4. Audit bytes 3, 6, 12, 13 and keyEnd bit 7 before reusing any parser logic.
5. Do not change the existing MU50 extractor's field widths until its own v1.05 raw table bytes independently validate the change.

## Sources

- TAT S-YXG50 reverse-engineering notes: https://tat.midishow.com/t/topic/44439 (dataSeg16 and SXGWAVE4 sections).
- SenseAB Gist, especially WAVE_FIELDS and parse_wave_entry: https://gist.github.com/senseab/545ef2745a2c8cfbfd60540dd48ca343.
- Repository MU50 v1.05 parser: tools/extract_mu50_tables.py and docs/MU50_V105_TABLE_EXTRACTION.md. Its input is MU50 v1.05 firmware, not CS1x IC15.
