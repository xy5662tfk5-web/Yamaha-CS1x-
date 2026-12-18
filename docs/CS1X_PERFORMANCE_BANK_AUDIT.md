# CS1x Performance Bank Audit Tool

The portable build includes `tools/cs1x_performance_bank_audit.py`. It audits user-supplied CS1x Performance data without embedding or redistributing any sound bank.

## Supported input formats

- Raw concatenated Yamaha SysEx stream (`.SYX`).
- Standard MIDI file containing Yamaha SysEx events (`.MID` / `.MIDI`).
- PFB container beginning with the 14-byte `Tune`em uP PFB` signature followed by CS1x SysEx blocks.

For User Performance banks, each slot must contain exactly seven parameter blocks: Common, Effects, Controller and four Layer blocks. The tool checks each packet's count/address, the slot mapping (0..127), the CS1x checksum and the completeness of four layers. It reports raw arpeggiator type, Subdivide and mode values without guessing the meaning of unresolved flag polarity.

## Commands

Audit an entire bank and write CSV/JSON reports:

```sh
python3 tools/cs1x_performance_bank_audit.py /path/to/bank.syx \
  --csv /path/to/performance-manifest.csv \
  --json /path/to/performance-audit.json
```

Audit a MIDI or PFB version:

```sh
python3 tools/cs1x_performance_bank_audit.py /path/to/bank.mid
python3 tools/cs1x_performance_bank_audit.py /path/to/bank.pfb
```

Repair checksum bytes in a separate copy of an individual raw SYX file:

```sh
python3 tools/cs1x_performance_bank_audit.py /path/to/preset.syx \
  --allow-invalid-checksums \
  --repair-output /path/to/repaired/preset.syx
```

The tool refuses to overwrite its input. For recognized CS1x bulk packets, the only modified byte is the checksum byte immediately before F7. It does not change Performance parameters. It intentionally does not rewrite MIDI or PFB containers.

## Aura Qualic sample validation

The supplied Aura Qualic files were used as external validation data, not copied into this public repository:

- The full SYX bank contains 910 SysEx messages and all 128 User Performance slots. It has 897 CS1x bulk packets with valid checksums plus 14 non-Performance messages.
- The PFB file contains the same 128 Performance records as 896 SysEx parameter blocks after its 14-byte header.
- The MIDI file contains the same 910 SysEx messages as the SYX stream.
- The separate PRESET directory contains 31 seven-block individual Performance files. In the uploaded set, 213 of 217 bulk checksum bytes required correction; after repair all 217 validate. The tool preserves all non-checksum bytes.

The exact licensed bank and individual patches are not included in the repository or build artifact. Users should retain their own source files and respect the included license terms.

## Relationship to MU80 ROM dumps

The MU80 ROM images are a separate platform and are not treated as CS1x Wave ROM inputs. They must not be passed as samples or Wave Map data to the CS1x renderer. The existing MU80 table extractor remains a comparative research tool only.
