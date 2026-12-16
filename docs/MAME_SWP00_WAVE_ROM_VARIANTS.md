# MAME SWP00 Wave ROM source variants

## Result

MAME declares one identical 4-MiB SWP00 waveform image through four ROM-set layouts / five model names:

| MAME model(s) | Driver source | SWP00 region declaration | Sequential ROM members | Combined image |
|---|---|---|---|---|
| QS300, EOS B900 | `src/mame/yamaha/ymqs300.cpp` | `ROM_REGION16_LE(0x400000, "swp00", 0)` | `xq057c0.ic10` at `0x000000`; `xq058c0.ic11` at `0x200000` | 4 MiB |
| MU50 | `src/mame/yamaha/ymmu50.cpp` | `ROM_REGION(0x400000, "swp00", 0)` | `xq057c0.ic18` at `0x000000`; `xq058c0.ic19` at `0x200000` | 4 MiB |
| MU10 | `src/mame/yamaha/ymmu10.cpp` | `ROM_REGION(0x400000, "swp00", 0)` | `xr709a0.ic11` at `0x000000` | 4 MiB |
| DB50XG | `src/devices/bus/waveblaster/db50xg.cpp` | `ROM_REGION(0x400000, "swp00", 0)` | `xq730b0.ic9` at `0x000000`; `xq731b0.ic10` at `0x200000` | 4 MiB |
| DB60XG / XR385 | `src/devices/bus/waveblaster/db60xg.cpp` | `ROM_REGION(0x400000, "swp00", 0)` | `xq730b0.ic9` at `0x000000`; `xq731b0.ic10` at `0x200000` | 4 MiB |

All paired variants use plain sequential `ROM_LOAD` at the listed offsets: there is no byte interleave or word swap on the waveform chips. QS300's region is tagged `ROM_REGION16_LE`, but its two waveform file loads are still sequential and the content matches the other models byte-for-byte.

## Exact chip fingerprints

| Region segment | Size | CRC32 | SHA-1 |
|---|---:|---|---|
| First 2 MiB | 2,097,152 | `D4ADBC7E` | `32f653c7644d060f5a6d63a435ae3a7412386d92` |
| Second 2 MiB | 2,097,152 | `7B68F475` | `adf68689b4842ec5bc9b0ea1bb99cf66d2dec4de` |
| Combined 4 MiB | 4,194,304 | `4261C0BC` | `5286b933976f9e3a9ca82523b8d591b616cf9479` |

The MU10 single-file `xr709a0.ic11` has the combined fingerprint above. This is particularly relevant because the CS1x service documentation identifies its IC20 Wave ROM1 as the 32-Mbit XR709A00 family. It makes the MU10 image a strong content reference for CS1x IC20, but does not replace a physical IC20 readback.

## Project loader support

`tools/build_qs300_sample_map.py::load_wave_rom_pair()` now accepts:

- original `qs300.zip` / `eosb900.zip` member layout;
- `mu50.zip` pair layout;
- `db50xg.zip` and `db60xg.zip` pair layout;
- `mu10.zip` combined single-chip layout;
- a raw 4-MiB SWP00 region image with the exact combined CRC/SHA.

The loader verifies every 2-MiB chip fingerprint for paired sets and the complete 4-MiB fingerprint for all layouts. The resulting `wave1.bin` is always the same canonical 4-MiB byte image. The manifest records which MAME profile and member names supplied it.

The QS300 voice descriptors still come from QS300 SubCPU firmware. Only the sound ROM source is interchangeable because MAME and the exact hashes prove that the underlying 4-MiB content is identical. Voice/parameter conversion and host CPU maps do not become interchangeable.

## Important separation: host register map versus internal Wave ROM

MAME maps the QS300 SubCPU SWP00 register aperture at host address `0x200000–0x2007FF`. MU50, MU10 and the DB50XG/DB60XG WaveBlaster boards map their host SWP00 register aperture at `0x400000–0x4007FF`. These are host-CPU bus addresses for register access.

Separately, the SWP00 device consumes the 4-MiB ROM region through its internal 24-bit address / 8-bit data sample bus. Do not mistake the QS300 host register base `0x200000` for the sample ROM base. The RuntimeBundle's single `wave1` entry describes the logical SWP00 Wave ROM image; its CS1x physical CE/address decode still remains hypothesis-only.

## Wave ROM2 / CS1x IC21

None of these MAME SWP00 layouts adds the CS1x 512-KiB IC21 image. The QS300/MU50/DB50XG/MU10 image is only the 4-MiB region above. The project therefore writes:

```ini
wave_rom_2=NO_DUMP
wave_rom_2_crc32=NO_DUMP
```

and does not create an all-`0xFF` fake ROM file. The runtime loader already treats `NO_DUMP` as an absent optional second chip. IC21 needs a genuine dump or a separate exact match from a MAME source before it can be enabled.

## Sources

- [MAME QS300 / EOS B900 ROM declarations](https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymqs300.cpp)
- [MAME MU50 ROM declarations](https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu50.cpp)
- [MAME MU10 combined Wave ROM declaration](https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu10.cpp)
- [MAME DB50XG ROM declarations](https://github.com/mamedev/mame/blob/master/src/devices/bus/waveblaster/db50xg.cpp)
- [MAME DB60XG ROM declarations](https://github.com/mamedev/mame/blob/master/src/devices/bus/waveblaster/db60xg.cpp)
- [MAME SWP00 device](https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp)
