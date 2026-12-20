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

The public MAME ROM catalogue lists `mu10.zip` and includes `xr709a0.ic11` with CRC32 `4261c0bc`. The catalogue indicates that its download controls require JavaScript. The archive listing alone is not the binary, but the supplied MU50 ZIP provides an independently verifiable route to the same content, described below.

## Exact MU50 pair match verified from the user-supplied archive

The user supplied `mu50.zip`. The MAME MU50 driver maps the two waveform files into the SWP00 region in this order:

| MU50 archive member | MAME SWP00 offset | Size | CRC32 |
|---|---:|---:|---|
| `xq057c0.ic18` | `0x000000` | 2,097,152 bytes | `d4adbc7e` |
| `xq058c0.ic19` | `0x200000` | 2,097,152 bytes | `7b68f475` |

Concatenating those exact two user-supplied members in the MAME-declared address order produces a 4,194,304-byte image with:

- CRC32: `4261c0bc`
- SHA-1: `5286b933976f9e3a9ca82523b8d591b616cf9479`
- SHA-256: `9756a9371d3c057b6fd7e1d6716c5e31fac9515356d056ab1ce651306a53ace9`

The CRC32 and SHA-1 are an exact match to MAME's published `xr709a0.ic11` reference. This is a direct byte-content verification of the uploaded MU50 pair against the known MU10 image digest, not merely a part-number or capacity comparison.

**CS1x implication:** CS1x IC20 is specified as Yamaha `XR709A00` / Macronix `MX23C3210MC-12`, the same Yamaha ROM part and physical mask-ROM marking used by MU10 IC11. The MU50 pair is therefore a high-confidence reference candidate for the CS1x IC20 content. It is still not a physical read of the user's specific CS1x IC20; a direct board dump and matching hash would close that final provenance gap.

