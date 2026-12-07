# Recovered Yamaha CS1x factory Preset bank

The resource \`CS1x_Factory_Preset_Bank.bank.gz\` expands to the 40,576-byte
128-slot factory Preset bank recovered from the CS1x Editor 1.2 \`Preset.bank\`
source. The expanded bank uses the same seven-packet SysEx record layout
accepted directly by the runtime's existing \`parsePerformanceBank()\` code.

## Verification

- 128 sequential User Performance page-0x70 records, slots 0..127.
- Seven SysEx packets per Performance, 896 packets total.
- Every Yamaha checksum is valid.
- All 128 Performance names and active-layer counts match the Yamaha CS1x
  Data List Preset Performance List.
- First record: \`um Trax1\`, one active layer.
- Last record: \`Electric\`, three active layers.
- Uncompressed SHA-256:
  \`ebbe08e7ad5efac5bead4e9179e033cfd3df7502eecb352c031c8f00b0b96600\`
- Compressed resource SHA-256:
  \`86862fc6b68f8b4d21e086a0198b57306c53a73c2eb534b94f6895ee228a9307\`

The repository includes a machine-readable 128-row reference CSV and a
verifier that checks the exact bank fingerprint, every packet boundary,
address and checksum, and the name/layer reference table.

## AU installation and selection

The Intel AU installer places the bank at:

\`\`\`
~/Library/Application Support/Yamaha CS1x/Performances/00_CS1x_Factory_Preset_Bank.bank
\`\`\`

The AU and Standalone scan this directory during initialization. All 128
records appear as selectable presets in the existing Performance browser.

## Important audio boundary

This restores the actual factory Performance parameter data, not the CS1x
factory AWM2 waveform ROM or sample/voice map. All 128 Performance entries are
enumerable and selectable. The current RuntimeBundle still lacks verified
factory AWM2 zones and corresponding SWP00 voice-control profiles, so entries
without a mapped voice remain marked \`AWM2 MAP MISSING\` and do not produce
authentic audio. No substitute samples are fabricated.

The payload comes from the CS1x Editor 1.2 Preset.bank source and matches the
official Yamaha Preset list. The separately named \`CSPreset.MID\` file from
the Silver Book Tool Disk has not yet been recovered; this does not affect
verification of the factory bank payload itself.
