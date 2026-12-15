# MU50 v1.05 voice/sample table extraction

The repository includes a metadata-only extractor for a user-supplied Yamaha MU50 v1.05 program ROM. It is a research aid for the CS1x XG/Multi comparison path; it is **not** a CS1x factory voice-map generator or a physical CS1x ROM decoder.

## Supported input

- Raw file `xr174c0.ic7`, or a ZIP containing exactly one file with that basename.
- The input is accepted only when it is 512 KiB and matches the known MU50 v1.05 fingerprint: CRC32 `902520A4`, SHA-1 `9ca892920598f9fdf08544dac4c0e54e7d46ee3c`.
- Other MU50 firmware revisions are rejected because their table offsets differ.
- The parser swaps bytes in each 16-bit word before reading the documented v1.05 metadata tables.

## Run locally

    python3 tools/extract_mu50_tables.py /path/to/mu50.zip \
      --wave1 /path/to/combined-wave-rom-1.bin \
      --json mu50-v105-tables.json

The optional Wave ROM argument is one combined 4 MiB image. The audit calculates the **nominal SWP00 source-position read footprint** for each descriptor using the SWP00 reader paths, then checks its exact byte interval against that image. It does not copy ROM bytes or export WAV samples.

## MU50 v1.05 descriptor fields

Each firmware sample descriptor is 16 bytes. Important fields:

| Offset | Meaning |
|---|---|
| 0 | Attenuation |
| 1–2 | Root/coarse key and fine tune |
| 4–5 | Number of samples before the loop anchor (`attack`) |
| 7–8 | Number of samples in the loop (`loop`) |
| 9–11 | 24-bit big-endian loop-anchor byte address |
| 12 bits 7–6 | Format code: `01` = packed 12-bit PCM, `10` = 8-bit PCM, `11` = compressed DPCM; `00` is reserved in this MU50 descriptor set |
| 12 bits 5–0 | PCM loop-phase adjustment code, or DPCM scale/offset controls |
| 14–15 | Key low/high range |

This is the MU50 IC7 firmware descriptor. It is not the S-YXG50 TBL's 16-byte sample record, and it is not the SWP00 format-control register value. The shared record size and 24-bit anchor field do not make the formats interchangeable.

## Exact nominal SWP00 read footprint

The address in the descriptor is treated as the loop anchor / sample-position zero. SWP00 key-on sets the source position to `-attack`. The extractor mirrors the read operations in MAME's `src/devices/sound/swp00.cpp` for the nominal integer source-position progression:

- **DPCM:** the reader consumes compressed bytes starting at `loop_anchor + 1 - attack`; the count is `attack + loop`. The `attack=0, loop=0` one-shot edge case still primes one byte.
- **PCM8:** each read step fetches the current sample and its adjacent next byte. The interval includes both bytes for the last nominal source position.
- **PCM12:** each four-sample packed group occupies six bytes. The reader fetches different 16-bit words depending on `sample_pos & 3`: phase 0 reads words at group offsets 0 and 2; phase 1 reads 0, 2 and 4; phase 2 reads 2 and 4; phase 3 reads 4 and 6. The footprint is calculated from these actual packed-word reads, including the adjacent interpolation sample.
- **PCM loop-phase adjustment:** for PCM descriptors with a nonzero lower-six-bit loop adjustment and a nonempty loop, MAME adds the adjustment to the fractional phase at loop wrap. The audit conservatively preserves one extra nominal source position (`loop_wrap_guard_samples=1`) for those descriptors. The MU50 DPCM path reuses the low bits as codec controls and does not apply this PCM loop adjustment.
- **Reserved format 0:** no footprint is invented. Such records are listed as unsupported by the audit.

The calculated interval is `[data_start, data_end_exclusive)`. The audit reports the first and last byte actually fetched by the nominal source-position sweep, rather than estimating the extent by multiplying sample count by a generic bits-per-sample ratio. This matters for DPCM's one-sample read offset and for PCM12's phase-dependent packed-word accesses.

**Scope limit:** the footprint covers nominal source-position progression and interpolation fetches. It does not claim to bound every possible external pitch modulation or dynamic overshoot.

MAME reference: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp

## Current verified MU50 comparison results

Using the uploaded MU50 v1.05 firmware and the two uploaded MU50 waveform ROMs:

