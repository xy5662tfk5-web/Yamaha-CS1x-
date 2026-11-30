# PFN catalogs and archived source page

This note records the manual cross-check of the auxiliary files in Performances.zip and the CS1x Editor LHA.

## 1. Four PFN files are human-readable catalogs

All four files are plain ASCII text with CRLF line endings. Each contains 128 numbered rows. The row structure is:

    001  XX PatchName

The three-digit number is the bank slot (1–128), the two-letter field is a category code, and the remaining text is the display name. The PFN files are not SysEx dumps and do not contain waveform data.

| PFN file | Size | Rows | Cross-checked bank |
|---|---:|---:|---|
| Extra_Perf.PFN | 2,304 | 128 | CS1x Editor Extra.bank and ZIP CS1x_Extra.syx |
| Preset_Perf.PFN | 2,302 | 128 | CS1x Editor Preset.bank |
| User_Perf.PFN | 2,145 | 128 | CS1x Editor default.bank and User.bank |
| 128_Voice.PFN | 2,304 | 128 | ZIP LondonCD.syx |

### Name-match results

Comparisons were made slot-by-slot against the eight-byte display-name field recovered from the corresponding SysEx performance record, ignoring only leading/trailing spaces for the normalized comparison.

- Extra_Perf.PFN ↔ Extra.bank: 128/128 normalized name matches. It also matches the CS1x_Extra.syx bank.
- 128_Voice.PFN ↔ LondonCD.syx: 128/128 name matches.
- Preset_Perf.PFN ↔ Preset.bank: 127/128 name matches. Slot 2 is written as “SinArp” in the PFN catalog and “Sin*Arp” in the SysEx bank.
- User_Perf.PFN ↔ default.bank and User.bank: 124/128 name matches. The four textual differences are:
  - Slot 1: “umTrax2” vs “um Trax2”
  - Slot 27: “EuRail” vs “EurRail”
  - Slot 106: “Morf” vs “ M o r f”
  - Slot 116: “HybrFlt” vs “HybriFlt”

These are name/catalog discrepancies, not evidence that the underlying record checksums are invalid. Keep the original PFN string and raw SysEx name bytes separately in the emulator's metadata model.

## 2. Planet Groove MHT page

The file Performances/Planet Groove/Version/Patches Yamaha CS1X.mht is an archived MIME web page with HTML title “Patches Yamaha CS1X”. Its visible text describes loading .SYX files to a CS1x and lists:

- CSUSER.ZIP — described by the archived page as a full 128-patch CS1x bank containing the original User bank patches that shipped from the factory.
- ALLPATCH.ZIP — described as an archive containing all the .SYX patches listed on the page.
- 51 individual .SYX download links.

The MHT is a saved web page, not the actual CSUSER.ZIP or ALLPATCH.ZIP payload. Treat its descriptions as provenance clues, not proof that any particular bank dump is factory-original. The page carries a Planet-Groove copyright line dated 1998–2007.

## 3. DataListErrors.txt from the Amiga editor

CS1xEdit12.lha includes a text file written by the CS1x Editor author. It documents two alleged Yamaha Data List corrections:

1. Effect Type List: revised LSB values for Flanger and Phaser variations.
2. CS1x System: revised default controller numbers for Knobs 1–6.

These are valuable reverse-engineering notes because the author states that the editor uses the corrected values. They remain third-party claims until checked against the CS1x, MIDI captures, or another authoritative Yamaha source. Do not silently overwrite the official Data List values.

## 4. Implications for the emulator

- Import PFN catalogs as optional metadata layered over the binary Performance record; the SysEx payload remains authoritative for raw bytes.
- Use the confirmed name matches to validate bank parser indexing and the 8-character patch-name field.
- Keep the four mismatch cases as regression fixtures so the importer does not “correct” source names without provenance.
- Preserve the MHT and DataListErrors provenance, but do not treat either as firmware, PCM samples, or a Wave ROM map.
