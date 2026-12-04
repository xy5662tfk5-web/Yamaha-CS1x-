# Uploaded CS1x / MU50 archive review and architecture fact-check

## Scope

This review is based on the three user-supplied archives `mulcd.zip`, `mu50.zip` and `CS1xEdit.zip`. The archives themselves are not committed to this repository. Their individual hashes and classifications are recorded in the generated `cs1x_uploaded_archives_audit.json` report delivered to the user.

## 1. Archive inventory

### `mulcd.zip`

| Member | Size | Classification |
|---|---:|---|
| `hd44780u_b04.bin` | 4,096 bytes | HD44780U LCD controller character ROM |
| `mulcd.svg` | 525,261 bytes | MAME LCD artwork/layout vector (the SVG metadata refers to a MU100 layout asset) |

This is an LCD device archive, not an AWM2 waveform archive. It contains no CS1x Wave ROM image.

### `mu50.zip`

| Member | Size | MAME role |
|---|---:|---|
| `xq057c0.ic18` | 2,097,152 bytes | SWP00 waveform ROM, offset `0x000000` |
| `xq058c0.ic19` | 2,097,152 bytes | SWP00 waveform ROM, offset `0x200000` |
| `xq332e0.bin` | 524,288 bytes | MU50 CPU/firmware BIOS alternative |
| `xr174c0.ic7` | 524,288 bytes | MU50 CPU/firmware BIOS alternative |
| `yamaha_mu50.bin` | 524,288 bytes | MU50 CPU/firmware BIOS alternative |

MAME places the two 2 MiB files in the 4 MiB `swp00` waveform region and places the three 512 KiB files in the `mu50cpu` region as alternative BIOS images. Those three 512 KiB files are **not** waveform ROM and must not be used as CS1x Wave ROM 2.

### `CS1xEdit.zip`

The archive contains CS1x-Edit V1.24: `Cs1xedit.exe`, two DLLs, `CS1XEDIT.HLP`, `README.TXT` and `FILE_ID.DIZ`. It does not contain any `.syx`, `.mid`, raw ROM or factory preset-bank data file.

The included help states that the editor can load/save:
- User Performances 1–128;
- the Current Performance;
- Utility data;
in `.syx` or Standard MIDI File `.mid` formats.

The Bank Compiler can hold at most 128 Performances. Its New Bank initially copies the User Bank (unless disabled in settings), and “Close and Take” copies the resulting bank into the User Bank in the Control Panel. Thus this editor ZIP documents useful editor behavior, but is not itself a source of factory preset files.

## 2. Exact Wave ROM 1 reference recovered from the supplied MU50 archive

The two waveform members were concatenated in the MAME-declared SWP00 order:

1. `xq057c0.ic18` at `0x000000`;
2. `xq058c0.ic19` at `0x200000`.

The resulting 4,194,304-byte image has:

| Digest | Result |
|---|---|
| CRC32 | `4261c0bc` |
| SHA-1 | `5286b933976f9e3a9ca82523b8d591b616cf9479` |
| SHA-256 | `9756a9371d3c057b6fd7e1d6716c5e31fac9515356d056ab1ce651306a53ace9` |

CRC32 and SHA-1 exactly match MAME's MU10 waveform image `xr709a0.ic11`. The Yamaha MU10 service-manual parts list identifies IC11 as `MX23C3210MC-12 / XR709A00 / WAVE ROM`; the CS1x service-manual parts list identifies IC20 with the same exact Yamaha part number and physical mask-ROM marking. The Yamaha QY700 parts list is a further hardware cross-check for the same waveform-ROM part.

This makes the uploaded MU50 pair a **high-confidence reference candidate for CS1x IC20**. It is not a physical dump from the user's own CS1x. The final board-specific identity check is to read that CS1x IC20 and compare the bytes or hashes directly.

The derived reference file supplied with this review is `CS1x_WaveROM1_XR709A00_reference_candidate.bin`. Its provenance is the user-supplied `mu50.zip`, not a new physical CS1x read. The audit is reproducible with:

