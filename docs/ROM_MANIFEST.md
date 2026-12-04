# ROM manifest

No ROM binaries are distributed with this repository.

| Slot | Expected role | Candidate label / file | Size | CRC32 | SHA-1 | SHA-256 | Status |
|---|---|---|---:|---|---|---|
| CS1X-WAVE-A | Wave ROM 1 — XR709A00 / MX23C3210MC-12 | 4 MiB physical chip | 4,194,304 | TBD | TBD | TBD | Not dumped / not verified |
| CS1X-WAVE-B | Wave ROM 2 — XS291A00 / MSM534021B | 512 KiB physical chip | 524,288 | TBD | TBD | TBD | Not dumped / not verified |
| CS1X-MAIN | Main ROM — IC15 / XR725C00 / 272AV*** | 8 Mbit | 1,048,576 | TBD | TBD | TBD | Not dumped / not verified |

## External comparison leads

| Device/source | MAME filename | Size | CRC32 | SHA-1 | Interpretation |
|---|---|---:|---|---|---|
| Yamaha MU10 / CS1x Wave ROM 1 part identity | `xr709a0.ic11` | `0x400000` | `4261c0bc` | `5286b933976f9e3a9ca82523b8d591b616cf9479` | **Direct reference candidate:** CS1x Wave ROM 1 has exact Yamaha part no. XR709A00 and same 32-Mbit MX23C3210MC-12 chip; physical CS1x dump hash pending |
| Yamaha MU50 / DB50XG ROM A | `xq057c0.ic18` / `xq730b0.ic9` | `0x200000` | `d4adbc7e` | `32f653c7644d060f5a6d63a435ae3a7412386d92` | Cross-device comparison candidate |
| Yamaha MU50 / DB50XG ROM B | `xq058c0.ic19` / `xq731b0.ic10` | `0x200000` | `7b68f475` | `adf68689b4842ec5bc9b0ea1bb99cf66d2dec4de` | Cross-device comparison candidate |


## Wave ROM 2 content lead: PRE12 six-kit drum material

The service-manual identity/capacity for IC21 remains **XS291A00 / MSM534021B, 512 KiB**, with no binary dump or hash verified yet. Yamaha's sound documentation provides a high-priority functional lead:

- The CS1x BLUE BOOK page 41 describes an additional half-megabyte of new Techno/Dance/House drum sounds organised as six kits used by Performances 123–128.
- Yamaha's CS1x Data List page 14 exposes six PRE12 Performance drum voices at Bank Select MSB 63 / LSB 12, Programs 1–6: TechKt A, ElctrKtA, JnglKt A, HpHpKt A, 8o8Kit A and 9o9Kit A. Their drum-key assignment table covers MIDI notes 13–96.
- The BLUE BOOK says these sounds are not ordinary XG Drum Voices: they are available as Performance-layer / Multi Part normal voices. The PRE12 selector and key map are useful for control-path and voice-routing tests.

**Hypothesis only:** the capacity match strongly suggests IC21 carries at least some of this extra 512 KiB PRE12 drum waveform content. Neither source explicitly maps PRE12 to IC21, and the Data List does not give SWP00 sample addresses, loops, root pitches or raw ROM offsets. Keep Wave ROM 2 marked **Not dumped / not verified** until a physical binary and provenance are available.

The BLUE BOOK floppy images are not waveform ROMs. `TUTORPFM.MID` is a Bulk Dump ALL of 128 Tutorial Performances; `CSEXTRA.MID` and `CSUSER.MID` are Bulk Dump ALL of 128 EXTRA and USER Performances. These can provide Performance/SysEx settings, but not the IC21 waveform bytes.

See [CS1x Wave ROM 1/2 reference research](CS1X_WAVE1_MU10_REFERENCE.md) for the full hypothesis, sources, PRE12 selector details and the separate MU10 comparison candidate.

## Portable C++ ROM audit utility

The C++ project builds `cs1x_wave_rom_audit` alongside the emulator tools. It accepts either chip independently or both in one invocation:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target cs1x_wave_rom_audit --parallel 2

# Inspect the Wave ROM 1 dump:
./build/cs1x_wave_rom_audit --ic20 /path/to/ic20.bin

# Inspect both physical chips and save a JSON report:
./build/cs1x_wave_rom_audit \
  --ic20 /path/to/ic20.bin \
  --ic21 /path/to/ic21.bin \
  > cs1x-wave-rom-audit.json
