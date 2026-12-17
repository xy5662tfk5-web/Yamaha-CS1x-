# CS1x IC21 (Wave ROM2, 512 KiB): reverse-engineering result and dump path

**Current conclusion:** the genuine IC21 byte image is not present in the MAME SWP00 sets examined or in the available QS300/MU50 Wave ROM pair. QS300 can provide the common AWM2 descriptor format, SWP00 register programming model and a practical Wave-ROM read-port protocol; it cannot supply CS1x-specific IC21 bytes. The project therefore now treats IC21 as `NO_DUMP`, rather than pretending an all-`0xFF` file is the ROM.

## 1. What the CS1x service manual establishes

The Yamaha CS1x Service Manual (1996, document 2.7K-454) establishes:

- Overall Wave ROM size: 4.5 MB.
- IC20: 32-Mbit Wave ROM1, Yamaha part `XR709A00`, device marking `MX23C3210MC-12` — 4 MiB.
- IC21: 4-Mbit Wave ROM2, Yamaha part `XS291A00`, device marking `MSM534021B` — 512 KiB.
- SWP00 wave-memory bus: `MA0..MA23` (24 address bits) and `MD0..MD7` (8 data bits).
- The DM circuit diagram shows two separately numbered Wave ROM devices and an inverter in the Wave-ROM area.

The service manual identifies the chip capacities and bus widths. It does **not** by itself provide a complete CE/OE truth table or prove the SWP00 bus base for IC21.