- 743 normal voice records and 1,184 voice elements.
- 71 program banks, 247 Wave IDs, and 1,141 sample descriptors.
- Normal voices reference 186 distinct Wave IDs and 889 distinct sample descriptors.
- Sample formats: 519 packed PCM12, 254 PCM8 and 368 DPCM.
- 61 descriptors require one PCM loop-phase guard sample because their lower-six-bit loop adjustment is nonzero.
- All 1,141 nominal read intervals, including those loop-phase guard samples, fit inside the 4 MiB concatenated MU50 Wave ROM pair.
- Minimum read start: byte 0. Maximum read end (exclusive): byte 4,192,496.
- The 519 PCM12 descriptors include 73 odd `attack` counts and 208 odd `loop` counts. The audit therefore uses MAME's `sample_pos & 3` packed-word read phases; a naive `samples × 1.5` byte conversion or truncating `count / 2 * 3` would misplace some boundaries.
- Re-running the nominal-footprint calculation against the actual uploaded MU50 v1.05 firmware and combined Wave ROM image produced 1,141 checked descriptors and zero out-of-range intervals.
- Wave ID 37, referenced by the MU50 Grand Piano voice, resolves to 14 consecutive descriptor zones (179–192).

The descriptor tables and Wave ID pointer tables are byte-identical across the three uploaded MU50 main-firmware alternatives (v1.02, v1.04 and v1.05). The v1.05 parser remains restricted to v1.05 because its known table offsets and fingerprint are explicit.

The two MU50 waveform ROM files concatenated in MAME order match MAME's 4 MiB MU10 `xr709a0.ic11` reference by size, CRC32 and SHA-1. CS1x IC20 carries the same Yamaha part number XR709A00 / MX23C3210MC-12, making this a high-confidence **Wave ROM 1 reference candidate**. It is not a direct dump of the user's physical CS1x IC20.

The MU50 Wave ROM pair and its read-footprint audit are reference data for MU50/SWP00 comparison only. They do not establish the CS1x IC20 chip-select window, any address transform on the CS1x board, or the placement/content of CS1x Wave ROM 2 (IC21).

## Important fidelity boundary

These tables describe the **MU50 v1.05**, not the CS1x's unique PRE Performance voice banks. They can help recover candidate XG Normal/Multi sample zones and voice parameters, but they do not reveal CS1x physical IC20/IC21 chip-select wiring, prove that every MU50 bank is implemented identically on the CS1x, or provide calibrated CS1x SWP00 control-register profiles and root-pitch conversion.

The separate CS1x project reference bundle contains a 4 MiB Wave ROM 1 candidate and an all-`0xFF` 512 KiB Wave ROM 2 placeholder. The latter is only a missing-ROM placeholder; it must never be treated as a dump of IC21. The bundle's logical Wave ROM 1 bus base and provisional voice profile are test hypotheses, not production hardware evidence.

Do not use MU50 tables to mark CS1x Performance selectors such as LD_MegaHook as playable. Existing AWM2/SWP00 loaders must continue to reject missing sample, pitch or control calibration instead of inventing it. The production `Swp00WaveBusMap` remains empty until the CS1x physical chip-select/address windows are schematic-verified or dump-verified.

No Yamaha ROM image, firmware binary, waveform bytes or extracted full table JSON is committed. Keep legally obtained images local; add only hashes and provenance to the ROM manifest.


## MAME source verification of MU50 firmware versions (2026-12-15)

The MAME MU50 driver independently declares three BIOS choices:
- v1.05: `xr174c0.ic7`, 512 KiB, CRC32 `902520A4`, SHA-1 `9ca892920598f9fdf08544dac4c0e54e7d46ee3c`.
- v1.04: `yamaha_mu50.bin`, 512 KiB, CRC32 `507168AD`, SHA-1 `58c41f10d292cac35ef0e8f93029fbc4685df586`.
- v1.02: `xq332e0.bin`, 512 KiB, CRC32 `6FE5BDF5`, SHA-1 `74bb630f8cc575e059cc52cd43b3310e09f26a49`.

These are **MU50** H8/3003 CPU ROM alternatives and are not CS1x IC15 firmware. The project parser remains explicitly MU50-v1.05-specific; do not infer that CS1x uses the same revision or binary. See [MDK_CAB_MAME_YAMAHA_ROM_INDEX.md](MDK_CAB_MAME_YAMAHA_ROM_INDEX.md).
