# ROM manifest

No ROM binaries are distributed with this repository.

| Slot | Expected role | Candidate label / file | Size | CRC32 | SHA-1 | Status |
|---|---|---|---:|---|---|---|
| CS1X-WAVE-A | Wave ROM 1 — XR709A00 / MX23C3210MC-12 | 4 MiB physical chip | 4,194,304 | TBD | TBD | Not dumped / not verified |
| CS1X-WAVE-B | Wave ROM 2 — XS291A00 / MSM534021B | 512 KiB physical chip | 524,288 | TBD | TBD | Not dumped / not verified |
| CS1X-MAIN | Main ROM — 272AV*** | 8 Mbit | 1,048,576 | TBD | TBD | Not dumped / not verified |

## External comparison leads

| Device/source | MAME filename | Size | CRC32 | SHA-1 | Interpretation |
|---|---|---:|---|---|---|
| Yamaha MU10 | `xr709a0.ic11` | `0x400000` | `4261c0bc` | `5286b933976f9e3a9ca82523b8d591b616cf9479` | MU10 candidate only; not confirmed as CS1x |
| Yamaha MU50 / DB50XG ROM A | `xq057c0.ic18` / `xq730b0.ic9` | `0x200000` | `d4adbc7e` | `32f653c7644d060f5a6d63a435ae3a7412386d92` | Cross-device comparison candidate |
| Yamaha MU50 / DB50XG ROM B | `xq058c0.ic19` / `xq731b0.ic10` | `0x200000` | `7b68f475` | `adf68689b4842ec5bc9b0ea1bb99cf66d2dec4de` | Cross-device comparison candidate |

## MU50 reference image (comparison only, not a CS1x ROM set)

MAME's MU50 driver places two 2 MiB mask ROMs in a 4 MiB SWP00 region:
- XQ057B00 / xq057c0.ic18: offset 0x000000, size 0x200000, CRC32 d4adbc7e, SHA-1 32f653c7644d060f5a6d63a435ae3a7412386d92.
- XQ058B00 / xq058c0.ic19: offset 0x200000, size 0x200000, CRC32 7b68f475, SHA-1 adf68689b4842ec5bc9b0ea1bb99cf66d2dec4de.

This 4 MiB image is a useful comparison candidate for the CS1x 4 MiB Wave ROM 1. No byte-for-byte match has been established. Do not label either MU50 chip as a CS1x ROM.

## Required provenance fields for each physical dump

- Product and PCB revision
- IC reference designator and complete chip marking
- Chip datasheet / organization
- Dump tool, voltage, pinout and read mode
- Raw dump size and read count
- Whether the bytes were word-swapped, lane-interleaved or otherwise transformed
- CRC32, SHA-1 and SHA-256 of the untouched raw dump
- Reference source and date
- Any mismatch between expected and observed size/hash

Never overwrite the untouched raw dump with a transformed image. Keep Wave ROM 1 and Wave ROM 2 as independent physical files; the current code does not presume their concatenation or SWP00 chip-select mapping.
