# CS1x hardware identity: SWP00, ROM map and MU50 compatibility

Last checked: 2026-12-04

## Confirmed by the Yamaha CS1x Service Manual

The June 1996 CS1x Service Manual identifies the sound generator as:

- **TC170C120SF-003 (Yamaha code XQ036A00), SWP00** — the AWM Tone Generator / Standard Wave Processor.
- **HD6413002FP16 (Yamaha code XQ375A00)** — the main CPU.
- **MX23C3210MC-12** — Wave ROM 1, 32 Mbit (4 MiB).
- **MSM534021B** — Wave ROM 2, 4 Mbit (512 KiB).
- `272AV***` — Main ROM, 8 Mbit (1 MiB).
- **M5M5256CFP-70LL** — SRAM listed in the parts list.

The two waveform ROM capacities sum to 36 Mbit = 4.5 MiB, matching the CS1x specification. The service-manual parts list is the primary source for these identities and capacities; the block/circuit diagrams show the SWP00, CPU, ROM and panel circuitry.

For the board-level signal-by-signal worklist and current evidence boundaries, see the [Wave ROM board-trace ledger](CS1X_WAVE_ROM_TRACE_LEDGER.md).

## SWP00 waveform-bus pins: exact package pin numbers

The SWP00 LSI pin-description table on printed page 17 of the June 1996 service manual gives the physical pin numbers below. The repository mirrors these assignments in `include/cs1x/swp00_wave_memory_bus_pinout.hpp` and checks them in `tests/swp00_wave_memory_bus_pinout_test.cpp`.

| SWP00 signal | SWP00 package pin |
|---|---:|
| MD0 | 49 |
| MD1 | 51 |
| MD2 | 52 |
| MD3 | 53 |
| MD4 | 54 |
| MD5 | 55 |
| MD6 | 56 |
| MD7 | 57 |
| MA0 | 59 |
| MA1 | 60 |
| MA2 | 61 |
| MA3 | 62 |
| MA4 | 63 |
| MA5 | 64 |
| MA6 | 65 |
| MA7 | 67 |
| MA8 | 68 |
| MA9 | 69 |
| MA10 | 70 |
| MA11 | 71 |
| MA12 | 72 |
| MA13 | 74 |
| MA14 | 75 |
| MA15 | 76 |
| MA16 | 77 |
| MA17 | 78 |
| MA18 | 79 |
| MA19 | 81 |
| MA20 | 82 |
| MA21 | 83 |
| MA22 | 84 |
| MA23 | 85 |

These are SWP00 package pins and bus bit numbers, not a completed net-to-pin continuity table for the ROM devices. The DM circuit diagram on printed page 62 (PDF page 52) places SWP00, IC20, IC21 and decode logic in the waveform-memory section. The scan confirms the architecture and physical endpoint identities, but its fine traces are not sufficiently legible to sign off every MA-to-address-pin and decoder-to-CE/OE connection. The remaining board-side trace must still establish which MA bits reach each ROM address pin, how the IC20 BYTE input is strapped, how IC21's address bus is wired, and which decoder output controls each chip enable.

The IC20 component pinout is available from the exact MX23C3210MC-12 datasheet and is modelled separately in `cs1x_wave_rom_pinout.hpp`; the type now explicitly marks the component pinout verified while keeping board-net and BYTE-strap flags false. IC21 remains lower-confidence: the current 32-pin table is explicitly a related-part MSM534001E candidate, not a confirmed MSM534021B pinout; the code separately marks its board-net connections unverified. IC9/IC12 package-level decoder pin functions are known, but each decoder record marks board-net assignments unverified. Their selected output truth table remains open until traced from a legible schematic or confirmed by continuity measurements.

## IC21 Wave ROM 2 identity versus pinout evidence

The CS1x service-manual parts list identifies IC21 as Yamaha part `XS291A00`, device `MSM534021B`, function `ROM 4M (WAVE2)`. The indexed OKI device description identifies the MSM534021B as a 524,288-word × 8-bit Mask ROM (4 Mbit), on a single 5.0 V supply with TTL-compatible I/O. This is consistent with the 512-KiB Wave ROM 2 capacity enforced by the repository's ROM inventory.

