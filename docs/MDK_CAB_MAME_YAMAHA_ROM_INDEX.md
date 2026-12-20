# MDK.CAB / MAME Yamaha ROM index — CS1x reference findings

## What MDK.CAB contains

`https://mdk.cab/search.php` is the search entry for an indexed MAME ROM catalogue. Its browsable Yamaha pages expose MAME machine metadata, driver source names, ROM filenames, sizes, CRC32 values and, through the MAME source / machine metadata, SHA-1 values. It is a catalogue of MAME-supported machines, not a CS1x firmware release site and not proof that a listed ROM belongs to the CS1x.

Useful catalogue entries:
- MU10: https://mdk.cab/game/mu10
- MU50: https://mdk.cab/game/mu50
- QS300: https://mdk.cab/game/qs300
- Yamaha driver index: https://mdk.cab/driver
- Yamaha manufacturer index: https://mdk.cab/manufacturer

The MDK catalogue indexes MAME 0.289. The upstream MAME driver source is the primary technical authority for the ROM region, offsets and CPU/device configuration; MDK is a convenient discovery/index layer.

## MU10 — closest single-CPU H8/3002 + SWP00 host reference

MAME source: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu10.cpp
MDK entry: https://mdk.cab/game/mu10

Device/host facts from the MAME machine driver:
- H8/3002 (`H83002`) host CPU, configured with a 12-MHz crystal in the MAME MU10 machine description.
- Yamaha SWP00 sound generator with stereo outputs.
- MAME configures a separate SWP00 address map and calls `require_sync()`.
- MIDI input/output are attached to the MU10 host CPU's SCI1 callbacks. This is MU10-specific; CS1x service documentation places external MIDI on RXD0/TXD0 and keyboard receive on RXD1.

### MAME ROM declarations

| Region | MAME file | Raw size | CRC32 | SHA-1 | MAME note |
|---|---|---:|---|---|---|
| Main CPU | `xs289a0.ic07` | `0x80000` (512 KiB) | `6438C5A7` | `4c2bb0c53a756d64cf6315b85642cab3b86e39fc` | Source labels this image `Ver0.05 94-Nov-24`; loaded with `ROM_LOAD16_WORD_SWAP` |
| SWP00 waveform region | `xr709a0.ic11` | `0x400000` (4 MiB) | `4261C0BC` | `5286b933976f9e3a9ca82523b8d591b616cf9479` | Source comment: same content as the MU10 ROMs, grouped into one ROM |

The 4-MiB `xr709a0.ic11` fingerprint is the leading CS1x Wave ROM 1 reference. The uploaded MU50 pair `xq057c0.ic18` + `xq058c0.ic19`, concatenated in MAME order, has been compared byte-for-byte with the user's `CS1x_WaveROM1_XR709A00_reference_candidate.bin`; the images are identical (CRC32 `4261C0BC`, SHA-1 `5286b933976f9e3a9ca82523b8d591b616cf9479`, SHA-256 `9756a9371d3c057b6fd7e1d6716c5e31fac9515356d056ab1ce651306a53ace9`). CS1x IC20 is specified as Yamaha XR709A00 / MX23C3210MC-12, also 32 Mbit / 4 MiB. This is a high-confidence IC20 content candidate, but it is still **not a verified physical CS1x dump** until an actual CS1x IC20 read matches the raw bytes/hash.

### MAME MU10 address-map reference (not the CS1x physical map)

| MAME address range | Device |
|---|---|
| `0x000000–0x07FFFF` | 512-KiB MU10 Main ROM |
| `0x400000–0x4007FF` | SWP00 register interface |
| `0x600000–0x607FFF` | 32-KiB work RAM |
| SWP00-local `0x000000–0x3FFFFF` | 4-MiB MU10 waveform ROM region |
| SWP00-local `0xC00000–0xFFFFFF` | MU10 ADC read path |

This is valuable reference code for the H8/3002-to-SWP00 register interface and a possible first-chip waveform-window hypothesis. It is **not** a CS1x memory map: CS1x has a 1-MiB Main ROM, a separate 512-KiB IC21 Wave ROM 2, a different RAM arrangement and a different MIDI SCI routing. No address window or register mapping from MU10 is automatically installed in the CS1x production model.

## MU50 — SWP00 sample-ROM and firmware-version reference

MAME source: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu50.cpp
MDK entry: https://mdk.cab/game/mu50

MAME identifies MU50 as an H8/3003-based instrument with a Yamaha SWP00 sound chip. Its 4-MiB SWP00 region is built from two 2-MiB ROMs:

| SWP00 offset | MAME file | Raw size | CRC32 | SHA-1 |
|---:|---|---:|---|---|
| `0x000000` | `xq057c0.ic18` | `0x200000` | `D4ADBC7E` | `32f653c7644d060f5a6d63a435ae3a7412386d92` |
| `0x200000` | `xq058c0.ic19` | `0x200000` | `7B68F475` | `adf68689b4842ec5bc9b0ea1bb99cf66d2dec4de` |

