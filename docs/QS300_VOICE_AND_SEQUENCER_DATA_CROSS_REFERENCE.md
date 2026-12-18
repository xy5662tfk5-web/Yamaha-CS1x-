# QS300 Voice and Sequencer Data Cross-Reference

**Purpose:** preserve the QS300 material supplied during CS1x reverse engineering as a cross-model reference. These files are useful for understanding Yamaha voice-data structures and creating test fixtures. They are **not CS1x ROM dumps** and must not be presented as a substitute for CS1x firmware, waveform ROMs, or measured bus traces.

## 1. Source archive

The supplied files correspond to the historical, unofficial QS300 Resources Site (launched in 1998; last site update shown as 23 January 2004). Its downloads were explicitly split between QS300 proprietary files and MIDI files, and included voice sets, patterns/styles, programs and utilities:

- Site home: https://www.oocities.org/the_qs300_website/
- Downloads / utilities: https://oocities.org/the_qs300_website/download2.html
- Site news and upload chronology: https://oocities.org/the_qs300_website/news.html
- QS300 voice catalog: https://www.oocities.org/the_qs300_website/Fouque/voices.html
- QS300 specifications: https://www.oocities.org/the_qs300_website/Fouque/specs.html

The site is an enthusiast archive, not Yamaha's official documentation. Yamaha's QS300 Sound Lists and MIDI Data document is the authority for the native bulk-dump framing and checksum rules.

## 2. Supplied archive inventory

| Uploaded archive | Contents verified | What it is useful for | What it is not |
|---|---|---|---|
| `qs300Voices.zip` | Excel workbook, 1,088 full voice SysEx records, a waveform-name/selector lookup table and a parameter parser worksheet | Highest-value cross-reference for QS300 voice structure, element settings, waveform selectors and test data | Not a CS1x preset bank, ROM image or official CS1x parameter map |
| `QS300VintageAnalogue.zip` | Eight SMF MIDI files, each with 32 long QS300 voice SysEx messages; readme says the banks are for DB50XG/XG-compatible devices | Analogue-style example patches and SysEx bank page/checksum tests | Not PCM sample files or Wave ROM |
| `qs_factory_1-4.zip` | Factory banks 1, 2 and 4 contain 32 voice messages each; `qsfacty3.mid` is an HTML 404 response, not a MIDI file | Factory voice parameter reference for 96 records | Not a complete four-bank factory set |
| `BB2000.zip` | `BB2000.q3v`, 32,768 bytes, native `YQ3VIC     V1.00` signature | Native QS300 all-user-voice bank; Oocities news credits BaseBumper2000 for a house/trance/techno bank added 19 Feb 2001 | Not sound ROM or executable firmware |
| `dance (1).zip` | `dance.q3v`, 32,908 bytes, native Q3V signature; readme attributes it to Yamaha Germany's QS300 FTP | Another native QS300 user-voice bank | Not a waveform dump |
| `xtasy.zip` | `xtasy.exe` is a self-extracting ZIP; its embedded `Xtasy.q3v` is 32,768 bytes and has the Q3V signature | Recovers the included QS300 user-voice bank | Not an instrument executable, ROM updater or synth engine |
| `16beat.zip` | `16beat.q3a`, 78,322 bytes, native `YQ3ALL     V1.00` signature | Full QS300 All Data file; useful for studying phrase/style/pattern/song and user-voice containers | Not a standalone 16-beat loop or sample pack |

The QS300 Owner's Manual describes `.Q3A` as All Data: songs, phrases, user patterns, user voices and chain data. It describes `.Q3V` as All User Voice data (and also uses the extension for a single voice load). These file extensions therefore identify structured QS300 data containers, not raw PCM.

Selected payload hashes (computed from the extracted members):

| Member | SHA-1 | SHA-256 |
|---|---|---|
| `BB2000.q3v` | `8deed25d721bfa1c25ba7eb91fe6bfe4017a1094` | `aaa47ef4632e094517df931b2f0c928ec72c8ebd49fe1593f5336ba9faa04d04` |
| `dance.q3v` | `000b0df3284420ac834ac58e570064a7c401d592` | `0b4161d707e16247525c9cf6241f6dfcbc0b5ac274a180506b0ae6f8c0f6679e` |
| `Xtasy.q3v` (inside SFX) | `134ee061de0bb5790b50db2a7ca7a8e3917450f6` | `4c4705ee69168752be43c10b636d796f2b927335b9506e6d3880e80a4cb1352a` |
| `16beat.q3a` | `f0e971b1865680e25a47fbc4cf3b80634cfbaa37` | `bda97ee2510f4a7bb66bf2049ac42aaee65ec7735ec2a8ab0487351320ef597f` |

