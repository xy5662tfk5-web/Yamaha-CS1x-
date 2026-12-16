# QS300 MAME ROM-set audit and region handling

## Purpose

The MAME QS300 ZIP is a complete six-file machine ROM set, not just a SWP00 sample-ROM pair. The audit utility verifies each member against the exact fingerprints in MAME's `ROM_START(qs300)` declaration, reconstructs the four logical regions, and preserves the different load transformations.

No ROM binaries are committed to this repository. The tool reads a user-supplied `qs300.zip`; extraction, when requested, writes region images only to the chosen local output directory.

## MAME region inventory

| Region | Member | Capacity | MAME load operation | Region offset |
|---|---|---:|---|---:|
| Main H8/3002 | `xq055e0.ic04` | 1 MiB | `ROM_LOAD16_WORD_SWAP` | `0x000000` |
| Main H8/3002 | `xq320e0.ic24` | 1 MiB | `ROM_LOAD16_WORD_SWAP` | `0x100000` |
| Sub H8/3002 | `xq056e0.ic09` | 512 KiB | `ROM_LOAD16_WORD_SWAP` | `0x000000` |
| SWP00 Wave region | `xq057c0.ic10` | 2 MiB | `ROM_LOAD` sequential | `0x000000` |
| SWP00 Wave region | `xq058c0.ic11` | 2 MiB | `ROM_LOAD` sequential | `0x200000` |
| LCD controller CGROM | `t6963c_0101.bin` | 1 KiB | `ROM_LOAD` unchanged | `0x000000` |

MAME declares QS300's waveform region as `ROM_REGION16_LE(0x400000, "swp00", 0)`; the two waveform chips are nevertheless loaded as plain sequential byte arrays, not word-swapped. The CPU ROMs are each declared with `ROM_LOAD16_WORD_SWAP` and must be byte-pair swapped when constructing the CPU-visible region images.

## Verified fingerprints

The archive supplied to the project matches all six raw member fingerprints:

| Member | CRC32 | SHA-1 |
|---|---|---|
| `xq055e0.ic04` | `ABDBCC1F` | `998c3cd5b14d407cb0e1fcdea9a9f585cf73fe5a` |
| `xq320e0.ic24` | `5FE1A151` | `7e06716795fdd24e33a922a1f3fe77e6082b2abb` |
| `xq056e0.ic09` | `FF0ED0F9` | `be80b5e7c701db708e435c2c825d562cf20a284e` |
| `xq057c0.ic10` | `D4ADBC7E` | `32f653c7644d060f5a6d63a435ae3a7412386d92` |
| `xq058c0.ic11` | `7B68F475` | `adf68689b4842ec5bc9b0ea1bb99cf66d2dec4de` |
| `t6963c_0101.bin` | `547D118B` | `0dd3e3acd3d47e6ece644c98c390fc86587373e9` |

The combined 4-MiB SWP00 region has CRC32 `4261C0BC` and SHA-1 `5286b933976f9e3a9ca82523b8d591b616cf9479`. It is byte-identical to the MAME MU10 `xr709a0.ic11` Wave ROM image. The same waveform bytes are declared by MAME for QS300/EOS B900, MU50, MU10, DB50XG and DB60XG layouts.

## Reproduce the audit

Audit and print a JSON report without writing ROM images:

```sh
python3 tools/audit_qs300_mame_rom_set.py /path/to/qs300.zip \
  --json-out qs300-romset-audit.json
```

To additionally construct the four normalized region files in a local directory:

```sh
python3 tools/audit_qs300_mame_rom_set.py /path/to/qs300.zip \
  --output-dir /path/to/qs300-regions
```

The output images are `maincpu.bin`, `subcpu.bin`, `wave1.bin` and `lcd-cgrom.bin`. No CS1x ROM image or CS1x address window is inferred from them.

## Bind the QS300 bundle to the same source set

The QS300 reference-bundle generator now accepts an optional full ROM-set argument:

```sh
python3 tools/build_qs300_reference_bundle.py \
  qs300-voice-catalog.json \
  qs300-awm2-directory-audit.json \
  /path/to/qs300.zip \
  --qs300-rom-set /path/to/qs300.zip \
  --output /path/to/QS300-Reference-Runtime
```

