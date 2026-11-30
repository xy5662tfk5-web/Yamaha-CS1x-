# Review of uploaded CS1x assets — 2026-11-30

This report describes the files added to the repository on 2026-11-30. It distinguishes validated CS1x data from application files, metadata, and malformed or unverified files.

## Executive result

The uploads contain performance data, SysEx examples, editor banks and documentation. They do **not** contain a confirmed CS1x main firmware ROM, Wave ROM A, or Wave ROM B dump.

The most useful result is the recovery of multiple complete 128-slot Performance banks. The LHA editor archive contributes four 128-slot bank files; the ZIP contains eight unique full-bank SysEx dumps (each duplicated in two directories). That gives 12 complete bank sources, 1,536 record copies, and 1,316 distinct record payloads by SHA-256.

## 1. 1550.syx

- Size: 319 bytes
- CRC32: A78F122F
- SHA-1: 7f985ebce0a96c3eb7796d1a8c27c54bc5fcda3a
- SHA-256: d08d9d6937f9e9155fe360a95793fc520e561ce437b78b09672aa4733b0b9526
- Seven Yamaha CS1x model 0x4B messages; all seven checksums pass.
- Packet sequence: 57, 34, 20, 52, 52, 52, 52 bytes.
- Identified as the single Performance named **Bangin2**. It is a patch dump, not firmware or waveform ROM.

## 2. CS1xEdit12.lha

- Size: 207,658 bytes
- CRC32: 76631BBF
- SHA-1: b9dbcb0f4ce82422872d62b3b2372ea5260e4a76
- SHA-256: 692415086516dc500c32c4b66fc239107e6519775c3ebcfdbb8c200f8144f032
- LHA extraction succeeded. This is **Realtime CS1x Editor v1.2**, an AmigaOS program completed in December 1998; it requires Amiga Workbench 2.0 or later and a MIDI interface.
- The editor executable is an Amiga loadseg() binary, not a native macOS application.
- Its AmigaGuide manual describes real-time Performance editing, SysEx send/receive, single-Performance files and bank management.
- It contains 27 individual .sx Performance files: 25 named patches plus two Random Example files. All 27 contain seven CS1x messages and all seven checksums pass.
- It contains four 40,576-byte bank files: default.bank, Preset.bank, User.bank, and Extra.bank. Each is exactly 128 × 317 bytes. Every record has seven messages with lengths 57, 32, 20, 52, 52, 52, 52 bytes; all 512 records pass checksum validation.

### Editor bank hashes

| File | CRC32 | SHA-256 |
|---|---|---|
| default.bank | 7E7F724C | 773559c57d2e87c03d6c7528512c757e22ae2d99e7abba5bc1ce85fdcec136b2 |
| Preset.bank | 0A3FA776 | ebbe08e7ad5efac5bead4e9179e033cfd3df7502eecb352c031c8f00b0b96600 |
| User.bank | 619C237C | ba5698cf8dd1b804ca34352e72cc8b91cefba149ef2206e6956ef2fcdd9149fd |
| Extra.bank | AE8E2E1E | ea8763a62c5f67e47ef5b828567c7a45f130fae40c253e541f2aa5c2f0071c7d |

The default and User bank files share 117 of 128 record payloads byte-for-byte.

## 3. Performances.zip

- Size: 1,049,444 bytes
- CRC32: 5D8E772C
- SHA-1: dc707361cee4b1b037de5da8b5d0e077284cb649
- SHA-256: fc6b4c5d98c0e7f1c34d48d97d781db6f20952a27bd42bd120021d31b02e81e0
- ZIP integrity test passes.
- It has 2,036 entries, including 995 AppleDouble/macOS resource-fork sidecars. Sidecars are not additional Performance files.
- There are 995 non-sidecar .syx files and 859 unique SHA-1 contents (93 duplicate groups; 136 extra copies beyond the first).

### Single Performance files

- 966 files contain seven SysEx messages.
- 880 pass all seven CS1x checksum checks.
- 86 have one or more checksum failures. These are concentrated in the Aura Qualic and CS1Xtreme folders. Keep them for review; do not silently accept them as verified dumps.
- 12 files with the .syx extension contain no parseable F0...F7 messages.
- One additional 109-byte file, Performances/Extra_Perf/LD_UniLead.SYX, contains only three messages and is not a complete seven-message Performance.

### Full 128-slot Performance bank dumps

Eight distinct 40,737-byte banks are present twice, under EASYSOUNDS and SoundSets:

- CS1x_Extra
- PowerGenerator
- LondonCD
- TutorialPFM
- EquiDance
- UniversalCollection
- AnalogPower
- Emty_Bank

Each contains 910 SysEx messages: 13 leading setup/control messages, 128 × 7 Performance messages, and one trailing message. All 1,024 Performance records have sequential slot numbers 0–127 and all seven CS1x packet checksums pass. Emty_Bank is a blank bank (128 empty-name entries), not 128 actual sounds.

## 4. Combined bank data

| Source | Full banks | Records |
|---|---:|---:|
| CS1xEdit12.lha | 4 | 512 |
| Performances.zip (unique banks) | 8 | 1,024 |
| **Total** | **12** | **1,536** |

The 1,536 record copies contain **1,316 distinct full-record payloads** by SHA-256. This is a deduplicated content count, not a count of unique audible patches or timbres.

## 5. Additional files

The ZIP also contains four .PFN files, one text description file, and one MHT archived web page. These are preserved with their original directory paths and hashes in the automated inspection artifact. The editor LHA includes DataListErrors.txt, which records the editor author's corrections to two Yamaha Data List tables. Treat those corrections as third-party research notes until checked against a real CS1x or authoritative Yamaha documentation.

## 6. Relevance to emulator development

These files materially advance the MIDI, SysEx, Performance, and bank-import side of the emulator. They give real packet sequences, 128-slot bank records, 1,316 distinct record payloads and test cases for checksum validation.

They do **not** reveal PCM waveform samples, waveform ROM addresses, loop points, or original main firmware. They cannot substitute for Wave ROM dumps or prove a particular sound-chip implementation.

## 7. Recommended next steps

1. Implement a CS1x SysEx parser accepting variable packet lengths (319-byte single-patch form and 317-byte editor-bank record form).
2. Implement 128-slot bank import/export and verify round-trip byte identity.
3. Decode the four .PFN indexes and archived MHT page into a human-readable source catalog.
4. Review the 86 checksum-failing single-patch files and 13 nonstandard/unparsed files before using them as regression tests.
5. Continue searching for verified board ROM dumps and confirm actual CS1x IC markings independently.

The GitHub Actions artifact named cs1x-uploaded-assets-review contains the full extracted files, machine-readable report, and SHA-256-deduplicated Performance catalog.
