# CS1x factory PRE selector coverage from archived Performance banks

Date: 2026-12-11

## Result

The verified Performance Library archive contains eight EASYSOUNDS 128-slot SysEx banks plus Editor Extra/User/default banks. The EASYSOUNDS streams contain 13 setup messages, 896 Performance packets (128 × 7), and one trailer. The audit validates the framing, normalizes the seven-packet records, checks all source hashes and the manifest SHA-256 of every record, and deduplicates the 317-byte records. The factory Preset bank itself is excluded from the candidate pool.

| Measurement | Result |
|---|---:|
| Non-factory bank sources | 11 |
| Bank slot occurrences | 1,408 |
| Unique 317-byte bank records after deduplication | 1,188 |
| Active layer references in unique records | 2,512 |
| Unique archived Bank-MSB 0x3F selectors | 832 |
| Factory active PRE00–PRE03 selectors | 314 |
| Factory selectors seen in full-bank archive | 209 |
| Factory selectors seen in full-bank archive + Current snapshots | **226 (71.97%)** |
| Factory selectors still without an archive example | 88 |
| Byte-identical 41-byte factory layer payload matches | **14 across 13 selectors** |

### Coverage by factory bank

| Bank | Factory selectors | Archive examples (combined) | Exact matches |
|---|---:|---:|---:|
| PRE00 | 128 | 116 | 4 |
| PRE01 | 111 | 68 | 6 |
| PRE02 | 51 | 28 | 3 |
| PRE03 | 24 | 14 | 1 |

### Exact layer-payload matches

Seven of the 14 exact matches come from the full-bank TutorialPFM archive (banks/04_TutorialPFM.syx): PRE00/programs 20, 60, 84; PRE01/programs 60, 84; PRE02/programs 60, 84.

The other seven matches are in separate Current Performance captures: PRE00/121; PRE01/38 (two occurrences), 63 and 121; PRE02/121; PRE03/121.

A match is the complete 41-byte layer payload, not just a selector. It proves that the captured layer record is byte-for-byte equal to the factory Performance layer record. It still does **not** expose the underlying AWM2 element directory or Wave IDs.

## Reproduction

The inspect-assets workflow runs the following after exporting the verified library and building the strict Current Performance catalog:

```sh
python3 tools/audit_cs1x_pre_library_coverage.py \
  --library-zip build/td01-review/CS1x-Performance-Library-Verified.zip \
  --factory-bank build/asset-review/cs1x_editor_lha/CS1xEditor/Banks/Preset.bank \
  --current-catalog build/td01-review/current-performance-catalog/catalog.json \
  --json-report build/td01-review/pre-library-coverage/report.json \
  --markdown build/td01-review/pre-library-coverage/report.md
```

The generated JSON preserves source bank/file/slot provenance per factory selector. The audit verifies archive-wide SHA-256 values and every 317-byte record hash in the manifest. EASYSOUNDS preamble/trailer messages are parsed separately; their data is not mistaken for Performance records.

## Interpretation boundary

Coverage means that a PRE bank/program selector appears in at least one supplied full Performance bank or strict Current Performance snapshot. It does not recover the underlying AWM2 element count, Wave IDs, key/velocity zones, sample addresses, loop points or SWP00 register profiles. Those still require CS1x IC15 host-ROM evidence and verified Wave ROM captures.


CI note: the archive-inspection workflow runs both PRE layer audits after building the library archive and Current Performance catalog. Shell continuations in the audit commands are validated by the live workflow; edits to this workflow file also trigger the inspection job.


## PRE voice-map reconciliation — 2026-12-11

The latest runner report originally found 62 archived selectors that had neither a PRE name nor an explicit silent-slot classification. Review against the official Yamaha Data List resolves them:

- PRE04/program 21 is `Fx SwepnRn A`; PRE05/program 21 is `Fx SwepnRn B`. Both have been added to `voice_map.cpp`.
- The other 60 selector/program pairs seen in the unfiltered layer inventory point to cells marked No Sound in the Data List and are now explicitly classified as `VoiceResolveStatus::NoSound`. Only five of those are enabled-layer references; the other 55 occur only in muted/unused layers.
- LSB 12 is PRE12, the documented six-kit drum bank. The archive contains five of its six selectors.
- LSB 127 remains unsupported and is retained as an unknown raw bank value.

Active-only accounting after this change: 848 selectors in documented PRE00–PRE12; 843 resolve to named voices; five active selectors are explicitly No Sound; none remain unresolved. The other 55 No Sound cells are still classified by the resolver but occur only in disabled layer records. The 71.97% factory selector archive-coverage metric is separate: it measures how many of the 314 factory PRE00–PRE03 selectors appear in the available Performance library.

Source: official Yamaha CS1x Data List, printed pp. 12–14: https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf.


## Same-selector layer parameter variation

The archive-derived report now compares full 41-byte layer payloads across repeated uses of the same PRE00–PRE03 bank/program selector. Current result: 831 active layer rows, 783 unique payloads, 136 of 226 represented factory selectors show multiple variants. Most commonly varying fields are Reverb Send, Chorus Send, Volume, Filter Cutoff and Resonance. This confirms that Performance layer settings often override the same selected voice; it does not reveal AWM2 Wave IDs. See [CS1x factory PRE layer parameter variation](CS1X_PRE_LAYER_PARAMETER_VARIATION.md).


## Active Current snapshot evidence filter — 2026-12-11

The combined selector coverage counts only enabled/Receive Note layers in individual Current Performance snapshots. Of 181 strict snapshots (87 unique source hashes), 180 active MSB 0x3F layer rows are present. Fifty-two Current-only active selectors intersect the factory PRE00–PRE03 set; 17 add selectors beyond the full-bank archive's 209, keeping combined coverage at 226/314 (71.97%). Muted/unused layer records remain in the source catalog but are not counted as active selector evidence.


The active-only selector accounting is distinct from the raw layer inventory. In the 87 unique Current snapshots, 180 of 284 MSB 0x3F layer records are enabled. Across full banks and active Current captures, 848 distinct selectors fall in PRE00–PRE12; the five enabled No Sound selectors are PRE01/1, PRE03/103, PRE07/25, PRE09/93 and PRE10/36. The remaining 55 explicitly classified No Sound cells are not counted as active use.