The MAME source comments that this pair is identical to the DB50XG ROMs. The QS300 MAME driver independently labels the same two files/hashes as identical to the MU50 ROMs. These are useful secondary SWP00 reference images, but they are not the CS1x's physical IC20/IC21 set.

### MU50 BIOS versions — explicitly not CS1x OS versions

MAME documents three 512-KiB MU50 CPU ROM alternatives:

| MU50 version | MAME file | CRC32 | SHA-1 |
|---|---|---|---|
| v1.05, Aug 21 1995 | `xr174c0.ic7` | `902520A4` | `9ca892920598f9fdf08544dac4c0e54e7d46ee3c` |
| v1.04, May 22 1995 | `yamaha_mu50.bin` | `507168AD` | `58c41f10d292cac35ef0e8f93029fbc4685df586` |
| v1.02, Apr 20 1995 | `xq332e0.bin` | `6FE5BDF5` | `74bb630f8cc575e059cc52cd43b3310e09f26a49` |

These version labels refer to **Yamaha MU50 firmware**, not the CS1x IC15 Main ROM. MU50's image is 512 KiB and belongs to an H8/3003 system; CS1x IC15 is a different 1-MiB Main ROM on an H8/3002. The CRC `902520A4` must never be entered as a CS1x V1.05 fingerprint.

## QS300 — useful H8/3002 16-MHz + SWP00 comparison

MAME source: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymqs300.cpp
MDK entry: https://mdk.cab/game/qs300

The QS300 driver configures two H8/3002 processors at 16 MHz and one SWP00. Its main CPU sends MIDI input/output through SCI0; the second H8/3002 is used for panel/control/ADC duties and communicates through latches. The main CPU therefore demonstrates a Yamaha H8/3002 + 16-MHz + SWP00 design, and its SCI0 MIDI routing is consistent with the CS1x service-manual labels RXD0/TXD0 for external MIDI. This is a corroborating architecture example, not proof that the CS1x uses the same firmware, I/O wiring or memory map.

The QS300 SWP00 region is declared `ROM_REGION16_LE(0x400000, "swp00", 0)` and uses the same two 2-MiB ROM images as MU50, with identical CRC32/SHA-1 values. MAME's source explicitly comments `Identical to the mu50 roms`.

QS300's program ROMs are not CS1x firmware: its main CPU region is 2 MiB (`xq055e0.ic04` and `xq320e0.ic24`), its sub-CPU region is 512 KiB (`xq056e0.ic09`), and it has a different two-processor control layout.

## Implications for this CS1x project

1. Keep MU10 as the primary reference for the single H8/3002 + SWP00 host/audio interface and for the exact XR709A00 4-MiB Wave ROM 1 comparison candidate.
2. Use QS300 as a second H8/3002/16-MHz/SWP00 reference, especially for SCI0 MIDI handling and CPU/SWP00 coexistence, but do not transplant its two-CPU topology or memory map.
3. Use MU50/QS300's two-ROM 4-MiB pair as a secondary sample-data cross-check. Its identity with the MU10 4-MiB reference is already recorded in the project, but none of these images replaces the required physical CS1x IC21 512-KiB dump.
4. Keep MU50 v1.02/v1.04/v1.05 firmware revisions in the MU50-only comparison folder. They are not valid substitutes for CS1x IC15.
5. Continue to require a real CS1x dump or schematic/continuity evidence before marking its Main ROM, Wave ROM 2 address window, BYTE strap, CE/OE or SWP00 sample bus as verified.

## Sources

- MDK.CAB MAME catalogue: https://mdk.cab/search.php
- MDK MU10 / MU50 / QS300 entries: https://mdk.cab/game/mu10 ; https://mdk.cab/game/mu50 ; https://mdk.cab/game/qs300
- MAME MU10 source: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu10.cpp
- MAME MU50 source: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu50.cpp
- MAME QS300 source: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymqs300.cpp
- MAME 0.289 MU50 machine metadata with offsets/SHA-1: https://data.spludlow.co.uk/mame/machine/mu50

No ROM binaries are included or redistributed by this document. It records public catalogue/source fingerprints for local comparison against lawful physical dumps.
## IC21 / MSM534021B — why MU10 cannot answer Wave ROM 2

The CS1x service manual identifies a second physical Wave ROM at IC21, Yamaha XS291A00 / OKI MSM534021B, 4 Mbit = 512 KiB. An OKI datasheet record describes MSM534021B as 524,288 × 8 bits, 5.0-V single supply and TTL-compatible. MU10's MAME ROM declaration provides a single 4-MiB XR709A00 Wave ROM and does not list a separate 512-KiB MSM534021B-equivalent. Therefore the MU10 reference is useful for IC20/Wave ROM 1 only; it cannot supply the IC21 content or its SWP00 chip-select wiring.

The new [CS1X_WAVE2_MSM534021B_DOSSIER.md](CS1X_WAVE2_MSM534021B_DOSSIER.md) records the confirmed organization and unresolved physical map. The Wave ROM audit tool now flags uniform-fill placeholders instead of treating a size-correct all-0xFF image as an ordinary unidentified dump.