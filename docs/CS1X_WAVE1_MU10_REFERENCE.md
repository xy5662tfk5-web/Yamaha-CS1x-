# CS1x Wave ROM 1: direct MU10 reference match

## Key finding

The CS1x Service Manual parts list identifies Wave ROM 1 as:
- Yamaha part number: **XR709A00**
- Mask ROM marking: **MX23C3210MC-12**
- Organization: **32 Mbit (4 MiB)**

The Yamaha QY700 Service Manual independently lists the same Yamaha part number XR709A00 and the same MX23C3210MC-12 32-Mbit WAVE ROM. This is corroborating evidence that XR709A00 is a reusable Yamaha waveform-ROM part, not a model-specific label invented for CS1x.

MAME's MU10 driver (src/mame/yamaha/ymmu10.cpp) defines a single 4 MiB SWP00 ROM:
- filename: xr709a0.ic11
- size: 0x400000
- CRC32: 4261c0bc
- SHA-1: 5286b933976f9e3a9ca82523b8d591b616cf9479

The MAME source comment says this image contains the same data as the MU10 ROMs grouped into one ROM. Its basename/part marking corresponds to Yamaha XR709A00, which is the exact Yamaha part number specified for CS1x Wave ROM 1.

**Conclusion:** the MAME MU10 4 MiB ROM is now the primary direct reference candidate for CS1x Wave ROM 1. Because the Yamaha part number and physical ROM organization match, a CS1x Wave ROM 1 dump is expected to hash-identically to this reference unless there are undocumented mask revisions or board-specific variants. The user's candidate file is now confirmed byte-identical to the actual MU50 two-chip Wave ROM region and to the MU10 combined image. It is a high-confidence CS1x IC20 content candidate because the service manual gives IC20 the same XR709A00 marking. A physical CS1x IC20 readback has not yet been compared, so the final CS1x device identity remains unverified.

## MU50 connection

MAME's MU10 driver describes MU10 as essentially a screen-less MU50 using SWP00 and identical wave ROM. The MU50 implementation separately maps two 2 MiB mask ROMs into the same 4 MiB SWP00 wave region. This provides an additional reference layout, but the single-ROM MU10 image is the cleaner direct comparison because its Yamaha part number corresponds to CS1x XR709A00.

## Tooling in this repository

Run with your own lawful dumps:

    python3 tools/compare_cs1x_wave1_reference.py \
      --wave1 /path/to/CS1x_XR709A00.bin \
      --reference /path/to/MAME_MU10_xr709a0.ic11 \
      --wave2 /path/to/CS1x_XS291A00.bin \
      --json wave-rom-comparison.json

To reproduce the MU50 pair comparison from a local MAME MU50 ZIP, create a temporary combined reference in MAME ROM order (do not alter either source member):

    unzip -p mu50.zip xq057c0.ic18 > /tmp/MU50_Wave1.bin
    unzip -p mu50.zip xq058c0.ic19 >> /tmp/MU50_Wave1.bin
    python3 tools/compare_cs1x_wave1_reference.py \\
      --wave1 /path/to/CS1x_XR709A00_candidate.bin \\
      --reference /tmp/MU50_Wave1.bin

The script:
- validates Wave ROM 1 is exactly 4 MiB and Wave ROM 2 is exactly 512 KiB;
- calculates CRC32, SHA-1 and SHA-256;
- checks Wave ROM 1 against the published MAME MU10 hash;
- reports a diagnostic candidate hash after swapping adjacent bytes inside every 16-bit word; when a local MU10 reference is supplied it also compares this candidate byte-for-byte and reports contiguous mismatch ranges;
- keeps the raw-dump comparison separate from the diagnostic transform; a transformed match is only a possible dump byte-order clue and does **not** prove the IC20 BYTE strap, D15/A-1 route, CE/OE wiring or SWP00 address map;
- optionally searches the entire 4 MiB reference for exact, unaligned occurrences of the 512 KiB Wave ROM 2 image;
- reports all exact matching offsets, or `no-exact-wave2-subimage-found` without claiming that the data is unique;
- never transforms, concatenates or writes over input dumps.

No ROM image is downloaded, redistributed or embedded in the source repository.

## Sources

- Yamaha CS1x Service Manual, parts list (XR709A00 / MX23C3210MC-12): https://medias.audiofanzine.com/files/yamaha-cs1x-service-manual-477994.pdf
- Yamaha QY700 Service Manual, parts list (same XR709A00 / MX23C3210MC-12): https://medias.audiofanzine.com/files/qy700-service-manual-481770.pdf
- MAME MU10 driver and ROM hash: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu10.cpp
- MAME MU50 driver and two Wave ROM hashes: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu50.cpp