```sh
python3 tools/audit_mu50_wave_rom_pair.py /path/to/mu50.zip \
  --write-combined /path/to/xr709a00-wave1-reference.bin \
  --json /path/to/mu50-wave-rom-audit.json
```

The tool checks exact member names and sizes, the order, per-member hashes and the combined MAME MU10 CRC32/SHA-1. It never modifies the input ZIP.

## 3. Wave ROM 2 remains missing

CS1x Wave ROM 2 is IC21: `XS291A00 / MSM534021B`, 4 Mbit / 512 KiB. None of the three supplied ZIPs contains a confirmed image for this chip.

The three 512 KiB MU50 files are CPU/firmware alternatives, not SWP00 waveform images. The 4 KiB file in `mulcd.zip` is an LCD character ROM. Neither is a substitute for IC21.

The Yamaha BLUE BOOK describes an additional 0.5 MiB of new CS1x drum sounds (six kits associated with Performances 123–128), and the CS1x Data List exposes the corresponding PRE12 voice bank. This is a useful functional-content lead for IC21, but neither source assigns individual sample addresses or proves that every PRE12 waveform byte resides in that physical chip. Keep the physical IC21 content map unfilled until an actual dump or bus trace is available.

## 4. Check of Google's three architecture claims

### Claim 1: four Performance Layers on one MIDI channel

**Substantially correct, but incomplete.**

The CS1x Owner's Manual states that a Performance can combine up to four AWM2 Layers, with independent key/velocity ranges. The Yamaha BLUE BOOK specifies that Layers 1–4 form the Performance on MIDI channel 1 (normally controlled from that single channel). However, Performance Mode is not only a one-channel mode: Parts 5–16 can run alongside the Performance on MIDI channels 5–16. The BLUE BOOK describes up to 13 simultaneous Parts in this mode: one four-layer Performance plus 12 Multi Parts.

### Claim 2: six real-time knobs and Scene 1/2 morphing

**Correct in principle; exact mapping and controller behavior matter.**

The six Sound Control Knobs and their factory MIDI Control Change assignments are:
1. Knob 1 — Attack, CC 73;
2. Knob 2 — Release, CC 72;
3. Knob 3 — Assign 1/Data, CC 17;
4. Knob 4 — Cutoff/Brightness, CC 74;
5. Knob 5 — Resonance/Harmonic Contents, CC 71;
6. Knob 6 — Assign 2, CC 18.

The two Scene memories store snapshots of all six knob positions for each Performance. With both Scene switches activated, the CS1x continuously interpolates between the Scene 1 and Scene 2 positions. The controller's minimum position corresponds to Scene 1 and maximum to Scene 2. The factory default uses the Modulation Wheel; a Foot Controller can be selected instead.

A state nuance matters for an emulator: the BLUE BOOK says the Scene switch ON/OFF state itself cannot be stored in a Performance. A sequencer can enable both scenes with the documented SysEx `F0 43 10 4B 50 00 17 03 F7`; values 00, 01, 02 in the last data byte switch both off, Scene 1 only or Scene 2 only. So Scene enable state must be represented separately from the two stored knob snapshots.

This is not a generic arbitrary per-parameter automation matrix: Assign 1 and Assign 2 have their own assignable parameter/sensitivity behavior, with Assign 2 supporting up to four target parameters. The six knob values should behave as offsets over the underlying Layer/Performance parameters, rather than replacing every Layer's envelope/filter values with one global absolute value.

### Claim 3: factory Performance bank lives in OS ROM and is easy to download as a SysEx bank

**Partly supported, but the storage and transfer explanation is overstated.**

The CS1x Owner's Manual confirms 128 preprogrammed Preset Performances and 128 User Performances; edited Performances are stored into the User Bank. The Yamaha BLUE BOOK's “Sound Organisation” section makes the storage distinction explicit: the PRESET bank is ROM, while the USER bank is RAM. It also describes the EXTRA bank as an additional file-based bank that can be loaded from disk.

The official CS1x Data List's native bulk-dump types list System Data, User Performance Common Data, User Performance Layer Data and Current Performance Data. The Preset Performance Bank is not among the listed native dump types. Therefore it is not accurate to say that a normal CS1x “Bulk Dump ALL” simply exports the read-only factory Preset Bank. The manuals establish that the Preset bank is ROM, but they do not identify which physical ROM chip stores it; in particular, they do not prove that IC15 alone contains the Performance bank.

