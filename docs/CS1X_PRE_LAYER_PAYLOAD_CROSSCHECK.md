# CS1x PRE layer payload cross-check

Date: 2026-12-11

## Result

A byte-level comparison was performed between the verified 128-slot factory `Preset.bank` and the strict Current Performance archive catalog.

| Measurement | Result |
|---|---:|
| Strict Current Performance snapshots | 181 |
| Unique source SHA-256 snapshots | 87 |
| Duplicate snapshot occurrences removed | 94 |
| Layer rows after source deduplication | 348 |
| MSB 0x3F layer rows in deduplicated archive (enabled only) | 180 |
| All enabled layer rows across four-bank snapshots | 226 |
| Active factory layer references | 314 |
| Factory PRE selectors with active archive examples | 52 (16.56%) |
| Factory PRE selectors without active archive examples | 262 |
| Active archive rows for overlapping factory selectors | 156 |
| Byte-identical 41-byte factory payload matches | 7 across 6 selectors |

### Coverage by factory bank

| Bank | Factory selectors | Archive examples | Exact payload matches |
|---|---:|---:|---:|
| PRE00 | 128 | 30 | 1 |
| PRE01 | 111 | 13 | 4 |
| PRE02 | 51 | 6 | 1 |
| PRE03 | 24 | 3 | 1 |

The six selectors with at least one complete byte-identical layer payload are PRE00/program 121, PRE01/programs 38, 63 and 121, PRE02/program 121, and PRE03/program 121. PRE01/program 38 has two exact occurrences; the other five selectors have one each.

The Current Performance archive also contains Bank MSB 0x3F / LSB 0x0C entries. LSB 12 is the documented PRE12 drum-kit bank (six kits), not an unknown PRE extension.

## How to reproduce

The `inspect-assets.yml` workflow now runs:

```sh
python3 tools/audit_cs1x_pre_layer_payloads.py \
  --catalog build/td01-review/current-performance-catalog/catalog.json \
  --factory-bank build/asset-review/cs1x_editor_lha/CS1xEditor/Banks/Preset.bank \
  --json-report build/td01-review/pre-layer-payload-crosscheck/report.json \
  --markdown build/td01-review/pre-layer-payload-crosscheck/report.md
```

The tool validates the factory bank against its pinned SHA-256 and all 896 Yamaha SysEx packet checksums. It then deduplicates Current Performance snapshots by source SHA-256, checks that the parsed selector metadata agrees with the raw first three layer bytes, and compares the full 41-byte layer payload.

## Interpretation boundary

A byte-identical match proves only that the Performance layer record is byte-identical to the factory layer record. It does not recover the underlying PRE voice's AWM2 element count, Wave IDs, sample addresses, root-key/velocity zones, loop points or SWP00 register program.

A difference for the same PRE selector can be a Performance-layer override rather than a different underlying voice. Missing examples are archive-coverage gaps, not proof of missing factory voices. The 181 snapshots contain only 87 unique source hashes, so duplicate archive copies are not counted as independent observations.

This audit improves our ability to validate layer parsing and collect representative captures. The decisive missing evidence remains the CS1x IC15 main program ROM (1 MiB) and physical IC20/IC21 Wave ROM reads or equivalent verified dumps.


## Scope note — broader full-bank coverage

The 16.56% figure in this document is intentionally limited to active layer records in the 181 strict individual Current Performance snapshots. It is not the total coverage of the supplied archive. The eight full EASYSOUNDS banks and Editor banks add many more active selectors; combined full-bank and active Current snapshot coverage is **226 of 314 factory selectors (71.97%)**. See [the full PRE library coverage audit](CS1X_PRE_LIBRARY_COVERAGE.md).


## Active-layer filter correction — 2026-12-11

Current/edit-buffer snapshots contain all four layer records, including muted/unused layers. This audit now counts only layers whose raw Receive Note/Mute byte at offset 0x16 is enabled. After that correction, the Current snapshot collection contributes **52 active factory selectors** (16.56% of 314), **156 active layer rows** for those selectors, and **7 byte-identical layer payload rows across 6 selectors**. The earlier figure of 54 included two selectors referenced only in disabled layers. The combined full-bank + Current snapshot coverage remains **226/314 (71.97%)** because the full-bank archive already contains those selector references. Disabled layer records remain in the original capture catalog; they simply do not count as active voice usage.


The current snapshot scan deduplicates 181 strict captures to 87 unique source hashes. It checks all 348 layer records for framing/selector consistency, but only the 226 enabled layers count as active. Of those, 180 use Bank MSB 0x3F. Disabled layer records remain useful as raw data for editing/structure work, but are excluded from voice-usage coverage and parameter-variation evidence.