The service-manual parts list confirms device identity and 4-Mbit capacity. An OKI Semiconductor indexed OCR record for the exact `MSM534021B` marking describes 524,288-word × 8-bit organization, a single 5.0-V supply and TTL-compatible I/O. This is useful exact-marking evidence for the electrical organization, but the retrieved record does **not** provide a sufficiently legible primary pin-configuration drawing or an unambiguous package top-view for this exact suffix. The existing 32-pin table in `cs1x_ic21_pinout_candidate.hpp` is transcribed from related part MSM534001E and remains tagged `RelatedPartOnly`; do not use its CE/OE/address pin numbers as verified MSM534021B connections. The board-side net trace to IC21 pins, including address-bit order, CE and OE, remains open.

Sources:
- Yamaha CS1x Service Manual, IC parts list / Wave ROM 2 identity: https://medias.audiofanzine.com/files/yamaha-cs1x-service-manual-477994.pdf
- OKI MSM534021B indexed device description: https://www.datasheetarchive.com/?q=0d210

## Board-trace status encoded in C++

The source hierarchy is now explicit in the headers and tests:

| Component | What the repository knows | What is still unverified |
|---|---|---|
| IC20 MX23C3210MC-12 | Exact component-datasheet pinout, 44-pin SOP, Byte Mode address/data functions | DM-board net-to-pin assignments and the physical BYTE strap |
| IC21 MSM534021B | Service-manual part identity/capacity; related MSM534001E 32-pin pinout candidate | Exact MSM534021B package drawing and all DM-board address/data/CE/OE nets |
| IC9 TC74HC139AF-TP1 | Exact decoder part identity and package-level section pin functions | Which section, input/enable nets and output drive either ROM |
| IC12 SN74HC138NSR | Exact decoder part identity and package-level enable/select/output pin functions | Which nets and outputs are used in the DM design |

These boundaries are enforced by compile-time metadata and tests: IC20 exposes separate component-pinout and board-trace flags; IC21 exposes separate exact-target-pinout and board-trace flags; decoder records expose `boardNetAssignmentsVerified`. The board-trace flags remain false. No production SWP00 Wave ROM window is inferred from the current schematic scan.

## What MAME already provides

MAME has a shared `swp00_device` implementation in `src/devices/sound/swp00.cpp`, and a machine driver for the Yamaha MU50 in `src/mame/yamaha/ymmu50.cpp`.

The SWP00 source describes the device as an AWM2 sample-playback section plus an internal MEG effects DSP. Its AWM2 section handles sample-ROM reads/decoding, per-channel volume, envelopes, LFOs and filtering; its output mixer routes dry, reverb, chorus and variation signals. MAME's source also documents that the MEG program is internal and not dumpable, and that its behavior has been reimplemented. Consequently this is a substantial reference implementation, but we must not claim cycle-accurate or CS1x-verified equivalence without comparison captures.

The CS1x service manual identifies the exact same SWP00 part number used by the MU50. This resolves the earlier uncertainty about the CS1x sound-generator ASIC identity. Reuse of the SWP00 implementation is therefore a justified engineering path, not just a guess based on the AWM2 label.

## Why the MAME MU50 machine is not a CS1x driver

The current MAME MU50 driver configures:

- Hitachi H8/3003 CPU at 10 MHz.
- SWP00 device.
- A 4 MiB sample-ROM region populated by two 2 MiB images, `xq057c0.ic18` and `xq058c0.ic19`.
- A 512 KiB CPU ROM region with selectable MU50 firmware revisions.
- MU50-specific GPIO handling, LCD, buttons, analog inputs and MIDI.

The CS1x service manual instead specifies an HD6413002FP16 CPU, a 1 MiB Main ROM, and 4.5 MiB of waveform ROM split as 4 MiB + 512 KiB. It also has a different panel/control surface and CS1x-specific Performance/Layer/arpeggiator behavior. Therefore the MU50 machine configuration, CPU ROM and I/O map cannot simply be relabeled as CS1x.

## What can be reused and what still needs work

### Reusable now

1. MAME's SWP00 device is the primary software reference for the CS1x sound ASIC.
2. The MAME MU50 implementation is a practical baseline for the common 16-part XG/MU50-compatible sound set and for understanding how an H8 host configures SWP00.
3. MU50's known ROM images are candidates for comparison against the CS1x 4 MiB Wave ROM region. Contemporary CS1x reviews describe its GM/XG voices as originating from the MU50.

