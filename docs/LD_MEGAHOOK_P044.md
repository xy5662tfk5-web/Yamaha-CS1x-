# LD_MegaHook P044 — verified voice reference

## Original SysEx

- Source: user-provided `CS1x 044 LD_MegaHook.zip`
- Embedded source file: `resources/user-performances/044_LD_MegaHook.SYX`
- Size: 317 bytes
- Structure: 7 packets, lengths 57, 32, 20, 52, 52, 52, 52 bytes
- All seven CS1x checksums validate
- Performance slot address: `0x70 / 0x2B` (P044, 1-based)

## Voice identities from the Yamaha Data List

The four layer selectors are not generic XG Normal Voice selectors. Yamaha's CS1x Data List page 12, “Voices for Performances (Bank PRE 0–11)”, defines MSB 63 for all twelve Performance voice banks, LSB 4–7 as User Performance banks PRE04–PRE07, and PGM 44 as the four entries below:

| Layer | MSB:LSB | Program | Yamaha voice identity |
|---:|---:|---:|---|
| 1 | 63:4 | 44 | MegaHk A |
| 2 | 63:5 | 44 | MegaHk B |
| 3 | 63:6 | 44 | MegaHk C |
| 4 | 63:7 | 44 | MegaHk D |

The category is Ld (Lead). The source mapping is transcribed into `044_LD_MegaHook.voice-reference.csv`.

## Why it is selectable but not yet audible

The Runtime importer can load all seven Performance SysEx blocks and make P044 selectable. The current reference Runtime does not contain the AWM2 element/sample zones or SWP00 control profiles for these four MegaHk voices. The loader deliberately marks the preset as `AWM2 MAP MISSING` rather than fabricating sample locations or register profiles.

The Yamaha CS1x Service Manual identifies the relevant hardware resources:

- IC15: main ROM, part XR725C00, 8M
- IC18: SWP00 tone generator, part XQ036A00
- IC20: Wave ROM 1, part XR709A00, 32M
- IC21: Wave ROM 2, part XS291A00 / MSM534021B, 4M

The supplied Wave1 reference candidate matches the IC20 part family and known MU50 reference image, but is not a direct read of a CS1x board. The current Runtime uses an explicit Wave2 placeholder. A faithful MegaHk map still requires the IC15 voice/element descriptors, the correct IC20/IC21 sample contents and loop/root metadata, and the corresponding SWP00 voice-control words.

## References

- Yamaha CS1x Data List (English), page 12: https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf
- Yamaha CS1x Service Manual, parts list and DM board: https://medias.audiofanzine.com/files/yamaha-cs1x-service-manual-477994.pdf

This reference captures verified voice names and selector addresses only. It does not claim to recover undocumented AWM2 element counts, waveform IDs, ROM offsets, sample formats, loops, root pitches or SWP00 register profiles.
