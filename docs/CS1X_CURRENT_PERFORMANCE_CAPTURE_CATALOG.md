# CS1x Current Performance layer capture catalogue

## Scope and evidence class

This catalogue inventories the page-0x60 Current Performance edit-buffer snapshots already present in the repository's uploaded CS1x Editor and Performance archives. These files preserve real CS1x-format Common/Layer SysEx data, but the collection is not a verified dump of Yamaha's internal ROM tables and its files must not automatically be labelled factory presets.

The catalogue is kept separate from the CS1x factory AWM2 sample map. It recovers the voice selectors and Performance-layer settings that the user/editor files actually contain. It does not reveal the physical IC20/IC21 Wave ROM directory, AWM2 Wave IDs, element sample addresses, root pitch words, loops or native SWP00 voice register profiles.

## Snapshot analysed

The initial inventory was produced from GitHub Actions artifact `cs1x-uploaded-assets-review`, workflow run 47290935201, artifact ID 15818679024 (uploaded 2026-12-04). The successful run used commit `f8292265905a53cace31340ee0b7f084c08ab52f` on `feature/cs1x-au-plugin`. The original archive remains unchanged. The strict pass accepted only complete seven-packet Current Performance streams on page `0x60` with all seven Yamaha CS1x checksums valid.

| Metric | Result |
|---|---:|
| Files scanned by the archive job | 1,022 |
| Page-0x60 Current Performance candidates | 226 |
| Strict seven-packet snapshots (all checksums valid) | 181 |
| Candidates rejected by the strict parser | 45 |
| Rejected for checksum errors | 36 |
| Rejected for structural errors | 9 |
| Unique source SHA-256 hashes among strict snapshots | 87 |
| Duplicate-source groups among strict snapshots | 51 |
| Layer rows | 724 |
| Enabled Layer rows | 475 |
| Unique 41-byte Layer payloads | 321 |
| Unique Bank MSB / LSB / Program selectors across all Layers | 247 |
| Unique selectors occurring in enabled Layers | 175 |

The figures count every accepted occurrence in the archive. There are 94 source-file occurrences beyond the 87 unique content hashes, so multiple byte-identical copies are preserved as distinct archive paths. The strict set is therefore not 181 independent hardware measurements. The 45 rejected candidates comprise 36 with one or more invalid Yamaha checksums and 9 with malformed/incomplete structure; they are kept in the manifest with their rejection reason, not in the strict Layer CSV.

The layer ranges observed in the strict collection are useful for choosing test cases:
- 666 of 724 Layer rows use the full MIDI key span 0–127; 58 rows use other key ranges.
- 698 of 724 rows use velocity range 1–127; the remaining rows include other velocity windows.
- 475 of 724 rows are enabled; mute/disabled rows are preserved rather than dropped.
- Layer enabled/mute state varies independently of the stored selector and range bytes. Disabled layers are retained in the data but not counted as active selectors.

These are observed distribution counts, not claims about the complete factory preset population.

## Reproduction on the active branch

The collection workflow now runs `tools/build_cs1x_current_performance_catalog.py` after extracting the repository archives:

```sh
python3 tools/build_cs1x_current_performance_catalog.py \
  --input-dir build/asset-review \
  --json-report build/td01-review/current-performance-catalog/catalog.json \
  --layers-csv build/td01-review/current-performance-catalog/layers.csv \
  --selectors-csv build/td01-review/current-performance-catalog/selectors.csv
```

The JSON report includes per-file SHA-256/CRC32/SHA-1, raw packet data, Common payloads, raw 41-byte Layer payloads, selector/range fields, checksum state, duplicate-source groups, strict/unverified counts and an evidence boundary. The Layer CSV contains one row per strict layer and repeats the source file and SHA-256 so a row can be traced back to its original source file. The new selector CSV contains one row per Bank MSB/LSB/1-based Program selector, with total/enabled/disabled Layer occurrences, unique source-file/hash counts, unique raw Layer payload count, source Performance names, and observed key/velocity ranges and note-shift values. The selector CSV is an archive-navigation index, not a factory AWM2 map.

The strict CSV excludes checksum-invalid files. The optional `--include-invalid-checksums` mode places diagnostic snapshots in a distinct `unverified_performances` section; they are not merged into the strict layer CSV. The script never modifies source files.

## What this contributes to original CS1x reconstruction

This dataset provides concrete inputs for:
1. validating and expanding the CS1x Performance layer parser against many non-synthetic payloads;
2. measuring how Bank/Program selectors, key limits, velocity limits, mute state, note shift and Performance controls vary across real-format records;
3. building repeatable selector/range test cases for the four-layer router;
4. choosing representative instrument-side Current Performance captures to compare with existing archive records.

