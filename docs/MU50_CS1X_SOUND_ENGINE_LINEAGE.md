# Yamaha CS1x / MU50 sound-engine relationship

## What is confirmed

The CS1x is best described as a performance-oriented keyboard descendant of the MU50 XG tone-generator design, not as a direct continuation of the old analog CS-series. A March 1997 Electronic Musician review explicitly describes the CS1x sound engine as a descendant of the MU50 tone generator. The CS1x uses the same Yamaha SWP00 device family as the MU50: TC170C120SF, Yamaha part XQ036A00. The CS1x parts list specifies TC170C120SF-003, while the MU50 service manual lists TC170C120SF.

Both service manuals identify an H8-family host CPU and a separate SWP00 tone generator. The exact host CPU is not identical:
- CS1x: Hitachi HD6413002FP16 (H8/3002).
- MU50: Hitachi HD6413003TF12 (H8/3003).

That difference matters: the SWP00 sample playback/DSP core is a strong code-reuse candidate, but the CPU-side firmware, control protocol and board glue must not be assumed byte-identical.

## Wave ROM comparison

The CS1x Service Manual specifies AWM2 Wave ROM 4.5 MB and identifies:
- Wave ROM 1: MX23C3210MC-12, 32 Mbit = 4 MiB, Yamaha part XR709A00.
- Wave ROM 2: MSM534021B, 4 Mbit = 512 KiB, Yamaha part XS291A00.

The strongest reference for CS1x Wave ROM 1 is now **Yamaha MU10**, not MU50:
- The MAME MU10 source defines xr709a0.ic11 as a single 4 MiB SWP00-region ROM.
- MAME gives this image CRC32 4261c0bc, SHA-1 5286b933976f9e3a9ca82523b8d591b616cf9479.
- The CS1x service parts list assigns exactly the same Yamaha part number XR709A00 and the same 32-Mbit MX23C3210MC-12 physical ROM.
- The QY700 service manual independently lists XR709A00 / MX23C3210MC-12 as its WAVE ROM.
- MAME's MU10 driver comment says the model is essentially a screen-less MU50 with the same SWP00 and identical wave ROM, and that the 4 MiB MU10 image groups the separate MU10 ROM data.

This same Yamaha part number / chip organization is strong evidence that the MU10 reference image is the intended direct match for the CS1x 4 MiB Wave ROM 1. It is still marked as a **reference candidate**, not a verified dump match, until a physical CS1x dump is hashed or compared byte-for-byte. Undocumented mask revisions or regional variants should be ruled out by that comparison.

The MU50 Service Manual lists two 16-Mbit ROMs:
- MB8316200 / Yamaha part XQ057B00, 2 MiB.
- MX23C1610PC-12 / Yamaha part XQ058B00, 2 MiB.

MAME maps these into one 4 MiB swp00 region, at offsets 0x000000 and 0x200000. This is a useful secondary comparison/layout reference, but MU10's single XR709A00 image is the cleaner part-number match for CS1x Wave ROM 1.

CS1x Wave ROM 2 remains a separate 512 KiB chip (XS291A00 / MSM534021B). No matching MAME reference hash has been identified for that chip yet.

## Independent board-level cross-check: Yamaha QY700

The QY700 Service Manual provides a second hardware example of the same waveform ROM part:
- QY700 IC30: TC170C120SF-003 / Yamaha XQ036A00, SWP00.
- QY700 IC32: MX23C3210MC-12 / Yamaha XR709A00, 32 Mbit (32M WAVE ROM).
- The QY700 block diagram shows the SWP00 connected to the WAVE ROM and a separate 1-Mbit DRAM.
- The QY700 parts list identifies a single 32-Mbit WAVE ROM, not the CS1x's additional 4-Mbit Wave ROM 2.

This confirms that XR709A00 / MX23C3210MC-12 is used as a 4-MiB waveform ROM on another Yamaha SWP00 board. It strengthens the physical identity case for CS1x Wave ROM 1 and makes the QY700 DM schematic a useful comparison when studying the single-chip 4-MiB SWP00 memory connection.