There is, however, an important file-based route: the Yamaha CS2x SILVER BOOK's Tool Disk file list explicitly lists `CS1xFact/CSPreset.MID` as “128 Preset Performances from the CS1x”. The same directory also lists `CSUser.MID` (“128 User Performances”) and `CSExtra.MID` (“128 Extra Performances”). The SILVER BOOK says the CS1x factory Performance banks are available on the supplied Tool Disk as a MIDI file and describes transferring them to the CS2x USER 1 Bank via a dump.

Do not confuse that Tool Disk with the two disks accompanying the CS1x BLUE BOOK:
- The **Tutorial Disk** contains `TUTORPFM.MID` (128 Tutorial Performances as “Bulk Dump All”) and tutorial/demo/setup MIDI files.
- The **BLUE X-TRA** disk contains `CSEXTRA.MID` (128 EXTRA Performances as “Bulk Dump ALL”) and `CSUSER.MID` (128 USER Performances as “Bulk Dump ALL”). The BLUE BOOK describes this as the User Bank Performances (Factory) and the additional EXTRA bank; it is not the 128-entry Preset ROM bank.
- Yamaha's PD-service catalogue separately lists `PDD-CS1x-01 “Blue is Beautiful”` as 128 Performances plus six demos in Standard MIDI File format. The listing calls this the “Blue is Beautiful” sound disk; it does not identify this set as the factory PRESET bank.

So a factory 128-Preset MIDI file is documented as part of the CS2x Silver Book Tool Disk, and separate routes to CS1x Tutorial/User/Extra Performance data are documented on the BLUE BOOK disks and Yamaha PD-service. None of these MIDI files is present in the user's three supplied ZIPs: `CS1xEdit.zip` contains the editor, not the Tool Disk payload. The cited sources do not explicitly identify IC15 as the physical storage chip for the Preset Bank. The correct conclusion is “the Preset bank is in ROM”; the further claim that IC15 alone contains all 128 Performance records remains unproven.

## 5. Emulator implications

1. The supplied MU50 two-ROM waveform pair can now serve as a byte-verified 4 MiB Wave ROM 1 reference for the CS1x IC20 path.
2. Keep Wave ROM 2 (IC21 / XS291A00) as a separate unresolved 512 KiB image. Do not substitute MU50 BIOS images or the MU10 system ROM.
3. Implement the four-layer Performance engine plus the additional Multi Parts 5–16; do not reduce CS1x Performance Mode to a simple four-voice XG preset switch.
4. Implement knob offsets, six-knob Scene snapshots, modulation-wheel Scene morph (and configurable Foot Controller control), and Assign 1/Assign 2 behavior.
5. Obtain and parse Yamaha's `CSPreset.MID` Tool Disk file if it can be recovered. It provides the most promising documented route to the 128 factory Performance records without mislabelling a Current Performance SysEx capture as a whole factory bank.

## Sources

- Yamaha CS1x BLUE BOOK, introduction and “Sound Organisation” / Appendix file lists (Tutorial Disk, BLUE X-TRA, `TUTORPFM.MID`, `CSEXTRA.MID`, `CSUSER.MID`): https://medias.audiofanzine.com/files/blue-e-pdf-481500.pdf
- Yamaha PD-Service software catalogue (CS1x PDD-CS1x-01, “Blue is Beautiful” 128 Performances + 6 demos as SMF; CS2x Silver Book + Tool/Setup files): https://chrisarndt.de/files/yamaha/Yamaha%20PD-Software%20INFO.pdf

