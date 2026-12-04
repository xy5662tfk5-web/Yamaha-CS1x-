# CS1x Wave ROM 1: direct MU10 reference match

## Key finding

The CS1x Service Manual parts list identifies Wave ROM 1 (IC20) as:
- Yamaha part number: **XR709A00**
- Mask ROM marking: **MX23C3210MC-12**
- Organization: **32 Mbit (4 MiB)**

A second, independent hardware match is in the Yamaha MU10 Service Manual. Its DM-board parts list identifies:
- **IC11: MX23C3210MC-12 (XR709A00), WAVE ROM**
- The same board contains the SWP00 at IC10.

This resolves the part-identity question: the MU10's IC11 is not merely a same-capacity ROM; its service manual names the exact Yamaha part number and exact mask-ROM marking used for CS1x IC20. The Yamaha QY700 Service Manual independently lists IC32 as MX23C3210MC-12 / XR709A00, 32M WAVE ROM, and its block diagram connects the 32M WAVE ROM to SWP00.

## Public MAME reference candidate

MAME's MU10 driver (src/mame/yamaha/ymmu10.cpp) defines a 4 MiB SWP00 waveform ROM image:
- filename: `xr709a0.ic11`
- size: `0x400000` (4,194,304 bytes)
- CRC32: `4261c0bc`
- SHA-1: `5286b933976f9e3a9ca82523b8d591b616cf9479`

The public MAME ROM catalogue lists `mu10.zip` and includes `xr709a0.ic11` with CRC32 `4261c0bc`. The catalogue indicates that its download controls require JavaScript. The archive listing is evidence that this file is publicly catalogued; this repository has not downloaded or embedded the archive, and the binary has not yet been hash-checked locally.

**Conclusion:** `xr709a0.ic11` is the strongest located reference candidate for CS1x Wave ROM 1. The exact Yamaha part number and physical ROM marking match across the CS1x and MU10 service manuals, with QY700 providing a third hardware cross-check. A raw CS1x IC20 dump is still required to prove byte-for-byte identity and rule out mask revisions or board-specific variants.

## Important 512 KiB file-name trap

The MU10 MAME set also lists `xs289a0.ic07` (CRC32 `6438c5a7`). This is **not** CS1x Wave ROM 2:
- MU10 Service Manual: IC07 is MSM534002C / XS289A00, SYSTEM ROM 4M.
- CS1x Wave ROM 2 is IC21, MSM534021B / XS291A00, ROM 4M (WAVE2).

Do not substitute the similarly sized MU10 system ROM for CS1x Wave ROM 2.

## Wave ROM 2 search status

The required second CS1x chip is:
- Yamaha part number: **XS291A00**
- Mask ROM marking: **MSM534021B**
- Organization: **4 Mbit (512 KiB / 524,288 bytes)**

The public-source searches performed for the exact strings `XS291A00` and `MSM534021B` have not located a verified binary dump or a matching MAME ROM declaration. The QY700 and MU10 matches above establish the Wave ROM 1 reference only; they do not provide a replacement for the separate 512 KiB CS1x Wave ROM 2. Keep IC21 marked as **not dumped / not verified** until an exact chip dump is obtained and its provenance recorded.

## MU50 connection

MAME's MU10 driver describes MU10 as essentially a screen-less MU50 using SWP00 and identical wave ROM content. The MU50 implementation separately maps two 2 MiB mask ROMs into the same 4 MiB SWP00 wave region. This provides an additional reference layout, but the single-ROM MU10 image is the cleaner direct comparison because its Yamaha part number corresponds to CS1x XR709A00.

## Tooling in this repository

Run with your own lawful dumps. The `--reference` argument accepts either the extracted 4 MiB `xr709a0.ic11` image or the complete MAME `mu10.zip` archive. When given the ZIP, the tool opens the unique member whose basename is `xr709a0.ic11` directly (including nested archive paths); it validates the uncompressed member size and streams the bytes without extracting or modifying the archive.

```sh
python3 tools/compare_cs1x_wave1_reference.py \
  --wave1 /path/to/CS1x_IC20_XR709A00.bin \
  --reference /path/to/mu10.zip \
  --wave2 /path/to/CS1x_IC21_XS291A00.bin \
  --json wave-rom-comparison.json
```

Wave ROM 2 can also be checked on its own against the MU10 Wave ROM 1 archive candidate:

```sh
python3 tools/compare_cs1x_wave1_reference.py \
  --wave2 /path/to/CS1x_IC21_XS291A00.bin \
  --reference /path/to/mu10.zip
```

The JSON report records the exact internal ZIP member path in `archive_member`. A missing, duplicated or incorrectly sized `xr709a0.ic11` member is rejected. This only tests whether IC21 is an exact 512 KiB byte-for-byte subimage of the 4 MiB MU10 image; a negative result does not rule out partial reuse, a different source ROM or a mask revision.

The script:
- validates Wave ROM 1 is exactly 4 MiB and Wave ROM 2 is exactly 512 KiB;
- calculates CRC32, SHA-1 and SHA-256;
- checks Wave ROM 1 against the published MAME MU10 hash;
- optionally compares Wave ROM 1 byte-for-byte against a supplied MU10 reference and reports contiguous mismatch ranges;
- optionally searches the entire 4 MiB reference for exact, unaligned occurrences of the 512 KiB Wave ROM 2 image;
- reports all exact matching offsets, or `no-exact-wave2-subimage-found` without claiming that the data is unique;
- never transforms, concatenates or writes over input dumps.

No ROM image is downloaded, redistributed or embedded in the source repository.

## Sources

- Yamaha CS1x Service Manual, parts list (IC20 / XR709A00 / MX23C3210MC-12): https://medias.audiofanzine.com/files/yamaha-cs1x-service-manual-477994.pdf
- Yamaha MU10 Service Manual, page 15, DM-board parts list (IC11 / XR709A00 / MX23C3210MC-12; IC07 / XS289A00 system ROM): https://www.manualslib.com/manual/4663143/Yamaha-Mu10.html?page=15
- MAME MU10 ROM catalogue (lists `mu10.zip`, `xr709a0.ic11`, CRC32 `4261c0bc`): https://www.planetemu.net/en/rom/mame-roms-merged/mu10
- MAME MU10 driver and ROM hash: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu10.cpp
- Yamaha QY700 Service Manual, parts list and block diagram (same XR709A00 / MX23C3210MC-12 32M WAVE ROM): https://medias.audiofanzine.com/files/qy700-service-manual-481770.pdf
- MAME MU50 driver: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu50.cpp