It does **not** establish the CS1x-specific chip-select map: CS1x has an additional XS291A00 / MSM534021B 512-KiB ROM that is not listed in the QY700 parts list. Do not copy a QY700 window or assume that Wave ROM 2 follows Wave ROM 1 contiguously until the CS1x DM schematic confirms it.

## Relationship to the earlier SY family

Yamaha's historical material identifies the SY77 (1989) as the debut platform for AWM2 together with AFM. That is the technology lineage of the AWM2 concept. It does not establish that the CS1x shares the SY77 board, sample ROM image, voice format or CPU firmware. For the CS1x emulator, the MU50/SWP00 branch is the nearer implementation reference; SY77 is a historical/algorithmic ancestor of AWM2 rather than a drop-in ROM source.

## SWP00 waveform interface

The CS1x Service Manual pin table identifies:
- MA0–MA23: 24-bit Wave Memory Address Bus.
- MD0–MD7: 8-bit Wave Memory Data Bus.

The ROM interface therefore belongs directly to the SWP00 waveform path. The existing `Cs1xWaveRomSet` records the bus widths but intentionally does not yet assign chip-select windows or concatenate the 4 MiB and 512 KiB images. The detailed circuit diagram must be used to recover the CS1x-specific chip-select/address mapping before any address translation is committed.

## Practical emulator consequence

1. Reuse the portable SWP00 core as the primary playback engine.
2. Use MAME's MU50 4 MiB ROM region only as a legally obtained comparison/reference image; do not silently treat it as the CS1x ROM.
3. Compare the CS1x Wave ROM 1 dump byte-for-byte, checking straight and documented transforms only after preserving raw originals.
4. Identify unique/additional waveform content in the 512 KiB Wave ROM 2.
5. Recover exact AWM2 sample records, start/loop/end positions and key/velocity multisample splits.
6. Implement the CS1x-specific bus map and Performance/Layer-to-SWP00 translation separately from the MU50 control firmware.

## Sources

- Yamaha CS1x Service Manual (June 1996): https://medias.audiofanzine.com/files/yamaha-cs1x-service-manual-477994.pdf
- Yamaha MU50 Service Manual: https://dosdays.co.uk/media/yamaha/yamaha_mu50_sm.pdf
- MAME MU10 driver / direct XR709A00 ROM reference: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu10.cpp
- MAME MU50 driver / secondary 4 MiB SWP00 region: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu50.cpp
- Yamaha QY700 Service Manual, same XR709A00 Wave ROM: https://medias.audiofanzine.com/files/qy700-service-manual-481770.pdf
- Electronic Musician, March 1997, “Voice Architecture”: https://www.worldradiohistory.com/Archive-All-Music/Electronic-Musician/1997/Electronic-Musician-1997-03.pdf#page=152
- Yamaha history of AWM2 / SY77: https://usa.yamaha.com/musical-instruments/keyboards/explore/synth-50th/history/chapter003.html


## Additional H8/3002 host comparator: Yamaha QS300

MAME's QS300 source provides a second Yamaha H8/3002 + SWP00 reference:
- The main H8/3002 is configured at 16 MHz, matching the CS1x CPU clock.
- A second H8/3002 handles panel/control and communicates through latches; the CS1x instead has its own MKS2 keyboard/panel architecture.
- External MIDI input/output use SCI0 in the MAME QS300 driver, which is consistent with the CS1x service-manual pin labels RXD0/TXD0 for MIDI and RXD1 for keyboard input.
- QS300's SWP00 region uses the same two 2-MiB images as MU50 (CRC/SHA-1 exact match). MAME comments that they are identical to MU50 ROMs.

This makes QS300 a useful second reference for H8/3002 at 16 MHz, SCI0 MIDI routing and SWP00 coexistence. It is not a CS1x firmware or memory-map donor: QS300 has two H8 CPUs, a 2-MiB main-program region, a 512-KiB sub-CPU ROM and different RAM/I/O mapping. See [MDK_CAB_MAME_YAMAHA_ROM_INDEX.md](MDK_CAB_MAME_YAMAHA_ROM_INDEX.md).
