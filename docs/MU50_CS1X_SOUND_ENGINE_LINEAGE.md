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

The MU50 Service Manual lists two 16-Mbit ROMs:
- MB8316200 / Yamaha part XQ057B00, 2 MiB.
- MX23C1610PC-12 / Yamaha part XQ058B00, 2 MiB.

MAME's MU50 driver maps these into one 4 MiB `swp00` region:
- `xq057c0.ic18`: offset 0x000000, length 0x200000, CRC32 d4adbc7e, SHA-1 32f653c7644d060f5a6d63a435ae3a7412386d92.
- `xq058c0.ic19`: offset 0x200000, length 0x200000, CRC32 7b68f475, SHA-1 adf68689b4842ec5bc9b0ea1bb99cf66d2dec4de.

This gives us a concrete MU50 reference image of 4 MiB. It does **not** prove that the CS1x 4 MiB Wave ROM 1 is byte-identical to that image. The CS1x uses a different physical chip organization and has an additional 512 KiB Wave ROM. Treat shared wave content as a strong comparison hypothesis, not as a verified dump match.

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
- MAME MU50 driver / ROM region: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu50.cpp
- Electronic Musician, March 1997, “Voice Architecture”: https://www.worldradiohistory.com/Archive-All-Music/Electronic-Musician/1997/Electronic-Musician-1997-03.pdf#page=152
- Yamaha history of AWM2 / SY77: https://usa.yamaha.com/musical-instruments/keyboards/explore/synth-50th/history/chapter003.html
