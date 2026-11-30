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

The CS1x Data List publishes the 128 program names/categories for XG Normal Bank 0; all 128 have now been added. Another 62 named alternatives are mapped across XG banks 1, 3, 6, 8, 12, 14, 16, 17, 18, 19, 20 and 24.

The CS1x Owner's Manual lists the XG normal-bank selectors available in Multi mode: LSB 0, 1, 3, 6, 8, 12, 14, 16–20, 24, 25, 27, 28, 32–43, 45, 64–72 and 96–101. These are recognized as XG Normal bank selectors when MSB=0. Alternative XG names from the published Bank 1, 3, 6, 8, 12, 14, 16, 17, 18, 19, 20 and 24 columns are also catalogued where the Data List explicitly populates a cell. Other recognized alternative-bank cells remain pending.

MSB=64, LSB=0 is the XG SFX bank. A name/sample map for these XG entries is not included here yet.

## Implementation boundary

`resolveVoice()` validates bank/program selectors and returns bank family, display bank name, program number and MIDI Program Change number. It returns names for populated PRE00–PRE11 cells, PRE12 drum kits, all XG Normal Bank 0 programs and the documented alternative XG cells above. `ValidBankNameNotCatalogued` means the bank/program selector is valid but that particular Data List cell has no name entry in the current catalog; it does not mean PCM addresses are known.

This catalog is metadata only. It does not invent AWM2 waveform/sample start addresses, loop points, multisample splits, or SWP00 pitch increments. Those still require verified waveform ROMs and the firmware's voice/sample map.

## Sources

- Yamaha CS1x Data List (official Yamaha PDF): https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf
- Yamaha CS1x Owner's Manual / Data List PDF: https://data.yamaha.com/files/download/other_assets/6/333546/CS1xE1.pdf