It does not supply missing factory wave data. The Bank/Program selector names do not identify a Wave ID, and the Performance layer count is not the number of AWM2 elements inside a selected voice. A selector with an authentic voice name still cannot be played authentically without a CS1x-specific sample/element map, root pitch and measured SWP00 control data.

## Next validation step

Use `tools/make_cs1x_current_performance_request.py` on a physical CS1x in Performance Mode and record MIDI OUT. Pass the unmodified reply to `tools/export_cs1x_current_performance.py`, then compare its source hash, Common/Layer bytes, Bank/Program selector and split values with the archived records. A match can establish that a particular archived file is a byte-identical capture of the instrument's current Performance state; it does not turn the file into a Wave ROM or AWM2 directory dump.

The original firmware and Wave ROM dependencies remain open:
- IC15 Main ROM, 1 MiB, no verified CS1x dump in the repository;
- IC20 Wave ROM 1, 4 MiB, physical CS1x dump/hash comparison still pending;
- IC21 Wave ROM 2, 512 KiB, no verified dump and no exact-target package pinout yet;
- production SWP00 MA/MD and IC9/IC12 → CE/OE net trace still incomplete.


## Cross-check against the recovered factory Preset bank

The 181 strict Current Performance snapshots were deduplicated by exact source SHA-256 and compared with the recovered 128-slot factory bank at the complete 41-byte layer-payload level. Results and limits are recorded in [CS1x PRE layer payload cross-check](CS1X_PRE_LAYER_PAYLOAD_CROSSCHECK.md). The audit found active archive examples for 52 of the 314 factory PRE selectors in the strict Current snapshot collection and seven byte-identical layer records across six selectors. This is useful parser evidence, not an AWM2 sample map: it does not expose Wave IDs or the underlying PRE voice element descriptors.


## TD01 tutorial-disk edit-buffer supplement — 2026-12-14

A fresh run of the uploaded TD01 tutorial-disk inspector extracted six additional page-0x60 Current Performance snapshots that were not present in the earlier `Performances.zip` capture collection. They are retained as a separate supplemental source rather than silently changing the historical 181-snapshot strict-catalog baseline.

All six are complete 319-byte seven-packet snapshots and all 42 Yamaha packet checksums pass. All six have distinct SHA-256 hashes. The same TD01 archive also contains the complete `TUTORPFM` 128-slot bank: all 128 seven-packet Performance records are checksum-valid and match the already recovered TutorialPFM bank byte-for-byte (128/128). Thus that bank is an independent archive copy, not 128 additional unique Performance payloads.

| Snapshot | Source MIDI | SHA-256 | Enabled layers | Active selectors |
|---|---|---|---:|---|
| Ap-DEMO1 | ARPDEMO1.MID | `01245f4fef3b88586c5aed57adde9c97f700bfc781861fcc4a80afee6f32deb6` | 3 | PRE00/128, PRE01/128, PRE02/128 |
| Ap-DEMO2 | ARPDEMO2.MID | `409d6f25d2f635db193b7cb2e6b6007b131500836677c935966abdef19275629` | 1 | PRE04/12 |
| Ap-DEMO3 | ARPDEMO3.MID | `9190ee14ac334b9cc8431a7b968694ba8dc4d20e8c47e572aed9de9da1f5cd42` | 1 | PRE04/60 |
| Dist Kik | BLUEFUZZ.MID | `2aad76be327c3d54a79e599a010e3801c2849880dcd8664608f101f09eac6639` | 4 | PRE04/127, PRE05/127 (two layers), PRE06/127 |
| SweepRun | SWEEPRUN.MID | `5efe4f92fd6d96924a4b97cd9268e7cf8fdf1fbf262eb523a1248b4ed1b82052` | 2 | PRE04/21, PRE05/21 |
| Synchord | TEKKIT.MID | `54d2c07240cbfc1bd4b96ad154a978b3d7a2e072578a89626e2a11c8fd0842b5` | 3 | PRE04/32, PRE05/32, PRE06/32 |

The six snapshots contain 13 unique active Bank MSB/LSB/Program selectors. Three are factory PRE00–PRE02 selectors from Performance slot 128; the other ten unique selectors are in PRE04–PRE06 and therefore outside the four-bank factory Preset layer selector set (PRE00–PRE03). The three factory selectors already have non-factory bank archive examples, so this supplement does **not** increase the combined 226/314 factory-selector coverage. No full 41-byte layer payload in these six snapshots is byte-identical to its corresponding factory Preset layer payload.

These snapshots are still useful regression fixtures: they exercise complete edit-buffer framing, enabled-layer flags, multiple PRE banks, and PRE04–PRE06 selector decoding. They are not AWM2 element records and do not identify Wave IDs, sample addresses, root pitches or SWP00 control profiles. The CI upload retains the extracted bytes under `td01-review/extracted_performances/` in workflow run 49250912419, artifact `cs1x-uploaded-assets-review`.