With `--qs300-rom-set`, bundle generation requires:
1. all four MAME regions to pass their raw member size/CRC32/SHA-1 checks;
2. the extracted AWM2 directory's raw SubCPU fingerprint and normalized-image SHA-256 to match the SubCPU ROM in that exact ZIP;
3. the Wave ROM passed to the sample-map builder to match the SWP00 region in that same ZIP.

The generated `qs300-romset-audit.json` and `bundle-manifest.json` retain the source-region evidence. Only the SWP00 Wave image is installed in the shared RuntimeBundle's sample-memory image; the QS300 CPU ROMs are not substituted for CS1x IC15 firmware.

## Boundary relative to CS1x

This closes the provenance chain for the **QS300 reference set**. It does not prove that QS300 main/SubCPU firmware is compatible with CS1x, does not give the CS1x H8 its QS300 dual-CPU/mailbox topology, and does not establish the CS1x IC20/IC21 physical SWP00 address decode.

CS1x IC20 remains a high-confidence 4-MiB content candidate because its XR709A00 device identity matches the shared MAME waveform region; a direct dump from the user's CS1x board is still not available. CS1x IC21 is a separate 512-KiB XS291A00/MSM534021B device and remains `NO_DUMP`. The audit does not fabricate or infer a Wave ROM2 image.

## Primary source

- MAME QS300 / EOS B900 region and member declarations: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymqs300.cpp
- MAME SWP00 sample streaming/device implementation: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp

## QS300 audition Performance key-window correction

The synthetic CS1x-format Performance wrappers used to transport the QS300 community voice catalogue are not QS300-native Performance SysEx. The generator must explicitly set each layer's note limits to MIDI 0..127. Leaving the default payload fill (0x40) in both fields creates a 64..64 split and makes the entire bank respond at only one key.

`tools/build_qs300_reference_bundle.py` now writes note-limit low/high as `0x00/0x7F` for every generated layer. Regression coverage checks all 9 transport banks × 128 slots × 4 layers. The existing uploaded reference bundle was also corrected in-place at the transport layer: all 4,608 layer SysEx packets were checksum-recomputed and independently re-validated. This does not modify Wave ROM bytes, AWM2 sample addresses, or the still-provisional QS300 pitch/control translation.

The corrected package is named `Yamaha-QS300-MAME-SWP00-Reference-Bundle-Audited-MultiNote.zip`. Its `performance-note-range-audit.json` records the nine banks, 1,152 Performance slots and 4,608 corrected/checksum-verified layer packets.

## SubCPU cents-to-pitch lookup now included in the ROM-set audit

The normalized SubCPU region is also checked for its 1,201-entry pitch mantissa table at `0x2D99A`. The extractor verifies its 2,402 bytes against SHA-256 `827a7952c5ae7f22cdcd0c6e2c8ee6be13ad1ca68014796f257d8d1a4a60cac8`, then validates every big-endian word against:

```text
round(2048 × 2^(-cents / 1200))
```

The observed first word is `0x0800`, the final word is `0x0400`, and the table contains 999 unique values. The full-set audit now carries this result in `pitch_curve`; a full-set reference bundle includes it in `bundle-manifest.json` as well as in `qs300-romset-audit.json`.

This confirms the fractional-octave mantissa curve and the neutral `0x0800` baseline coefficient. It does not claim the full QS300 voice pitch path is ported: the H8's preceding voice/part tuning additions, exponent normalization branches and positive-octave bounds still need to be replicated and tested. The existing generic SWP00 pitch encoder remains the playback implementation until that model-specific path is validated.

## QS300 MEG / effects metadata from the same SubCPU ROM

The full-set audit now also attaches two read-only reports extracted from the verified normalized SubCPU region:

- `meg_register_index_tables` contains QS300 host profile index lists for MEG offset and constant registers.
- `meg_effect_parameter_maps` contains the 128-word scalar parameter LUT, Rotary/Tremolo register groups, depth/phase/EQ/wet-dry lookup data and statically traced handler paths.

These records are QS300-specific. They identify tables and destination registers, not a finished effects image: the firmware copies or calculates many 16-bit coefficient values from live SubCPU RAM (including addresses around `0x600064`) before committing them to SWP00. The extractor explicitly marks `runtime_values_extracted=false` and `complete_meg_image_extracted=false`. The reference bundle keeps these reports for further DSP work but does not install a QS300 MEG profile into the CS1x runtime.