A derived 4 MiB candidate file and a JSON audit were generated from the supplied archive for the user. The source ROM members are not committed to this repository. The new `tools/audit_mu50_wave_rom_pair.py` utility reproduces the member selection, order, individual hashes and combined comparison from a user's own MU50 ZIP.
A second independent index listing (NZBKing's Usenet file catalogue) also names `xr709a0.ic11` as 4,194,304 bytes and `xs289a0.ic07` as 524,288 bytes. This corroborates the two member sizes but is an index listing, not a downloaded or cryptographically verified image; the 512 KiB `xs289a0.ic07` remains the MU10 system ROM, not CS1x Wave ROM 2.

A Component Sense listing describes `GMS963200-B` as a part “also known as MX23C3210MC-12” and lists old-stock date codes. This is only a component-supply/cross-reference lead: the seller does not identify any Yamaha XR709A00 programming or waveform content. A mask ROM cannot be assumed to contain Yamaha data just because its electrical part family is similar, so this listing is not a Wave ROM source and is not a validated donor.

**Conclusion:** `xr709a0.ic11` is the strongest located reference candidate for CS1x Wave ROM 1. The exact Yamaha part number and physical ROM marking match across the CS1x and MU10 service manuals, with QY700 providing a third hardware cross-check. A raw CS1x IC20 dump is still required to prove byte-for-byte identity and rule out mask revisions or board-specific variants.

## MU50 ZIP: do not confuse CPU BIOS alternatives with Wave ROM

The same uploaded MU50 archive contains three 512 KiB images: `xq332e0.bin`, `xr174c0.ic7` and `yamaha_mu50.bin`. MAME places them in the `mu50cpu` region as alternative MU50 firmware/BIOS versions, not in the SWP00 sample region. None is the CS1x IC21 Wave ROM 2.

The separate user-supplied `mulcd.zip` contains a 4 KiB HD44780U character ROM and an SVG LCD artwork/layout file. This is an LCD device archive, not sound waveform data.

The supplied `CS1xEdit.zip` is CS1x-Edit V1.24 software (EXE, DLLs, help, README and FILE_ID). It contains no `.syx`, `.mid`, `.bin` or factory Performance-bank payload. Its help is valuable for editor behavior but is not a factory bank itself.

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



## Wave ROM 2: strongest functional-content lead (PRE12 / new drum samples)

The CS1x service manual identifies IC21 as the separate 512 KiB Wave ROM 2 (XS291A00 / MSM534021B). Independent Yamaha documentation gives a specific 512 KiB sound-content lead:

- The Yamaha Europe **BLUE BOOK**, page 41, says the CS1x has an additional half-megabyte of new drum sounds for Techno, Dance and House, organised as six kits used by Performances 123–128.
- The same page distinguishes these from ordinary XG Drum Voices: the sounds are exposed as pitched/normal Performance voices and can be assigned to Performance Layers or Multi Parts 5–16.
- The Yamaha CS1x Data List, page 14, lists the corresponding **PRE12** Performance-voice bank at Bank Select MSB 63 / LSB 12 with six programs:
  1. Program 1 — TechKt A
  2. Program 2 — ElctrKtA
  3. Program 3 — JnglKt A
  4. Program 4 — HpHpKt A
  5. Program 5 — 8o8Kit A
  6. Program 6 — 9o9Kit A
- The PRE12 drum assignment table maps MIDI notes 13–96 to the six kit-specific sound names and assignments. This is a real voice/key map, not a sample-address map.

**Working hypothesis (high priority, not proven):** IC21 / XS291A00 / MSM534021B stores at least part of the additional 512 KiB sound material, including the six PRE12 drum-kit voices. The physical Wave ROM 2 capacity exactly matches Yamaha's published extra half-megabyte. There is a naming nuance in the period literature: *Electronic Musician* (March 1997) describes the same 4 MiB + 0.5 MiB sample-ROM split as “standard MU50 XG sounds” plus “Material Voices”, while the Yamaha BLUE BOOK specifically describes the extra half-megabyte as new drum sounds for six kits. Those descriptions may refer to different aspects of the additional sound pool; neither explicitly names IC21 as the source of PRE12. Only a physical dump/hash analysis or SWP00 bus trace can prove the chip-to-content binding. Do not mark IC21 as found/dumped or fill sample addresses from this hypothesis.

### PRE12 metadata versus ROM contents

The BLUE BOOK's bundled disks are **not Wave ROM dumps**:
- The Tutorial Disk has `TUTORPFM.MID` with “Bulk Dump ALL” of 128 Tutorial Performances, along with demos, setup and request MIDI files.
- The BLUE X-TRA disk has `CSEXTRA.MID` (Bulk Dump ALL of 128 EXTRA Performances) and `CSUSER.MID` (Bulk Dump ALL of 128 USER Performances).
- These SMF files contain editable Performance/SysEx parameter records and demo material. They can help reconstruct selectors, layers, envelopes and factory performance settings, but they do not provide the raw 512 KiB waveform ROM image.

A separate public search for the disk filenames `CSEXTRA.MID` and `EXTRAPF.MID` did not locate a verified disk-image or raw-waveform archive in the sources checked. The project's existing `TUTORPFM.MID` extraction is a Performance-bank source only.

### Six-kit selector reference

| PRE12 program | Bank MSB | Bank LSB | Yamaha Data List voice name |
|---:|---:|---:|---|
| 1 | 63 | 12 | TechKt A |
| 2 | 63 | 12 | ElctrKtA |
| 3 | 63 | 12 | JnglKt A |
| 4 | 63 | 12 | HpHpKt A |
| 5 | 63 | 12 | 8o8Kit A |
| 6 | 63 | 12 | 9o9Kit A |

The documented drum-key table spans MIDI note numbers 13–96. The table includes percussion identities and per-kit assignments (for example Hi Q, Scratch Push/Pull, Bass Drum, snares, hats and cymbals). It does **not** publish SWP00 sample start addresses, loop points, root-pitch words or ROM offsets.

## Secondary search lead: CS2x Material Voice waveforms (not a direct ROM substitute)

The CS1x sound-ROM description in the March 1997 *Electronic Musician* review separates the pool into 4 MiB of standard MU50 XG sounds and 0.5 MiB of additional “Material Voices”. The second physical CS1x chip is 512 KiB. This size correspondence is consistent with IC21 holding the additional Material Voice waveform data, but the review does not document the physical chip mapping; treat this as a **working hypothesis**, not a proven IC21 content map.

The later Yamaha CS2x is a useful comparison target because its review describes an expanded Performance waveform set that combines most CS1x waveforms with additional content. However, its hardware is not interchangeable with the CS1x:
- CS2x tone generator: TC203C760HF-002 / XS725A00, **SWP30B**, not CS1x SWP00.
- CS2x service-manual parts list identifies two waveform ROMs: IC18 / XV537A00 / KM23C64000G-KF74B5 and IC19 / XV538A00 / KM23C64000G-KF74B6.
- CS2x specifications list 16 MB Wave ROM. Samsung's memory guide describes the KM23C64000G family as 64 Mbit, organized as 8M × 8 / 4M × 16. Two 64-Mbit devices account for 16 MiB total.
- MAME GitHub source searches did not find declarations for the CS2x ROM markings or these Samsung part strings. No verified CS2x raw waveform image was located in the public sources checked.

The CS2x's two 8-MiB ROMs could be a later comparison source for overlapping CS1x Material Voice waveforms if genuine dumps become available. They cannot be loaded as CS1x IC20/IC21 and must not be substituted for either CS1x chip. CS2x MIDI compatibility is also not proof of waveform-byte identity: its Owner's Manual notes that received CS1x Bulk data can sound different depending on wave and other data.

## MU50 connection

MAME's MU10 driver describes MU10 as essentially a screen-less MU50 using SWP00 and identical wave ROM content. The MU50 implementation separately maps two 2 MiB mask ROMs into the same 4 MiB SWP00 wave region. This provides an additional reference layout, but the single-ROM MU10 image is the cleaner direct comparison because its Yamaha part number corresponds to CS1x XR709A00.

## Reproducing the MU50 pair comparison

Run this against a MAME-compatible `mu50.zip`:

```sh
python3 tools/audit_mu50_wave_rom_pair.py /path/to/mu50.zip \
  --write-combined /path/to/xr709a00-wave1-reference.bin \
  --json /path/to/mu50-wave-rom-audit.json
```

The tool checks both 2 MiB members by exact basename and expected size, concatenates them in MAME SWP00 offset order, computes CRC32/SHA-1/SHA-256, and compares the combined image to the published MU10 CRC32 and SHA-1. It never edits the input ZIP. The derived output is a reference candidate, not a claim that the user's physical CS1x chip has already been read.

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
- *Electronic Musician*, March 1997 CS1x review (4 MiB MU50 XG pool + 0.5 MiB Material Voices): https://www.worldradiohistory.com/Archive-All-Music/Electronic-Musician/1997/Electronic-Musician-1997-03.pdf#page=153
- Yamaha MU10 Service Manual, page 15, DM-board parts list (IC11 / XR709A00 / MX23C3210MC-12; IC07 / XS289A00 system ROM): https://www.manualslib.com/manual/4663143/Yamaha-Mu10.html?page=15
- MAME MU10 ROM catalogue (lists `mu10.zip`, `xr709a0.ic11`, CRC32 `4261c0bc`): https://www.planetemu.net/en/rom/mame-roms-merged/mu10
- NZBKing Usenet archive index (lists `xr709a0.ic11` 4,194,304 bytes and `xs289a0.ic07` 524,288 bytes; index metadata only): https://nzbking.com/details%3A65e006e2d3fa714d08ef0aa0/
- Component Sense GMS963200-B cross-reference to MX23C3210MC-12 (component listing only; no Yamaha ROM contents): https://www.componentsense.com/stock/24498/GMS963200-B
- MAME MU10 driver and ROM hash: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu10.cpp
- Yamaha QY700 Service Manual, parts list and block diagram (same XR709A00 / MX23C3210MC-12 32M WAVE ROM): https://medias.audiofanzine.com/files/qy700-service-manual-481770.pdf
- Yamaha CS2x Service Manual, page 49 parts list (IC18/IC19, KM23C64000G; page 3 lists 16 MB Wave ROM): https://www.manualslib.com/manual/3474933/Yamaha-Cs2x.html
- Samsung 1995 MOS Memory/DRAM databook, KM23C64000G family organization and 64-Mbit capacity: https://www.bitsavers.org/components/samsung/_Databooks/1995_Samsung_MOS_Memory_DRAM_1110-4091.pdf
- *Electronic Musician*, March 1997 CS1x review (4 MB MU50 XG plus 0.5 MB Material Voices): https://www.worldradiohistory.com/Archive-All-Music/Electronic-Musician/1997/Electronic-Musician-1997-03.pdf
- Sound On Sound CS2x review (Performance waveforms combine most CS1x waveforms with additional content): https://www.soundonsound.com/reviews/yamaha-cs2x
- CS2x Owner's Manual (CS1x Bulk data compatibility and possible sound differences): https://www.deepsonic.ch/deep/docs_manuals/yamaha_cs2x_manual.pdf
- MAME MU50 driver: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu50.cpp
