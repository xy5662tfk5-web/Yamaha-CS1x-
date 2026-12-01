# TD01 Bank/Program Layer Parameter Variation

## Source and counting method

This report is generated from the TD01 Performance inspection artifact produced by CI run 46568736320. The analyzer groups each 41-byte layer payload by its first three selector bytes:

- byte 0: Bank Select MSB;
- byte 1: Bank Select LSB;
- byte 2: raw MIDI Program Change (0–127).

The human-facing Yamaha Data List program number is raw Program Change + 1.

The report contains 1,048 inspected layer rows, 450 unique full payloads and 224 distinct Bank/Program selectors. Of those selectors, 74 have at least one raw parameter byte that varies across the observed records. The 1,048 rows include repeated records from individual Performance files and the extracted 128-slot bank; they are not 1,048 independent voices or controlled measurements.

## Bank coverage

| Bank MSB:LSB | Layer rows | Selectors | Selectors with varying controls |
|---|---:|---:|---:|
| 0:0 | 6 | 2 | 0 |
| 0:1 | 26 | 5 | 2 |
| 0:3 | 32 | 7 | 4 |
| 0:6 | 56 | 4 | 3 |
| 0:8 | 2 | 1 | 0 |
| 0:12 | 76 | 9 | 3 |
| 0:16 | 3 | 2 | 0 |
| 0:17 | 2 | 1 | 0 |
| 63:0 (PRE00) | 291 | 40 | 14 |
| 63:1 (PRE01) | 103 | 20 | 6 |
| 63:2 (PRE02) | 91 | 17 | 6 |
| 63:3 (PRE03) | 101 | 19 | 7 |
| 63:4 (PRE04) | 61 | 23 | 7 |
| 63:5 (PRE05) | 56 | 22 | 7 |
| 63:6 (PRE06) | 63 | 23 | 7 |
| 63:7 (PRE07) | 63 | 22 | 7 |
| 63:8 (PRE08) | 2 | 1 | 0 |
| 63:12 (PRE12) | 4 | 1 | 1 |
| 64:0 (SFX) | 10 | 5 | 0 |

Total: 1,048 layer rows and 224 Bank/Program selectors. Bank MSB 0 entries are XG normal banks; MSB 63 are Performance banks; MSB 64/LSB 0 is SFX.

## Most frequently varying fields within a selector

The number below counts how many of the 224 selector groups had more than one value for that field. It is not a count of distinct raw values across the whole collection.

| Field | Selector groups where it varied |
|---|---:|
| reverbSend | 55 |
| chorusSend | 37 |
| filterResonanceRaw | 36 |
| filterCutoffRaw | 34 |
| volume | 32 |
| velocitySensitivityOffsetRaw | 25 |
| ampEgSustainLevelRaw | 23 |
| velocitySensitivityDepth | 23 |
| ampEgAttackRaw | 21 |
| ampEgDecayRaw | 21 |
| panRaw | 21 |
| noteShiftRaw | 20 |
| ampEgReleaseRaw | 19 |
| detuneLowRaw | 16 |
| filterEgAttackRaw | 16 |
| filterEgDecayRaw | 16 |
| filterEgSustainRaw | 15 |
| filterEgReleaseRaw | 14 |
| variationSend | 14 |
| playModeRaw | 13 |

This suggests a sensible order for future reverse-engineering experiments: begin with layer mix/routing controls (Reverb/Chorus/Variation, volume and pan), then filter and envelope values, then velocity sensitivity, detune and pitch-related controls. It does **not** reveal how any byte is converted to SWP00 register units or time constants.

## High-observation Bank/Program groups

Examples with many rows and multiple unique payloads:

| Bank | Yamaha Program | Rows | Unique payloads | Varying fields |
|---|---:|---:|---:|---:|
| 63:0 | 76 | 106 | 52 | 28 |
| 0:12 | 76 | 34 | 16 | 23 |
| 63:1 | 48 | 34 | 14 | 11 |
| 63:0 | 110 | 32 | 16 | 26 |
| 0:6 | 84 | 28 | 5 | 5 |
| 63:2 | 85 | 28 | 5 | 5 |
| 63:3 | 85 | 28 | 5 | 5 |
| 63:1 | 74 | 18 | 6 | 3 |
| 63:2 | 8 | 18 | 6 | 3 |
| 63:3 | 8 | 18 | 6 | 3 |

These groups are good candidates for a later controlled comparison because the same selector occurs with several distinct layer parameter payloads. They are not yet proof that all changes are audible or map one-to-one to SWP00 registers.

## Interpretation boundary

- A field varying within the same Bank/Program group is evidence that Performance layers can override that control while keeping the same selected voice.
- A field constant in a group may simply not have been changed in the supplied tutorial/factory data.
- Repeated payloads may reflect multiple appearances of the same layer in different files or a full bank extraction; they must not be treated as statistically independent samples.
- The report keeps raw values only. It does not estimate AEG/FEG/PitchEG/filter/LFO curves and does not invent SWP00 register writes.
- The next authoritative source remains H8 firmware traces or controlled captures from a CS1x.

## Reproduction

CI run 46568736320 produced the source artifact:
https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/46568736320

The JSON source in that artifact is `td01-review/layer_parameter_distribution.json`. Rebuild it with:

    python3 tools/summarize_cs1x_layer_payloads.py \
      --input build/td01-review \
      --json build/td01-review/layer_parameter_distribution.json \
      --markdown build/td01-review/layer_parameter_distribution.md