## 3. Native QS300 voice SysEx format

The Yamaha QS300 Sound Lists and MIDI Data specification describes the native bulk dump as:

`F0 43 0n 4B <Byte Count: 2 x 7-bit> <Start Address: 3 x 7-bit> <Data> <Checksum> F7`

- Yamaha ID: `43`
- QS300 model ID: `4B`
- Full voice block byte count: `0x17D` = 381 bytes
- Voice payload order: Voice Common followed by Elements 1, 2, 3 and 4
- Checksum: the seven least-significant bits of the sum of Byte Count, Start Address, data and checksum must equal zero.

The 1,088 full-dump records in `qs300Voices.zip` match this framing: each MIDI SysEx payload is 390 bytes between the `F0` and `F7` framing bytes. All 1,088 records pass the Yamaha checksum rule as stored.

The spreadsheet's main table has voice name, source bank, default program number, element usage, four waveform selector fields and a complete SysEx dump. Its parser and waveform tables are valuable reverse-engineering notes by the spreadsheet author; they are **not** a Yamaha-published CS1x register map. Treat waveform descriptions marked with a question mark, and any undocumented parameter interpretation, as provisional.

## 4. MIDI bank checksum/address anomaly

The Vintage Analogue and Factory MIDI archives contain long QS300 voice SysEx messages. The bank page is not consistently reflected in the address-middle byte, even though the checksum was calculated as if the bank-page offset were present.

For a diagnostic check, adding the inferred page offset to the address-middle byte gives the following results:

| MIDI file | Voice page indicated by track name | Inferred address offset | Checksum result after offset |
|---|---:|---:|---:|
| `QS_VINT1.MID` | Vintage 1, 1–32 | `0x00` | 32/32 pass |
| `QS_VINT2.MID` | Vintage 1, 33–64 | `0x20` | 29/32 pass; 3 remain invalid |
| `QS_VINT3.MID` | Vintage 1, 65–98 (track label range is inconsistent with 32 records) | `0x40` | 32/32 pass |
| `QS_VINT4.MID` | Vintage 1, 99–128 (track label range is inconsistent with 32 records) | `0x60` | 32/32 pass |
| `QS_VINT5.MID` | Vintage 2, 1–32 | `0x00` | 32/32 pass |
| `QS_VINT6.MID` | Vintage 2, 33–64 | `0x20` | 32/32 pass |
| `QS_VINT7.MID` | Vintage 2, 65–98 (track label range is inconsistent with 32 records) | `0x40` | 32/32 pass |
| `QS_VINT8.MID` | Vintage 2, 99–128 (track label range is inconsistent with 32 records) | `0x60` | 32/32 pass |
| `qsfacty1.mid` | Factory bank 1, 1–32 | `0x00` | 32/32 pass |
| `qsfacty2.mid` | Factory bank 2, 33–64 | `0x20` | 32/32 pass |
| `qsfacty4.mid` | Factory bank 4, 97–128 | `0x60` | 32/32 pass |
| `qsfacty3.mid` | Factory bank 3 | — | Not MIDI; HTML 404 body |

The three Vintage 1 page-2 exceptions are slots 6–8 of that 32-message file, named `SnowFall`, `LargeAccrd` and `Tomita`. They remain checksum-invalid after the page-offset adjustment and must not be silently repaired or loaded as trusted records.

**Interpretation:** the page-offset explanation is strongly supported by the checksum arithmetic across the other pages, but it is a derived diagnosis, not proof of the original author's intent. The supplied files have not been modified. Any future importer should retain original bytes, report both the stored and candidate corrected addresses, and quarantine the three unresolved records.

## 5. Relevance to the CS1x project

### Useful, with explicit limits

