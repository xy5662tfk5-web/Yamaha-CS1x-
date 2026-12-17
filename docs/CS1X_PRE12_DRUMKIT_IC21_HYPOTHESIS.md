# CS1x PRE12 drum kits: IC21 content hypothesis and capture matrix

## Verified Yamaha documentation

The official CS1x Data List identifies Bank PRE12 as:
- Bank Select MSB = 63 (0x3F)
- Bank Select LSB = 12 (0x0C)
- Programs 1–6:
  1. TechKt A
  2. ElctrKtA
  3. JnglKt A
  4. HpHpKt A
  5. 8o8Kit A
  6. 9o9Kit A

The PRE12 Drum Assign List covers MIDI notes 13–96. It assigns dedicated drum names to many notes and marks many other cells as "Same as Capital". Examples of PRE12-specific labels include Surdo Mute/Open, Hi Q, Whip Slap, Scratch Push/Pull, Finger Snap, Metronome Click/Bell, Seq Click, BD Jungle, SD Jungle, BD HipHop, SD HipHop, T8 Kick/SN/HH, T9 Kick/SN/HH, 78-series percussion, Hit and SCR sounds.

The Blue Book explains that these are six additional "Material Voices" as drum kits and that they are used in Performance 128. It also explains that Material Voices can be selected as independent bank/program voices in Parts 5–16 in Performance mode, but they are not ordinary XG drum kits available in XG mode.

**Important correction:** the Blue Book and Data List confirm six PRE12 drum kits and their note assignments. They do **not** explicitly state that the 512-KiB IC21 stores all or any of those samples. IC21-to-PRE12 is a strong reverse-engineering hypothesis based on the extra Wave ROM capacity and the unique PRE12 percussion set, not a documented chip-content fact.

Sources:
- [Yamaha CS1x Data List, page 14](https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf#page=14)
- [About BLUE BOOK CS1x, Sound Organisation](https://medias.audiofanzine.com/files/blue-e-pdf-481500.pdf#page=3)

## What the six kits tell us

The Data List's "Same as Capital" markings are useful: each PRE12 kit does not necessarily introduce a new sample for every MIDI note. Many note assignments reuse the Capital drum assignment; the kit-specific entries define the sounds that must be located or reconstructed.

The six kits appear to focus on electronic/techno percussion families:
- TechKt A: auxiliary percussion, scratch/finger/sequence clicks, then Jungle/HipHop/SCR/Hit groups.
- ElctrKtA: T8 and T9 kick/snare/hat/tom/cymbal families.
- JnglKt A: Jungle kick/snare and electronic hat variants.
- HpHpKt A: HipHop kick/snare variants and hats.
- 8o8Kit A: 808-style kick/snare/tom/hat variants.
- 9o9Kit A: 909-style kick/snare/tom/hat variants.

These names are sample labels from the Data List; they are not AWM2 Wave Numbers and do not provide sample addresses or raw PCM bytes.

## How to use QS300/MU50 to separate Wave1 samples from IC21-only content

1. Keep the shared QS300/MU50 4-MiB Wave ROM1 and its 1,141-record AWM2 descriptor directory as the known baseline.
2. Build a crosswalk for each PRE12 note's named sample against XG/MU50/QS300 drum sounds. If an exact or strongly correlated sample is found within Wave ROM1, mark it as a Wave1 reuse candidate.
3. For samples that cannot be matched to Wave1, keep them as IC21 candidates. Do not assign a Wave ID or address from the name alone.
4. Record the same note on a real CS1x in each PRE12 program. Compare raw audio and/or dump the chip through the SWP00 host read port. The read port lets us capture the missing physical bytes once the host aperture and access handshake are confirmed.
5. Once IC21 is captured, derive the descriptor/address layout from sample boundaries and validate every PRE12 note against it.

QS300's descriptor audit found all 1,141 QS300 sample spans within the 4-MiB common Wave ROM. That proves QS300 does not contain the IC21 extension. It remains useful for recognizing/reusing shared Wave1 content and for understanding SWP00 sample formats.

## Reproducible test material

The project now includes `tools/generate_cs1x_pre12_capture_midi.py` and a regression test. Generate the fixture with:

```sh
python3 tools/generate_cs1x_pre12_capture_midi.py CS1x-PRE12-DrumKit-IC21-Capture-Test.mid
```

The resulting MIDI sends MSB 63 / LSB 12, iterates Programs 1–6 and plays notes 13–96 once per kit. It is a capture fixture for physical CS1x recordings. It must not be presented as a way to generate IC21 data from MIDI; audio recordings alone are only reference evidence, not a byte-exact mask-ROM dump.

## Structured PRE12 note map and cautious Wave1 crosswalk

The complete official table is now transcribed to `docs/CS1X_PRE12_DRUM_ASSIGNMENTS.json` (84 note rows, MIDI notes 13–96, Capital plus all six PRE12 programs). Each cell preserves three distinct states:

- `named`: the exact Yamaha label printed in the table;
- `same_as_capital`: the gray-cell legend explicitly says to reuse the Capital assignment;
- `no_assignment`: the source table prints an em dash.

This prevents an em dash from being mistaken for a missing dump, or a `Same as Capital` cell from being counted as a new PRE12 sample.

Added `tools/build_cs1x_pre12_wave1_candidate_matrix.py`. Given the structured PRE12 table, the metadata-only QS300 voice catalog and the QS300 voice→AWM2 descriptor crosswalk, it searches exact normalized name labels and adds the corresponding common-Wave1 Wave Numbers/descriptor key zones as **listening/search candidates**. It does not invent Wave IDs from similar wording. A label with no exact Wave1 catalogue match remains `no_exact_wave1_label_match`; the report explicitly forbids treating that as proof of IC21 content.

To run when the QS300 reference data files are available:

```sh
python3 tools/build_cs1x_pre12_wave1_candidate_matrix.py \
  docs/CS1X_PRE12_DRUM_ASSIGNMENTS.json \
  qs300-voice-catalog.json \
  qs300-voice-wave-crosswalk.json \
  --json-out cs1x-pre12-wave1-candidate-matrix.json
```

Regression tests are in `tools/test_build_cs1x_pre12_wave1_candidate_matrix.py` and are included in the uploaded-assets inspection CI. The catalog's waveform names originate from a community workbook, so a matching name is not a PCM identity check and must be validated by audio or physical ROM evidence.

## Evidence status

| Claim | Status |
|---|---|
| PRE12 has six drum programs, MSB 63 / LSB 12 | Verified from official Data List |
| PRE12 Drum Assign List covers notes 13–96 | Verified from official Data List |
| Blue Book says six additional Material Voices are drum kits | Verified from Blue Book |
| PRE12 kits are available to Performance Parts 5–16 but not XG mode | Verified from Blue Book |
| IC21 contains PRE12-only PCM data | Hypothesis only |
| Each unique PRE12 sample has a distinct IC21 descriptor | Unknown |
| IC21 sample address window begins at 0x400000 | Hypothesis only |
| Raw IC21 bytes reconstructed from QS300 | Not possible from the common 4-MiB QS300 ROM alone |
