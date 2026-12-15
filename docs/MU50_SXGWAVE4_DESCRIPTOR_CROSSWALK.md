# MU50 firmware sample descriptors vs S-YXG50 SXGBIN41/SXGWAVE4

## Why compare these layouts

The TAT reverse-engineering post documents a 16-byte S-YXG50 dataSeg16 sample descriptor. The repository's MU50 v1.05 firmware extractor also parses 16-byte sample descriptors. The field offsets align closely enough to justify a byte-for-byte crosswalk, but the two table populations are not interchangeable and their counts differ.

## Offset crosswalk

| Byte offset | TAT S-YXG50 descriptor label | MU50 v1.05 extractor field | Assessment |
|---:|---|---|---|
| 0 | velocity / level | attenuation | likely related gain/velocity scalar; exact polarity/curve needs source validation |
| 1 | baseKey | signed root_key | strong semantic match |
| 2 | field3 | signed fine_tune | candidate match; TAT leaves it unnamed |
| 3 | field4 | not decoded | unknown |
| 4–5 | sampleNegOffset | attack_samples | strong structural match; likely pre-loop distance/count |
| 6 | field7 | not decoded | unknown |
| 7–8 | loopEnd | loop_samples | strong structural match; units/meaning need format-aware validation |
| 9–11 | sampleBaseAddr | loop_anchor | strong match: 24-bit big-endian address |
| 12 | inputSampleRate (0x80 example) | format_code = byte >> 6; low six bits retained as format_parameter | unresolved semantic overlap; do not rename or discard either interpretation |
| 13 | outputSampleRate (0x00 example) | unknown_byte_13 | unresolved |
| 14 | keyStart | key_low | strong match |
| 15 | keyEnd | key_high | strong match |

The existing MU50 parser calculates the pre-loop byte span from bytes 4–5 according to its encoding class: PCM12 uses packed 12-bit groups; PCM8 and DPCM8 use one byte per pre-loop sample. It calculates the loop/guard span separately. The TAT description supplies the 24-bit anchor and loop-end fields but does not fully specify the format-dependent byte conversion. Keep the current MU50 span calculation as MU50-specific until a real S-YXG50 table is audited.

## Concrete TAT sample arithmetic

The TAT post gives a 16-byte example for a Snare Roll entry:

`00 2C 30 00 10 89 00 18 CC 00 5E 76 80 00 1D 1D`

Using its own field interpretation:

- baseKey = 0x2C;
- sampleNegOffset = 0x1089 = 4,233;
- loopEnd = 0x18CC = 6,348;
- sampleBaseAddr = 0x005E76 = 24,182;
- key range = 0x1D..0x1D (MIDI note 29 only).

The article's formulas yield:

- data start = 0x5E76 - 0x1089 = **0x4DED**;
- loop offset = 0x5E76 + 0x18CC = **0x7742**;
- calculated span = 0x7742 - 0x4DED = **0x2955** bytes.

The same post reports the Snare Roll wave starting at 0x4DED with length 0x2957. That is two bytes longer than the simple subtraction. The author notes that the sample length may be a few bytes shorter than the calculated loop span; the two-byte discrepancy could be endpoint/guard handling, but it is not explained conclusively. Do not bake a +2 rule into the CS1x sample-map code from this one example.

This is useful because it provides a real worked descriptor/address example for the TBL format. It is still S-YXG50 evidence, not CS1x physical ROM evidence.

## Important population mismatch

- TAT's published S-YXG50 dataSeg16 length is 0x4410 bytes, which is 1,089 records of 16 bytes.
- The repository's MU50 v1.05 firmware extractor parses 1,141 sample descriptors.
- The repository's MU50 extractor finds 247 Wave-ID sample-set pointers. The TAT dataSeg15 index is 0x01EC bytes (246 16-bit entries by raw length), so even the index population needs exact table-boundary interpretation before claiming identity.
- Therefore this is a shared-layout hypothesis / strong offset crosswalk, not evidence that the S-YXG50 and MU50 descriptor arrays are identical.

## Consequences for CS1x research

1. Reuse the offset crosswalk to guide interpretation of CS1x/MU50 AWM2 metadata only where the CS1x firmware or physical dumps independently support it.
2. Keep SXGBIN41.TBL bank selectors, dataSeg15/16, MU50 v1.05 firmware descriptors and CS1x factory Performance selectors in separate provenance namespaces.
3. Do not copy S-YXG50 22,050-Hz unsigned mono PCM assumptions into the CS1x's SWP00 physical ROM map.
4. Resolve bytes 0, 2, 12 and 13 with original DLL/resource comparisons and a known-good encoded/decoded TBL pair.
5. Preserve all 16 raw bytes in any exported record; unknown bytes are evidence, not padding.

## Sources

- TAT S-YXG50 reverse-engineering notes: https://tat.midishow.com/t/topic/44439 (sections dataSeg15/16 and SXGWAVE4.TBL).
- Repository MU50 v1.05 parser: tools/extract_mu50_tables.py and docs/MU50_V105_TABLE_EXTRACTION.md (firmware fingerprint pinned to MU50 v1.05; not CS1x firmware).
- The MU50 v1.05 firmware image is a comparison reference only. Its 512-KiB H8/3003 program ROM is not CS1x IC15.
