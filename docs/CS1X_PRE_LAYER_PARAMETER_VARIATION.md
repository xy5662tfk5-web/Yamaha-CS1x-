# CS1x factory PRE layer parameter variation

Date: 2026-12-11

## Result

The verified non-factory Performance banks and 87 unique Current Performance captures were grouped by the same PRE00–PRE03 bank/program selector, then compared at the full 41-byte Layer payload level.

| Measurement | Result |
|---|---:|
| Factory PRE selectors | 314 |
| Selectors represented in archive/current captures | 226 |
| Active layer rows for those selectors | 831 |
| Unique 41-byte payloads | 783 |
| Selectors with multiple layer payload variants | 136 |
| Byte-identical factory layer payload rows | 14 across 13 selectors |

A full payload can differ while the PRE bank/program bytes remain identical. This is direct evidence that a selected voice is used with different Performance-layer settings; it must not be treated as a different underlying AWM2 voice or sample map.

## Parameters most often varied within the same selector

Counts are selector groups (out of 226 represented factory selectors) in which that Data List byte had more than one observed value:

| Layer offset | Data List parameter | Selector groups with variation |
|---:|---|---:|
| 0x0E | Reverb Send | 123 |
| 0x0D | Chorus Send | 122 |
| 0x07 | Volume | 121 |
| 0x11 | Filter Cutoff | 111 |
| 0x12 | Filter Resonance | 110 |
| 0x09 | Velocity Sensitivity Offset | 106 |
| 0x08 | Velocity Sensitivity Depth | 101 |
| 0x04 | Note Shift | 96 |
| 0x15 | AEG Release | 86 |
| 0x13 | AEG Attack | 84 |
| 0x14 | AEG Decay | 84 |
| 0x0A | Pan | 80 |
| 0x24 | FEG Decay | 78 |
| 0x23 | FEG Attack | 76 |
| 0x25 | FEG Sustain | 75 |
| 0x06 | Detune Low Nibble | 74 |
| 0x1D | AEG Sustain | 73 |

Selector bytes 0x00–0x02 and the active Receive Note flag at 0x16 are deliberately excluded from parameter-variation counts. The full report records all varying fields and per-selector value counts, including the number of observations equal to the factory layer payload.

## Interpretation

The strongest conclusion is that layer settings frequently override mix, filter, envelope, velocity and pitch controls while retaining the same PRE selector. The archive is useful for testing our 41-byte decoder and for separating Performance data from voice identity.

This does **not** recover the internal AWM2 element directory, Wave IDs, root-key/velocity zones, sample addresses or loop points. It also does not identify the CS1x CPU's transfer curves from layer bytes to SWP00 register units. Those still require the IC15 main ROM and/or controlled measurements against an original instrument.

## Reproduction

The `inspect-assets.yml` workflow runs:

```sh
python3 tools/audit_cs1x_pre_layer_parameter_variation.py \
  --library-zip build/td01-review/CS1x-Performance-Library-Verified.zip \
  --factory-bank build/asset-review/cs1x_editor_lha/CS1xEditor/Banks/Preset.bank \
  --current-catalog build/td01-review/current-performance-catalog/catalog.json \
  --json-report build/td01-review/pre-layer-parameter-variation/report.json \
  --markdown build/td01-review/pre-layer-parameter-variation/report.md
```

The audit reuses the full-bank SHA/record validation and strict Current Performance catalog. It deduplicates source records before comparing payloads and preserves source-file provenance.