Sources:
- [Yamaha CS1x Service Manual — specifications and circuit diagram](https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf)
- [ManualsLib page 52 — DM circuit diagram](https://www.manualslib.com/manual/4081037/Yamaha-Cs1x.html?page=52)

## 2. MAME inventory: every SWP00 set with a declared Wave ROM

The current MAME source tree has these direct SWP00 Wave-ROM declarations:

| MAME system | Wave ROM region | Declared images | What it tells us |
|---|---:|---|---|
| MU10 (`ymmu10.cpp`) | 4 MiB | `xr709a0.ic11`, 4 MiB, CRC32 `4261C0BC` | One combined image; source comment describes MU10 as a screen-less MU50 with identical SWP00 Wave ROM. |
| MU50 (`ymmu50.cpp`) | 4 MiB | `xq057c0.ic18` at `0x000000`, 2 MiB; `xq058c0.ic19` at `0x200000`, 2 MiB | Sequential, not interleaved. |
| QS300 (`ymqs300.cpp`) | 4 MiB | `xq057c0.ic10` at `0x000000`, 2 MiB; `xq058c0.ic11` at `0x200000`, 2 MiB | Same two byte images as MU50; the SubCPU firmware is available for reverse engineering. |
| EOS B900 (`ymqs300.cpp`) | 4 MiB | Same `xq057c0.ic10` + `xq058c0.ic11` pair | Same QS300-family machine definition and Wave ROM pair. |
| DB50XG (`db50xg.cpp`) | 4 MiB | `xq730b0.ic9` at `0x000000`, 2 MiB; `xq731b0.ic10` at `0x200000`, 2 MiB | Driver comment says same SWP00 and same Wave ROMs as MU50; hashes match the MU50 pair. |
| DB60XG (`db60xg.cpp`) | 4 MiB | Same `xq730b0.ic9` + `xq731b0.ic10` pair | Same 4-MiB pair. |

All five machine declarations resolve to the same 4-MiB common Wave ROM content, CRC32 `4261C0BC`, SHA-1 `5286b933976f9e3a9ca82523b8d591b616cf9479`.

Related but **not interchangeable** MAME systems:
- QY70 source includes a commented-out `SWP00` device and refers to a SWP00M variant; it is not an emulated 512-KiB IC21 dump.
- PSR340 uses SWX00B, a different sound subsystem.
- MAME has no CS1x or CS2x machine/ROM declaration containing IC21.
- The PSR-520/PSR-620 service manual is a useful separate two-ROM Wave-memory board reference (PSR-620 uses two 16-Mbit Wave ROMs, 4 MiB total), but it does not contain the CS1x 4-Mbit IC21 image.

MAME sources:
- [MU10](https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu10.cpp)
- [MU50](https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu50.cpp)
- [QS300 / EOS B900](https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymqs300.cpp)
- [DB50XG](https://github.com/mamedev/mame/blob/master/src/devices/bus/waveblaster/db50xg.cpp)
- [DB60XG](https://github.com/mamedev/mame/blob/master/src/devices/bus/waveblaster/db60xg.cpp)
- [SWP00 device](https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp)

## 3. What QS300 proves—and what it cannot prove

The supplied QS300 ROM pair is the same 4-MiB common image used by MU50/DB50XG/DB60XG. QS300 SubCPU ROM `xq056e0.ic09` is 512 KiB, CRC32 `FF0ED0F9`, SHA-1 `be80b5e7c701db708e435c2c825d562cf20a284e`.

The recovered AWM2 directory in normalized `xq056e0.ic09` contains:
- sample descriptor array at `0x3F748`, 1,141 records × 16 bytes;
- Wave Number pointer table at `0x43E98`, 247 entries including a terminal sentinel;
- the descriptor arrays match MU50 v1.05 at their corresponding model-specific ROM offsets.

I audited every one of the 1,141 QS300 descriptor read footprints against the actual ordered 4-MiB Wave ROM pair:
- valid descriptors: 1,141;
- invalid/out-of-range descriptors: 0;
- minimum sample byte: `0x000000`;
- maximum exclusive read end: `0x3FF8F0`;
- unused tail after the highest descriptor read: `0x710` bytes.

**No QS300 descriptor references the 512 KiB IC21 extension.** It is therefore incorrect to fill IC21 by copying QS300 Wave ROM1, or to infer a CS1x-specific Wave Number-to-IC21 mapping from QS300 alone. QS300 is the reference for the common AWM2 directory and SWP00 protocol, not the missing data payload.

## 4. SWP00 contains a host-readable Wave ROM port

A useful reverse-engineering hook exists in MAME's SWP00 register model:

- Control register offset `0x02`: `waverom_access_r/w`.
- Control register offset `0x03`: `waverom_val_r`.
- The read helper returns `read_byte(m_streaming[0x1f].sample_address_get())`.
- `sample_address_get()` returns the current 24-bit address and increments it by one.
- The 24-bit sample address is written via channel-register indices `0x31`, `0x32`, `0x33` (high, middle, low byte).

MAME's `rchan()` mapping formula is:

```cpp
slot = ((registerIndex & 0x3e) << 5) | (registerIndex & 1);
map(slot, slot).select(0x3e);
```

For the diagnostic channel 31 (`0x1f`), this yields these offsets inside the SWP00 0x800-byte host window:

| Purpose | Register index | SWP00 window offset |
|---|---:|---:|
| Wave ROM address high | `0x31` | `0x63F` |
| Wave ROM address middle | `0x32` | `0x67E` |
| Wave ROM address low | `0x33` | `0x67F` |
| Wave ROM access/status | control `0x02` | `0x002` |
| Wave ROM data byte | control `0x03` | `0x003` |

The project now has this map as compile-time constants and regression tests in:
- `include/cs1x/swp00_wave_rom_read_port.hpp`
- `tests/swp00_wave_rom_read_port_test.cpp`

### Important hardware caveat

MAME's current SWP00 implementation stores writes to `waverom_access`, and its busy-status reader always returns zero with a comment that non-zero means "busy". The actual busy/access handshake is therefore not fully emulated by MAME. The data-port read and address auto-increment are modelled, but the command value and any required delay must be checked on physical hardware.

The **CPU base address and byte-address stride** are host-model-specific:

- MU50 uses `0x400000–0x4007FF` in MAME, with logical register stride 1.
- QS300 SubCPU uses `0x200000–0x2007FF`, with logical register stride 1.
- CS1x uses the H8 Area 2 selected by CS2. In Modes 3/4 that area begins at candidate base `0x400000`; the physical mode straps still need measurement.
- The H8/3002 Hardware Manual §6.3.3/Table 6-4 states that an 8-bit area uses D15–D8 for every byte address, while a 16-bit area presents D15–D8 on even byte addresses and D7–D0 on odd byte addresses.
- The CS1x DM trace places the 8-bit SWP00 host data interface on D15–D8 and uses HWR/RD. Therefore two CS1x translations are now modelled: Area 2 8-bit (ABW2=1), register stride 1; or Area 2 16-bit upper lane (ABW2=0), register stride 2. The 8-bit case is the stronger hypothesis. For Mode 3 it is the reset default; for Mode 4 firmware would need to configure ABW2.

The register offsets above are within the SWP00 0x800-byte aperture, not absolute H8 addresses. The CPU base and stride remain hypothesis-gated until the actual MD2–MD0 straps and ABWCR Area-2 setting are measured or recovered from a CS1x IC15 firmware image.

### CS1x H8 host-port address stride

The core now keeps the two H8 Area-2 hypotheses separate rather than silently treating them as equivalent. `Swp00HostBus` exposes `Cs1xMainCpu8BitAreaHypothesis` (stride 1) and `Cs1xMainCpu16BitUpperLaneHypothesis` (stride 2); both remain disabled unless a caller explicitly allows hypothesis mappings. The legacy profile name is an alias for the stride-1 candidate only.

The integration test programs channel 31's high/middle/low address registers through each candidate mapping, verifies those registers read back, reads the SWP00 status register without writing the undocumented access latch, reads the known Wave1 start/end bytes from a deterministic reference fixture, and confirms the next address is outside the loaded 4-MiB image. This test validates our software translation and MAME-derived port model; it is not a physical CS1x bus measurement.

For a physical probe, record at least:
- IC11 mode strap levels MD2/MD1/MD0 (pins 77/76/75) during reset;
- ABWCR Area-2 bit (ABW2) after firmware initialization, or the actual bus lane/address strobe;
- CPU byte address used for SWP00 register offset 0x003;
- raw status byte at offset 0x002;
- known Wave1 results at addresses 0x000000, 0x000001, 0x000100, 0x012345, 0x123456, 0x200000 and 0x3FFFFC–0x3FFFFF.

Do not try IC21 candidate addresses until the known Wave1 vectors match.

### Golden Wave1 probe vectors and capture verifier

Added `docs/CS1X_WAVE1_PROBE_GOLDEN_VECTORS.json`, derived from the byte-exact 4-MiB XR709A00 reference candidate (CRC32 `4261C0BC`, SHA-1 `5286b933976f9e3a9ca82523b8d591b616cf9479`, SHA-256 `9756a9371d3c057b6fd7e1d6716c5e31fac9515356d056ab1ce651306a53ace9`). The vector table contains sparse addresses from the start, middle and end of Wave1; it is reference data, not proof that the user's physical IC20 has already been read.

`tools/verify_cs1x_wave1_probe_capture.py` verifies a JSON capture against those golden bytes, checks that the reported CPU register addresses obey the selected stride, and records the raw status byte without inventing its busy semantics. The verifier deliberately reports `hardware_authenticity_proven=false` and `physical_decode_confirmed=false` even when every sparse byte matches.

Expected capture envelope:

```json
{
  "schema": "CS1X_SWP00_WAVE1_PROBE_CAPTURE_V1",
  "host_window": {
    "base_address": "0x400000",
    "cpu_address_stride": 1,
    "register_cpu_addresses": {
      "address_high": "0x40063F",
      "address_middle": "0x40067E",
      "address_low": "0x40067F",
      "status": "0x400002",
      "data": "0x400003"
    }
  },
  "swp00": {
    "address_channel": 31,
    "register_offsets": {
      "address_high": "0x63F",
      "address_middle": "0x67E",
      "address_low": "0x67F",
      "status": "0x002",
      "data": "0x003"
    },
    "status_raw": "0x00"
  },
  "reads": [
    {"wave_address": "0x000000", "value": "0xFF"}
  ]
}
```

The same envelope can describe the stride-2 candidate by setting `cpu_address_stride=2` and doubling each CPU register address relative to the base. A real probe must include every golden address in the JSON vector file, not just the illustrative first entry above.

CI runs the verifier's regression tests; the verifier itself does not access or alter a physical synthesizer.

## 5. IC21 bus-window hypothesis

The capacity arithmetic gives one simple candidate:
- IC20: `0x000000–0x3FFFFF` (4 MiB).
- IC21: `0x400000–0x47FFFF` (512 KiB).

This is a **contiguous-window hypothesis**, not a measured CE/OE decode. It fits the two physical capacities and SWP00's 24-bit MA bus, but possible mirroring/aliasing or a different chip-select decode has not been excluded.

The production WaveBusMap must continue to reject this hypothesis unless an explicit diagnostic override is enabled. The readback process should test the known Wave1 endpoints, candidate IC21 range and the boundary after IC21 before promoting the map:
- `0x3FFFFF` — known final Wave1 byte;
- `0x400000` — candidate IC21 first byte;
- `0x47FFFF` — candidate IC21 final byte;
- `0x480000` — first address after the contiguous 4.5-MiB candidate.

## 6. Practical IC21 dump plan using the SWP00 port

A physical CS1x (or a donor board with the same IC21 content) is currently the missing source. If the instrument is available, a small H8 diagnostic firmware can avoid desoldering the mask ROM:

1. Confirm the CS1x main-H8 SWP00 host aperture from the DM schematic/board decode. Do not assume the MU50 base without measurement.
2. Initialise the SWP00 control interface and write a chosen 24-bit address to channel 31 at offsets `0x63F`, `0x67E`, `0x67F`.
3. Read the Wave ROM access/status register at offset `0x02` and test the physical ready/busy semantics. MAME's stub always reports ready; hardware timing is not yet confirmed.
4. Read bytes from offset `0x03`. MAME's model advances channel 31's address by one on every data-port read.
5. First test known Wave1 addresses (including `0x000000` and `0x3FFFFF`) and compare them against the known 4-MiB Wave1 image. Only after this matches should the test cross into candidate IC21 addresses.
6. Read the candidate 512 KiB in small sequenced chunks and stream them to a host using a checksummed SysEx envelope or the board's verified host serial link. Include chunk sequence, start address, length and checksum so dropped bytes can be detected.
7. Repeat the complete dump twice. The two 512-KiB files must be byte-identical. Then run `tools/audit_cs1x_ic21_dump.py` to fingerprint the image and compare it against Wave1 for an accidental duplicate.
8. Promote the image to `DumpVerified` only after the read method is repeatable and the IC21 source is recorded. Promote the bus window separately only after CE/address decode is traced.

This does not magically regenerate mask-ROM bits from QS300. It provides a concrete SWP00 read path by which the missing chip can be captured from the actual instrument.

## 7. Current repository behavior

The MU50 Wave ROM1 reference bundle now uses:

```ini
wave_rom_1=wave1.bin
wave_rom_1_crc32=0x4261C0BC
wave_rom_2=NO_DUMP
wave_rom_2_crc32=NO_DUMP
```

No placeholder Wave2 file is created. The RuntimeSession loads Wave1 normally and reports IC21 as absent. If a `wave_windows.psv` entry attempts to map `wave2` without a real IC21 image, materialization fails. This prevents a fake all-`0xFF` chip from being mistaken for a dump.

When a real image is captured, use:
```ini
wave_rom_2=wave2.bin
wave_rom_2_crc32=0xXXXXXXXX
```
and add its physical bus window only with its current evidence level. The new validator:
```sh
python3 tools/audit_cs1x_ic21_dump.py wave2.bin --wave1 wave1.bin \
  --json-out ic21-audit.json
```

## 8. What remains impossible without another source

The six PRE12 drum kits (MSB 63 / LSB 12) are now a leading content hypothesis for some IC21-only samples, but the official Data List/Blue Book do not explicitly bind PRE12 to IC21. The note assignments are captured in [CS1x PRE12 drum-kit / IC21 hypothesis](CS1X_PRE12_DRUMKIT_IC21_HYPOTHESIS.md); a MIDI capture generator is available at `tools/generate_cs1x_pre12_capture_midi.py`.

Without a physical IC21 readback, a byte-exact CS1x IC15 firmware trace that reveals its sample map, or a donor Yamaha instrument proven to use the same XS291A00 content, the actual 512 KiB cannot be recovered from the QS300/MU50 4-MiB bank. A generated filler or an arbitrary 512-KiB slice would be a fabricated ROM and could silently play wrong samples. The project deliberately does not do that.