### Not yet proven

- That the two MU50 Wave ROM dumps concatenate byte-for-byte into the CS1x 4 MiB Wave ROM 1 image.
- The exact byte order, bus wiring and address mapping of both CS1x waveform ROMs as seen by SWP00.
- That the 512 KiB CS1x Wave ROM 2 contains only CS1x Material Voices, or its precise internal sample layout.
- That MAME's SWP00/MEG reimplementation reproduces the CS1x analog output and all effect modes exactly.
- The CS1x CPU firmware contents, memory map, reset/clock configuration and port-level panel scan behavior.

## Recommended implementation route for this project

The target is a native Intel macOS plugin, not necessarily a complete MAME machine. The project now has a strict-size, two-chip physical ROM inventory (`Cs1xWaveRomSet`) for the documented 4 MiB + 512 KiB devices. The service manual also confirms SWP00's 24-bit MA0–MA23 waveform address bus and 8-bit MD0–MD7 waveform data bus. The same SWP00 family is used in the MU50, but the CPU firmware and Wave ROM organization differ. We should:

1. Port or isolate the MAME SWP00 device implementation behind a small standalone audio-core interface, preserving the BSD-3-Clause notice and checking MAME-core dependencies before choosing a port strategy.
2. Implement a CS1x host/control layer that translates our validated Performance/SysEx parameters into the SWP00 register writes and note events.
3. Use the MU50's documented 4 MiB SWP00-region layout as a comparison baseline only; recover the CS1x physical chip-select/address wiring and explicit byte/address transforms from the CS1x DM-board schematic before adapting the per-chip inventory to a verified SWP00 bus map. Reject unknown ROMs by default; do not silently substitute MU50 assets as a full CS1x dump.
4. Use MU50 ROMs first as a clearly labelled XG-only comparison fixture. Then compare ROM identity and sample-map behavior against a legitimate CS1x dump.
5. Validate output against real CS1x recordings before claiming sound fidelity. The full H8 firmware/panel emulation is only necessary if we choose to boot the original machine firmware; it is not mandatory for a native plugin with our own CS1x control layer.

## Sources

- Yamaha CS1x Service Manual (June 1996): https://medias.audiofanzine.com/files/yamaha-cs1x-service-manual-477994.pdf
  - Specifications: Wave ROM 4.5 MB, 32-note polyphony, 16-part Multi, Performance mode.
  - Circuit diagrams and IC parts list: SWP00, CPU, Wave ROM 1/2 and Main ROM identities.
- MAME SWP00 implementation: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp
- MAME MU50 driver and ROM declarations: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu50.cpp
- Sound On Sound CS1x review: https://www.soundonsound.com/reviews/yamaha-cs1x
- Electronic Musician (March 1997) CS1x review archive: https://www.worldradiohistory.com/Archive-All-Music/Electronic-Musician/1997/Electronic-Musician-1997-03.pdf


## Additional processor and board-control finding

The full control-board audit has identified a second processor in the MKS2 keyboard assembly: **HD63B05V0D73P (Yamaha XR951A00)**. The H8/3002 pin table labels RXD1 as "Receive data (Keyboard)", while the block diagram shows the MKS2 keyboard block with its own 8 MHz resonator. The most likely role is a keyboard scanner/serializer; its exact scan and serial protocol must be confirmed against the circuit sheet or firmware trace. The Hitachi HD6305V0 family has integrated 4 KiB mask ROM and 192 bytes RAM, so this is a separate embedded firmware dump target, not a socketed ROM IC.

For the recommended native MIDI plugin this MCU can be bypassed. For a full CS1x boot it must be emulated, and the CS1x-specific 4 KiB mask-ROM contents must be recovered. MAME's AN1x uses the related HD6305V0 as a separate PKS device but declares a different model's 4 KiB image NO_DUMP; do not reuse it as CS1x firmware.

See [CS1X_FULL_HARDWARE_REQUIREMENTS.md](CS1X_FULL_HARDWARE_REQUIREMENTS.md) for the complete board, memory, processor, ROM and implementation-tier inventory.
