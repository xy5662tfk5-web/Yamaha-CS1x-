# MAME MU10 as the closest H8/3002 + SWP00 reference

This is a comparison of the CS1x with MAME's Yamaha MU10 implementation. It identifies reusable control-path code and explicitly records the differences that prevent treating MU10 as a drop-in CS1x machine.

## Why MU10 is the best host-side reference

MAME's ymmu10.cpp describes the MU10 as a screen-less MU50 using SWP00 and an identical waveform ROM. Its machine driver instantiates an H8/3002 (H83002) and SWP00 in the same system. This makes it a closer host-CPU reference for the CS1x than the MU50 driver, which uses an H8/3003.

MAME's MU10 ROM declaration includes the 4-MiB image xr709a0.ic11 with:

- CRC32: 4261c0bc
- SHA-1: 5286b933976f9e3a9ca82523b8d591b616cf9479
- Size: 0x400000 bytes

The CS1x service manual identifies Wave ROM 1 as Yamaha XR709A00 / MX23C3210MC-12, also 32 Mbit / 4 MiB. This is the strongest currently identified Wave ROM 1 comparison lead. A genuine physical CS1x read and byte/hash comparison are still required before calling it a verified CS1x dump.

## Direct architectural comparison

| Feature | CS1x (service manual) | MAME MU10 | Reuse judgement |
|---|---|---|---|
| Main CPU | H8/3002 HD6413002FP16 | H8/3002 H83002 | Same CPU family/core |
| Main CPU clock | 16 MHz | 12 MHz | Use CS1x clock, not MU10's |
| Tone generator | SWP00 TC170C120SF-003 | SWP00 | Reuse the portable SWP00 core |
| SWP00 clock | 33.8688 MHz | SWP00 device timing in MAME | Re-check actual CS1x clock from service manual |
| Wave ROM 1 | 4 MiB, XR709A00 | xr709a0.ic11, 4 MiB | Same exact Yamaha part-number family; verify physical dump |
| Wave ROM 2 | 512 KiB, MSM534021B | No corresponding 512-KiB CS1x device in MU10 driver | CS1x-specific missing image/map |
| Main ROM | 8 Mbit = 1 MiB, 272AV*** | 512 KiB, xs289a0.ic07 | Different firmware; never substitute |
| Work RAM | Two 256-Kbit SRAM devices in CS1x block diagram | 32-KiB RAM mapping in MU10 | Different system memory map |
| MIDI SCI | RXD0/TXD0 on CS1x H8 pin table; RXD1 is keyboard receive | MAME MU10 attaches MIDI to SCI1 | Port assignment must be changed for CS1x |
| Keyboard scanner | Separate HD63B05V0D73P on MKS2 | No equivalent physical keyboard assembly in screen-less MU10 driver | Use MKS2 cross-model research; do not transplant absent logic |

## MAME MU10 memory-map baseline

The current MAME MU10 driver declares:

- Main ROM: 0x000000–0x07FFFF (512 KiB).
- SWP00 register window: 0x400000–0x4007FF.
- Work RAM: 0x600000–0x607FFF (32 KiB).
- SWP00 waveform bus: 0x000000–0x3FFFFF mapped to the 4-MiB Wave ROM.
- MU10 ADC data area: 0xC00000–0xFFFFFF.

This is a useful reference for the H8/3002-to-SWP00 register interface and a potential first-chip waveform-window hypothesis. It is **not** the CS1x memory map. The CS1x has a 1-MiB Main ROM, a separate 512-KiB Wave ROM 2, additional keyboard/panel hardware and a different SCI wiring. The second Wave ROM's chip-select/address mapping must be obtained from the CS1x DM circuit diagram and validated against a physical ROM dump.

## Important serial-port difference

The MU10 driver connects MIDI input/output using SCI1 callbacks. The CS1x service-manual H8/3002 pin table explicitly labels:

