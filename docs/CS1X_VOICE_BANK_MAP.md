# CS1x voice-bank catalog and program-number normalization

## Primary source

Yamaha CS1x Data List, “Voices for Performances (Bank PRE 0–11)” (printed pages 12–13) and “Voices for Performances (Bank PRE12)” (printed page 14):

- MSB is 63 (0x3F) for PRE banks.
- LSB 0–11 selects PRE00–PRE11.
- PRE00–PRE11 use program numbers 1–128.
- LSB 0–3 are Preset Performance banks; 4–7 are User Performance banks; 8–11 are Additions banks.
- PRE12 uses LSB 12 (0x0C), with six documented drum kits at program numbers 1–6.
- Voice-name transcription in this implementation: PRE00 has 128 names; PRE01–PRE11 add 793 populated category/name cells from the 12-column table; PRE12 has all six drum-kit names. Empty table cells remain unnamed rather than guessed.

The Data List's “Voice Number” parameter is a one-byte value 0x00–0x7F, but the UI/Data List program number is 1–128. Therefore:
- raw SysEx byte 0x00 maps to Data List Program 1 / MIDI Program Change 0.
- raw SysEx byte 0x7F maps to Data List Program 128 / MIDI Program Change 127.

The decoder preserves both forms: `voiceNumberRaw` (0–127) and `voiceNumber` (1–128).

## Other banks found in real Performance layers

The CS1x Data List publishes the 128 program names/categories for XG Normal Bank 0; all 128 have now been added. Another 90 named alternatives are mapped across XG banks 1, 3, 6, 8, 12, 14, 16, 17, 18, 19, 20, 24 and 40. The 28 Bank 40 entries were transcribed from the Data List's Bank 25–40 table.

### XG Normal Bank 40 voice names

The Bank 40 column in the Yamaha CS1x Data List (printed page 7) adds these populated program cells:

| Program | Voice name |
|---:|---|
| 1 | PianoStr |
| 3 | ElGrPno1 |
| 5 | HardEl.P |
| 6 | DX Phase |
| 17 | 16+2'2/3 |
| 20 | NotreDam |
| 21 | Puff Org |
| 25 | Nyln&Stl |
| 29 | FunkGtr |
| 31 | FeedbkGt |
| 33 | JazzRthm |
| 34 | Ba&DstEG |
| 39 | TeknoBa |
| 40 | ModulrBa |
| 45 | Susp Str |
| 47 | YangChin |
| 49 | Orchestr |
| 50 | Warm Str |
| 53 | ChoirStr |
| 55 | SynVox2 |
| 57 | WarmTrp |
| 62 | BrssSec2 |
| 64 | SynBras4 |
| 66 | Sax Sect |
| 67 | BrthTnSx |
| 82 | PulseSaw |
| 99 | GlockChi |
| 100 | NylonEP |

A recovered CS1x Performance uses MSB=0, LSB=40, Program 53 in one layer. The Data List resolves this selector to `ChoirStr`; the C++ inspector now resolves it instead of reporting an unnamed valid bank cell.

The CS1x Owner's Manual lists the XG normal-bank selectors available in Multi mode: LSB 0, 1, 3, 6, 8, 12, 14, 16–20, 24, 25, 27, 28, 32–43, 45, 64–72 and 96–101. These are recognized as XG Normal bank selectors when MSB=0. Alternative XG names from the published Bank 1, 3, 6, 8, 12, 14, 16, 17, 18, 19, 20, 24 and 40 columns are also catalogued where the Data List explicitly populates a cell. Other recognized alternative-bank cells remain pending.

MSB=64, LSB=0 is the XG SFX bank. A name/sample map for these XG entries is not included here yet.

## Implementation boundary

`resolveVoice()` validates bank/program selectors and returns bank family, display bank name, program number and MIDI Program Change number. It returns names for populated PRE00–PRE11 cells, PRE12 drum kits, all XG Normal Bank 0 programs and the documented alternative XG cells above. `ValidBankNameNotCatalogued` means the bank/program selector is valid but that particular Data List cell has no name entry in the current catalog; it does not mean PCM addresses are known.

This catalog is metadata only. It does not invent AWM2 waveform/sample start addresses, loop points, multisample splits, or SWP00 pitch increments. Those still require verified waveform ROMs and the firmware's voice/sample map.

## Sources

- Yamaha CS1x Data List (official Yamaha PDF): https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf
- Yamaha CS1x Owner's Manual / Data List PDF: https://data.yamaha.com/files/download/other_assets/6/333546/CS1xE1.pdf


## Factory AWM2 structure: XG Bank 0 element counts

The Yamaha CS1x Data List's XG Normal Voice List provides an `EL` field for Bank 0 and separate EL values for named alternative entries across the Bank 0–24, 25–40, and 41–71 tables. The project exposes this as `VoiceResolution::elementCount`: all 128 Bank 0 values and all currently named alternative selectors have been transcribed into the resolver and regression-tested against the corresponding bank/program rows. Bank 0 contains 76 one-element and 52 two-element voices. This is a voice-element count, **not** a count of PCM samples, Wave IDs or ROM addresses.

This commit covers the alternative bank/program entries already catalogued by name (banks 1, 3, 6, 8, 12, 14, 16, 17, 18, 19, 20, 24 and 40). It does not yet encode every populated cell in the full Yamaha tables for banks 25, 27, 28, 32–39, 41–43, 45, 64–71 and 72/96–101; those entries need to be added before calling the complete alternative-bank matrix finished. The PRE00–PRE12 selector tables do not publish the XG `EL` field: PRE performance layer counts are a separate parameter and cannot be treated as AWM2 element counts. PRE `elementCount` therefore remains unknown rather than inheriting a Bank 0 value.

Sources: Yamaha CS1x Data List, XG Normal Voice List (printed page 6): https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf#page=6 and https://www.manualslib.com/manual/341072/Yamaha-Cs1x.html?page=6. Yamaha's related XG voice-list format labels the same field as “Element number”: https://data.yamaha.com/files/download/other_assets/5/324895/P250E3.pdf#page=6.


## Explicit No Sound cells and PRE12

The Yamaha Data List uses a dedicated No Sound marking for empty PRE bank/program cells. For archived Performance selectors that target documented silent cells, the resolver now returns `VoiceResolveStatus::NoSound`: the selector is within a supported bank/program range, but it is a deliberately silent slot, not a missing sample-map entry. Sixty selector pairs occur in the unfiltered layer inventory and are explicitly tagged this way; only five occur in enabled-layer evidence, while the other 55 appear in muted/unused layers. Other unclassified cells remain `ValidBankNameNotCatalogued` until separately reviewed.

The archive audit also exposed two populated entries missing from the earlier transcription: PRE04/program 21 = `Fx SwepnRn A` and PRE05/program 21 = `Fx SwepnRn B`. Both names are now in the PRE catalogue. PRE12 (MSB 63, LSB 12) is the separately documented six-kit drum bank and is checked as PRE12, not as an unknown bank.

Source: Yamaha CS1x Data List, “Voices for Performances (Bank PRE 0–11)” and “Voices for Performances (Bank PRE 12),” printed pp. 12–14: https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf.