```

The utility rejects a file whose size does not match the physical chip capacity (IC20: 4,194,304 bytes; IC21: 524,288 bytes). The physical-chip loaders perform bounded reads, allocating only the expected chip size and rejecting both short and oversized files before loading the image into the ROM set. Its JSON includes the board reference, part marking, Yamaha part number, capacity, actual file size, CRC32 and SHA-256. When only one chip is supplied, the other chip is still listed with `loaded: false` and null digest fields.

Exit status is 0 for a successful report, 2 for invalid arguments, file I/O failures or a size mismatch. The report deliberately sets `dump_authenticity_verified` and `swp00_address_map_verified` to false: a matching digest proves byte identity only, not the dump's source, sample format, chip-select wiring or runtime address window.

## QY700 hardware part cross-check

The Yamaha QY700 parts list identifies IC32 as MX23C3210MC-12 / XR709A00, 32M WAVE ROM, and IC30 as TC170C120SF-003 / XQ036A00, SWP00. This corroborates the physical part number on a second SWP00-based Yamaha board. The QY700 manual does not provide a dumped hash for this chip in the current repository.

## Primary direct reference: MU10 / Yamaha XR709A00

The CS1x service parts list specifies Wave ROM 1 as XR709A00 / MX23C3210MC-12 (32 Mbit). MAME's MU10 image xr709a0.ic11 is exactly 4 MiB and carries CRC32 4261c0bc, SHA-1 5286b933976f9e3a9ca82523b8d591b616cf9479. The Yamaha QY700 service manual independently lists the same XR709A00 / MX23C3210MC-12 wave ROM. This same-part-number identity makes MU10 the primary direct reference candidate for CS1x Wave ROM 1. A physical CS1x dump is still required to establish the byte-for-byte match.

## MU50 reference image (secondary comparison; not a CS1x ROM set)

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

`RomImage` now calculates CRC-32 and SHA-256. `Cs1xWaveRomSet::audit()` exposes both hashes per loaded chip; SHA-256 is rendered as 64 lowercase hexadecimal characters and is covered by the standard `123456789` and `abc` test vectors. These hashes support byte-for-byte identity checks and reproducible evidence records, but do not establish dump authenticity, chip provenance, or a verified address map.


## Embedded keyboard-controller firmware (not a separate ROM IC)

| Target | Device | Capacity | Status | Notes |
|---|---|---:|---|---|
| CS1X-MKS2-CPU | HD63B05V0D73P / Yamaha XR951A00 | 4,096 bytes internal mask ROM (HD6305V0 family) | No CS1x dump in this repository | CPU resides on the MKS2 keyboard board; firmware is integrated into the MCU, not a socketed ROM file |

The Hitachi HD6305V0 family handbook specifies 4 KiB ROM and 192 bytes RAM. The CS1x service manual identifies the actual fitted model as HD63B05V0D73P. Any dump must retain the exact chip marking, board revision and extraction method. A ROM from another Yamaha HD6305V0-based instrument is not interchangeable without a byte comparison and evidence of identical firmware.


## Main firmware public-search status
A second public request is [Sequencer.de, 2026-09-24](https://www.sequencer.de/synthesizer/threads/firmware-fuer-yamaha-cs1x.179923/). Its author mentions commercial listings labelled v1.05; a reply asserts v1.02 based on an AI answer. Neither version has a published binary or hash in that discussion. Both version labels remain unverified; see [IC15 Main ROM discovery](CS1X_IC15_MAIN_ROM_DISCOVERY.md).

As of 2026-12-04, no verified CS1x IC15 Main ROM image was found in the public sources checked. A Gearspace thread started 2026-09-26 asks for any CS1x 8-Mbit IC15 firmware image and still shows zero replies; its mention of version 1.05 as possibly latest is unverified. The service-manual parts list identifies the Main ROM as Yamaha XR725C00 / 272AV***, 8 Mbit (1 MiB). The local audit tool now accepts `--cs1x-chip main` and checks that exact capacity while recording hashes. Do not substitute MU10/MU50/AN1x firmware. See [CS1x IC15 Main ROM discovery](CS1X_IC15_MAIN_ROM_DISCOVERY.md). Thread: https://gearspace.com/threads/yamaha-cs1x-firmware-dump.1469082/