- RXD0 — Receive data (MIDI IN).
- TXD0 — Transmit data (MIDI OUT).
- RXD1 — Receive data (Keyboard).

That difference is decisive. A transplanted MU10 machine wrapper would route host MIDI to the wrong serial channel for the CS1x and would omit the MKS2 keyboard data stream. The native plugin can avoid MCU/SCI emulation by consuming host MIDI directly, but any machine-boot port needs the correct CS1x wiring.

## MU50 and AN1x are secondary references

- MU50 is useful for SWP00 DSP and display/control examples, but MAME configures an H8/3003 at 10 MHz and its Main ROM/Wave ROM package is not the CS1x set.
- AN1x uses H8/3002 at 16 MHz and a separate HD6305V0 keyboard/panel-side processor, which is a useful peripheral-architecture analogue. Its sound generator is not SWP00, and its MCU variant/firmware is not CS1x.

## Implementation recommendation

1. Keep the current SWP00 core as the audio backend.
2. Use MU10's H8/3002 register-map and SCI code as a *reference*, but build a CS1x-specific host adapter with 16 MHz clock, CS1x memory layout and RXD0/TXD0 MIDI wiring.
3. Keep the SWP00 Wave ROM bus as two independent physical chips. Wave ROM 1's 4-MiB window is a leading candidate for the MU10 mapping; Wave ROM 2's 512-KiB chip-select and address transform remain unresolved.
4. For the plugin, connect host MIDI directly to the CS1x Performance/Multi event layer. Do not implement the H8 or MKS2 MCU unless full firmware boot is later selected.
5. Do not call MU10's 512-KiB Main ROM or MU50's ROMs CS1x firmware.

## Sources

- MAME MU10 driver, H8/3002, memory map, SCI1 routing and Wave ROM hashes: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu10.cpp
- MAME MU50 driver, H8/3003 and different ROM layout: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu50.cpp
- Yamaha CS1x Service Manual (1996), H8/3002 and SWP00 pins/clock, Wave ROM IC20/IC21 and Main ROM: https://medias.audiofanzine.com/files/yamaha-cs1x-service-manual-477994.pdf


## New MDK.CAB / MAME 0.289 cross-check (2026-12-15)

MDK.CAB is a MAME ROM catalogue, not a CS1x firmware archive. Its MU10 entry exposes the MAME declaration for:
- Main CPU ROM `xs289a0.ic07`, 512 KiB, CRC32 `6438c5a7`, SHA-1 `4c2bb0c53a756d64cf6315b85642cab3b86e39fc`; MAME labels it Ver0.05 (94-Nov-24) and loads it with `ROM_LOAD16_WORD_SWAP`.
- SWP00 Wave ROM `xr709a0.ic11`, 4 MiB, CRC32 `4261c0bc`, SHA-1 `5286b933976f9e3a9ca82523b8d591b616cf9479`. The MAME comment states this groups the separate MU10 ROM data into one image.

The MU10 MAME address map is confirmed in source: Main ROM `0x000000–0x07FFFF`, SWP00 registers `0x400000–0x4007FF`, 32-KiB work RAM `0x600000–0x607FFF`; the SWP00-local wave region is `0x000000–0x3FFFFF`. This remains a MU10 reference only, not a CS1x map.

QS300 adds a second host comparison: its MAME source configures H8/3002 at 16 MHz, another H8/3002 for panel/control, one SWP00 and external MIDI on SCI0. Its two SWP00 ROMs are the same MU50 pair by CRC/SHA-1. This corroborates the H8/3002 + 16-MHz + SWP00 combination and SCI0 MIDI precedent, but QS300's dual-CPU/memory layout must not be copied into CS1x.

See [MDK_CAB_MAME_YAMAHA_ROM_INDEX.md](MDK_CAB_MAME_YAMAHA_ROM_INDEX.md) for full ROM hashes, MU50 BIOS revisions, source links and non-transfer boundaries.