1. **Voice-structure reference.** The full SysEx records and the workbook's Common/Element 1–4 worksheet can guide a parser and provide concrete tests for multi-element AWM2 voice concepts. This is QS300 structure and must be compared with CS1x-specific documentation or captures before reusing field meanings.
2. **Waveform selector labels.** The workbook's selector table contains about 209 populated lookup entries. It can help name QS300 waveform selectors and build a correlation table against the 4-MiB SWP00 image already found in the QS300/MU50 archive. These labels do not independently reveal physical ROM byte addresses, root pitches, sample boundaries or the CS1x sample map.
3. **Native container research.** `.Q3V` and `.Q3A` examples can be used to study Yamaha's QS300 disk formats. The `.Q3A` archive is especially useful for future pattern/phrase extraction, separate from the CS1x sound engine.
4. **SysEx parser fixtures.** The 1,088 valid database dumps and the MIDI bank-page edge cases are a useful parser test corpus. Preserve source provenance and the exact original bytes.

### Not valid evidence for CS1x ROM identity or board mapping

- No file in these seven archives is a verified CS1x IC15 main program ROM dump.
- No file is a verified CS1x IC21 512-KiB Wave ROM dump.
- The Q3V/Q3A containers and voice SysEx data do not contain the raw SWP00 PCM samples.
- QS300 has a different host-board arrangement from CS1x. In particular, its H8/SWP00 memory map must not be transplanted into the CS1x driver.
- A shared waveform selector number, waveform name or similar patch is not enough to establish identical physical ROM addresses or identical voice parameter semantics.

## 6. Recommended next engineering use

1. Add a read-only QS300 SysEx bank auditor that reports message count, model ID, block length, stored address, checksum status and candidate page-offset correction without rewriting source data.
2. Use the 1,088-record workbook dumps as test vectors for a **QS300 format parser**, not as CS1x factory voices.
3. Correlate the workbook's waveform selector names with the known ordered QS300/MU50 4-MiB Wave ROM image as a separate cross-model experiment.
4. Keep the CS1x sound engine gated on CS1x-specific evidence: IC15 firmware, direct IC20/IC21 readbacks, IC9/IC12 CE/OE decode and measured CS1x SWP00 transactions.

No copyrighted ROM or voice-bank payload has been copied into this repository. Only the inventory, derived metadata and analysis conclusions are recorded here.


## 7. Direct audit of all 1,088 voice records (2026-12-16)

The supplied workbook was re-read from its original SysEx hex strings and checked against the official QS300 bulk-dump rule. The result is:

| Check | Result |
|---|---:|
| Voice records | 1,088 |
| Complete message length | 392 bytes each, including F0 and F7 |
| Data block | 381 bytes (0x17D) |
| Common + element layout | 61 + (4 × 80) bytes |
| Records with one complete F0…F7 frame | 1,088 / 1,088 |
| Valid Yamaha checksum | 1,088 / 1,088 |
| Active element records | 2,213 |
| Distinct active Wave Numbers | 164 |
| Active Wave Numbers with a workbook name | 164 / 164 |

The active element-count distribution is 361 voices with one active element, 438 with two, 180 with three, and 109 with four. The Common Element Switch byte at payload offset 0x0B uses bits 0–3 for Elements 1–4, as listed in the official Yamaha QS300 data table.

The key/velocity selectors are not all full-range defaults: 200 of the 2,213 active element records have a non-default key range, and 59 have a non-default velocity range. This is useful evidence that the parser/test model must preserve per-element splits rather than treating a voice as one sample per whole keyboard.

The official element parameter table labels the two-byte field at address 0x4D as Address Offset. In this workbook audit, 190 active elements have a non-zero value there (58 distinct non-zero values). Preserve this field as Address Offset; there is no evidence here that it is a physical SWP00 sample byte address or a Wave ROM base.

The workbook ReadMe identifies the entries as a user-collected collection of QS300 voices downloaded from the web, originally circulated in September 1999. It explicitly invites adding/removing community voices. These 1,088 records are therefore a broad QS300 voice test corpus, not a 1,088-entry Yamaha factory voice ROM dump.

The 14-bit Wave Number is assembled from the two element bytes documented by Yamaha (first byte bits 13..7, second byte bits 6..0). This audit feeds the separate, explicitly unproven numeric crosswalk described in [QS300 ↔ MU50 Wave ID crosswalk hypothesis](QS300_MU50_WAVE_ID_CROSSWALK_HYPOTHESIS.md). The host firmware sample-set lookup is not inferred from the workbook labels alone.

Official Yamaha reference:
- QS300 Sound Lists and MIDI Data, QS300 native bulk dump and 0x17D byte count: https://data.yamaha.com/files/download/other_assets/6/320956/QS300E2.pdf
- Element Switch, Wave Num, key/velocity limits, Note Shift, Detune and Address Offset are listed in the same document's Normal Voice Common / Normal Voice Element parameter tables.