- MAME MU50 driver: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu50.cpp (SWP00 file order and separate CPU BIOS region)
- MAME MU10 driver: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu10.cpp (reference `xr709a0.ic11` digest)
- Yamaha CS1x Service Manual: https://medias.audiofanzine.com/files/yamaha-cs1x-service-manual-477994.pdf
- Yamaha MU10 Service Manual, page 15: https://www.manualslib.com/manual/4663143/Yamaha-Mu10.html?page=15
- Yamaha QY700 Service Manual: https://medias.audiofanzine.com/files/qy700-service-manual-481770.pdf
- Yamaha CS1x Owner's Manual: https://data.yamaha.com/files/download/other_assets/6/333546/CS1xE1.pdf
- Yamaha CS1x Data List: https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf (especially pp. 18–21, native bulk-dump and request message types)
- Yamaha CS1x BLUE BOOK: https://medias.audiofanzine.com/files/blue-e-pdf-481500.pdf (Performance Layers/Parts 5–16, scenes, controller behavior and supplementary sounds)
- Yamaha CS2x SILVER BOOK: https://www.vintagesynth.com/sites/default/files/2017-05/cs2xsbe.pdf (factory CS1x Performance Bank Tool Disk statement and Tool Disk file list)
- Electronic Musician, March 1997 CS1x review: https://www.worldradiohistory.com/Archive-All-Music/Electronic-Musician/1997/Electronic-Musician-1997-03.pdf (4 MiB standard MU50 XG sounds plus 0.5 MiB additional Material Voices)

## 5. Additional user uploads: `csuser.zip` and `allpatch.zip` (2026-12-04)

### `csuser.zip` / `CSUSER.MID`

The upload contains a single Standard MIDI File, Format 0, one track, PPQN 384. It contains 896 CS1x SysEx events in 128 consecutive seven-event slot groups. Slot names/order agree with the Yamaha User Performance List, and the BLUE X-TRA disk index identifies `CSUSER.MID` as the User Bank "Bulk Dump ALL" file.

The observed packet-shape split is important:

- **103 slots** have the standard seven-packet shape `2E, 17, 09, 29, 29, 29, 29`.
- **25 slots** (1-based: 4, 6, 8, 10, 12, 36, 38, 39, 40, 41, 42, 43, 45, 47, 71, 73, 75, 77, 79, 107, 108, 109, 110, 112, 114) have `2E, 09, 09, 29, 29, 29, 29`. Their two `09` packets are identical in bytes and address, while the expected `17` Common block is absent. They are incomplete/anomalous fixtures, not complete decoded Performances.
- All 896 packet sizes agree with the declared Byte Count, but only 7 source checksum values pass the Yamaha checksum equation. A separately generated candidate recalculates only the checksum byte; all 896 checks then pass. This arithmetic repair does not resolve the 25 packet-shape anomalies and has not been verified by loading it into a physical CS1x.

Provenance hashes:
- `csuser.zip` SHA-256: `6495fdf69ac6d0520055c306dacf9a695bba406273385a106be6a44dd7b5ab74`
- Original `CSUSER.MID` SHA-256: `b8a7c2c690566f6d877e416a9b473534434b662d3bbd60d54246df67292361c7`
- Checksum candidate `CSUSER_checksum_candidate.mid` SHA-256: `b05522ed7ea2bada8eb3dd04bc556e4f42b89998d0a67009a0c72cbb62e11782`

### `allpatch.zip`

The archive has 51 separate Current Performance dumps; each has seven CS1x SysEx packets and all 357 source checksums pass. Two files (`CHURCH.SYX`, `GREMLINS.SYX`) have a non-SysEx wrapper before the first `F0`; the cleaned copies remove only that prefix, preserving all packet bytes. The set contains Performance parameters and voice/layer selectors, not Wave ROM content.

- `allpatch.zip` SHA-256: `8d32deb9053ceb4f5db8f69fc7b2dfb9ff30503ef616122f90ccd91d1e84d183`

### Reproducibility in the repository

`tools/extract_cs1x_sysex_from_smf.py` parses Standard MIDI File track events, emits concatenated SysEx without changing packets by default, and records source ticks/track numbers in its JSON manifest. Its seven-packet classifier reports the 103 standard-shape groups separately from the 25 anomalous groups. Checksum rewriting is an explicit opt-in and changes no packet byte except the checksum field.

The user-uploaded ZIPs and binary captures are not committed to the repository. The analysis bundle is delivered separately; its included source uploads, extracted groups, inventories and checksum candidate are all kept distinguishable.

