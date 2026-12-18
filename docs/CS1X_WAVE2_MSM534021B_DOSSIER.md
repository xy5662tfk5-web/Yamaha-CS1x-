# CS1x Wave ROM 2 — OKI MSM534021B / XS291A00

## Board identity

The Yamaha CS1x Service Manual parts list identifies IC21 as:

| Field | Service-manual identity |
|---|---|
| Board reference | IC21 |
| Yamaha part number | XS291A00 |
| Mask ROM marking | OKI MSM534021B |
| Description | ROM 4M (WAVE2) |
| Capacity | 4 Mbit = 524,288 bytes = 512 KiB |

Service-manual evidence: the parts-list table places IC21 next to IC20 XR709A00 and explicitly labels it `ROM 4M (WAVE2)`. The board BOM quantity is one device. See Yamaha CS1x Service Manual, parts-list page: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=60

## Device-level organization from the OKI datasheet record

The available OKI MSM534021B datasheet record describes the device as a high-speed silicon-gate CMOS mask ROM with **524,288 words × 8 bits**. It operates from a single **5.0 V** supply and is **TTL-compatible**.

That organization confirms the 512-KiB physical capacity and an 8-bit output width. It implies 19 logical address inputs (2^19 words) and eight data outputs, but the exact package/pin count, pin numbers, CE/OE pins and access-time suffix have not yet been established from a full primary datasheet drawing for the exact MSM534021B package.

Datasheet record: https://www.datasheetarchive.com/?q=msm534021b288-wordb724240

## Relationship to the SWP00 interface

The CS1x Service Manual separately identifies IC18 as SWP00 TC170C120SF-003. Its pin-assignment table describes a 24-bit Wave Memory Address Bus (MA0–MA23) and an 8-bit Wave Memory Data Bus (MD0–MD7). IC21's 8-bit data organization is consistent with this width at the logical level.

This is not enough to define the physical mapping. The following remain open:

1. Which SWP00 MA outputs reach IC21 A0–A18, and whether any address line is inverted, swapped or multiplexed.
2. Which decoder output or logic path selects IC21 CE; the polarity and path for OE.
3. Whether IC21 is connected to the full MD0–MD7 bus or to a lane selected by board logic.
4. The exact IC21 package drawing, pin numbers, access time and fitted physical top marking.
5. Its placement in SWP00's 24-bit logical address space and any relationship to the IC20 address window.

Do not infer a chip-select base from its capacity or from the MU10 map. MU10's MAME driver declares a single 4-MiB Wave ROM 1 image and does not provide the CS1x-only IC21 512-KiB device. MU50/QS300's pair of 2-MiB devices also totals 4 MiB and is the same 4-MiB reference region, not an IC21 dump.

## 2026-12-17 package research refinement

The exact-marking search result for MSM534021B supports its 524,288×8 organization, single 5.0-V supply and TTL-compatible I/O, but the retrieved record does not expose a verified physical package/pin drawing for the exact suffix.

A related OKI MSM534031E datasheet is available. It specifies 32-pin DIP/SOP and 32-pin TSOP-I options and contains a 32-pin DIP/SOP pin configuration whose terminal names/numbers match the IC21 symbol in the CS1x DM schematic. This is **not** the same device: MSM534031E is a 3.0/3.3-V variant. The OKI 1999 product table separately lists MSM534001E as a 5-V 512K×8 part in the same 32-pin package family, but that is also not the target MSM534021B marking. Neither related part can be substituted for an exact MSM534021B package drawing.

The comparison narrows the likely OKI 512K×8 family geometry, but it does not prove the physical IC21 package or pin-1 orientation on the CS1x DM board. The Yamaha schematic's 32 numbered terminals remain schematic evidence, not a board photograph. A separate evidence ledger now records this distinction in [CS1x IC21 package evidence](CS1X_IC21_PACKAGE_EVIDENCE.md).

Sources:
- Exact-marking MSM534021B organization OCR search: https://www.datasheetarchive.com/?q=MSM534021B
- OKI MSM534031E 32-pin package and pinout datasheet: https://pdf.dzsc.com/MSM/MSM534031E_1249062.pdf
- OKI 1999 4-Mbit mask-ROM package table: https://en.wikichip.org/w/images/3/3e/OKI_Datasheet_%28July%2C_1999%29.pdf#page=66

## Current evidence state

| Question | Current state |
|---|---|
| IC21 identity and capacity | Confirmed by CS1x service parts list |
| Logical organization | 524,288 × 8, 5 V, TTL-compatible per OKI datasheet record |
| Physical package/pinout | Not verified from exact-device package drawing |
| Board CE/OE/address wiring | Open; requires schematic endpoint trace or board continuity |
| IC21 raw dump | Not obtained |
| CRC32/SHA-1/SHA-256 | Unknown |
| AWM2 sample descriptors referencing IC21 | Unknown |

## Wave ROM 2 dump audit

Use the existing audit tool with a lawfully obtained 512-KiB physical dump:

```sh
python3 tools/compare_cs1x_wave1_reference.py --wave2 /path/to/CS1x_IC21_MSM534021B.bin --json wave2-audit.json
```

The tool checks exact capacity, CRC32/SHA-1/SHA-256, byte histogram, Shannon entropy, the most-common byte values and a uniform-fill warning. An all-`0xFF` or all-`0x00` file is reported as a suspected placeholder rather than accepted as a verified ROM. A non-uniform distribution does not prove authenticity.

With a local MU10 Wave ROM 1 reference, optionally search for an exact unaligned 512-KiB occurrence inside its 4-MiB data:

```sh
python3 tools/compare_cs1x_wave1_reference.py --wave2 /path/to/CS1x_IC21_MSM534021B.bin --reference /path/to/MU10_xr709a0.ic11
```

No exact subimage match would not prove the two chips contain unrelated material: byte transforms, partial reuse, mask revisions or other reference images remain possible.

## Production implementation rule

Do not load an all-`0xFF` placeholder as IC21 content. Do not concatenate IC20 and IC21 or assign a SWP00 base address before the DM sheet/board wiring is traced. Preserve the raw 512-KiB dump and record the physical chip marking, board revision, read method and hashes. Only after the IC21 image is verified and its bus window is grounded should AWM2 descriptors be mapped to this chip.

No IC21 ROM bytes are included in this repository.
## Exact-part datasheet evidence vs. related OKI family parts

A Datasheet Archive indexed OCR record for the exact **OKI MSM534021B** identifies it as a high-speed silicon-gate CMOS mask ROM with **524,288 words × 8 bits**, one **5.0-V** supply and TTL-compatible I/O. This is the exact-part source for the logical capacity/data width statement above:
https://www.datasheetarchive.com/?q=4031b

Important cross-check: the publicly accessible **1990 OKI Memory Data Book** does not list the exact MSM534021B. It lists related devices:

| OKI part in the 1990 book | Organization | Package count | Access time | Supply |
|---|---:|---:|---:|---:|
| MSM534001A | 524,288 × 8 | 32 pins | 150 ns | +5 V |
| MSM534002A | 262,144 × 16 or 524,288 × 8 | 40 pins | 150 ns | +5 V |

Source: 1990 OKI Memory Data Book, MROM line-up and characteristics, printed p.8, and MSM534001A/002A device entries: https://deramp.com/downloads/mfe_archive/050-Component%20Specifications/OKI/1990_OKI_Memory_Data_Book.pdf

These are **family comparators only**. The 32-pin/150-ns specification belongs to MSM534001A, not to the CS1x's MSM534021B. Do not infer IC21's package, pin numbers, CE/OE assignment or speed grade from a similarly organized mask ROM. A distributor index lists the exact orderable string `MSM534021B-21`, but the suffix meaning has not been established.
https://tradeelectronics.ru/ecomponents/29?page=1

Therefore the IC21 profile is now stated with a sharper evidence split:
- Exact part: 512K×8, 5.0 V, TTL-compatible (indexed OCR record).
- Related family only: 32-pin DIP / 150 ns for MSM534001A (1990 databook).
- IC21 exact package/pinout/access-time: still unknown.

## C++ Wave ROM content profile

`Cs1xWaveRomSet::audit()` now adds a lightweight byte profile for each loaded physical ROM: distinct byte-value count, number of `0x00` and `0xFF` bytes, and `uniformFillPatternSuspected` plus the fill value. This is a diagnostic warning only: a size-correct image is still loadable for inspection, but a wholly uniform file is no longer indistinguishable from a real ROM in the C++ inventory. It does not assert authenticity for non-uniform content.

## PRE12 drum-kit lead (hypothesis only)

The Yamaha CS1x Data List identifies a separate PRE12 bank (MSB 63 / LSB 12) with six drum-kit Material Voices: TechKt A, ElctrKtA, JnglKt A, HpHpKt A, 8o8Kit A and 9o9Kit A. Its Drum Assign List covers MIDI notes 13–96 and contains kit-specific sample labels such as BD/SD Jungle, BD/SD HipHop, T8, T9, 78, Hit and SCR families. The Blue Book says these six additional Material Voices are drum kits and can be selected in Performance mode Parts 5–16; it does not say that they live in IC21.

Therefore PRE12 is a strong **content hypothesis** for some or all of IC21's extra 512 KiB, but the bank-to-chip association remains unproven. The Data List names are not AWM2 Wave Numbers, addresses or PCM bytes. See [PRE12 drum-kit / IC21 hypothesis](CS1X_PRE12_DRUMKIT_IC21_HYPOTHESIS.md).

## New read-port route for a future physical dump

MAME's SWP00 register model exposes a host-readable Wave ROM value port at offset 0x03, with channel 31's 24-bit sample address programmed through mapped offsets 0x63F, 0x67E, 0x67F. The address advances after reading the value port. The associated access/status register is 0x02, but its real busy handshake is not fully modelled by MAME. The project now defines and tests these register offsets in include/cs1x/swp00_wave_rom_read_port.hpp.

This creates a possible non-desoldering IC21 dump path from a working CS1x: run a small H8 diagnostic, set channel 31 to a known 24-bit Wave1 address, verify returned bytes against the known Wave1 dump, then scan the candidate IC21 address window and stream the 512 KiB to a host. The CS1x SWP00 CPU aperture and IC21 chip-select/address decode still need board confirmation; do not assume the MU50 aperture or 0x400000 IC21 base without that check.

The IC21 audit utility tools/audit_cs1x_ic21_dump.py rejects all-0xFF/all-0x00 placeholders, checks the exact 512-KiB capacity and hashes, and flags any exact duplicate of a Wave1 subrange. Its report does not claim that a candidate file is authentic.

## 2026-12-17 research checkpoint — uploaded archive sweep and cross-model exclusions

A second pass was made over ten relevant CS1x/MU50/QS300 ROM and runtime packages already present in the user's Library. ZIP members were scanned recursively, including nested ZIPs. Only exact 512-KiB members and files explicitly named as IC21/WAVE2 candidates were retained for the report.

### Archive results

The scan found **15 512-KiB member occurrences**:

| Classification | Occurrences | Interpretation |
|---|---:|---|
| Known MU50 CPU/firmware alternatives | 3 | `xq332e0.bin`, `xr174c0.ic7`, `yamaha_mu50.bin`; not SWP00 WAVE2 |
| Known QS300 SubCPU firmware | 1 | `xq056e0.ic09`; source for QS300 firmware/table research, not CS1x IC21 |
| Explicit placeholder / legacy padding | 11 | Repeated across runtime packages and nested packages; not ROM content |
| Named IC21/WAVE2 non-uniform candidates | 0 | None found |
| Unclassified 512-KiB candidates | 0 | None found |

All 11 placeholder/padding occurrences are the same uniform 0xFF payload:
- Size: 524,288 bytes
- CRC32: `504BF849`
- SHA-256: `043e238a765f7cfbc62596a50e53c8ffb6b188a99357b0ebede251725d67589f`

The matching hash confirms these are repeated copies of one empty placeholder, not separate ROM dumps.

Packages scanned:
- `mu50.zip`
- `qs300.zip`
- `CS1x-Real-Wave-Launch-Kit-Intel.zip`
- `CS1x-MU50-XG-Bank0-Real-Wave-ROM1-Dry-Audition.zip`
- `Yamaha-CS1x-MU50-XG-Bank0-Reference-Experimental.zip`
- `Yamaha-CS1x-QS300-Experimental-RuntimeBundle.zip`
- `Yamaha-QS300-MAME-SWP00-Reference-Bundle.zip`
- `Yamaha-QS300-MAME-SWP00-Reference-ROMs-Audited-MultiNote.zip`
- `CS1x-QS300-Temporary-Intel-Test-Package.zip`
- `CS1x-DSP-Effects-Preview-Bundles.zip`

This is a bounded scan of the relevant ROM/runtime packages, not a claim that every file on the internet or every possible Yamaha archive has been exhausted. No file in this scan can be promoted as a genuine IC21 readback.

### Reusable candidate scanner

Added `tools/audit_cs1x_ic21_archive_candidates.py` with regression tests in `tools/test_audit_cs1x_ic21_archive_candidates.py`. It recursively scans ZIPs, fingerprints exact 512-KiB members, marks explicit placeholders and known firmware by provenance/name, and keeps named IC21 candidates explicitly unverified. It never promotes a file on size alone and does not infer a bus base.

The ROM-audit CI test passed in [run 50091582321](https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/50091582321).

### Cross-model exclusion: CS2x is not an IC21 donor

The CS2x service manual identifies a different sound-generation design: **SWP30B** and a **64-Mbit WAVE** device. This differs from the CS1x service-manual architecture (SWP00, IC20 32-Mbit WAVE1 plus IC21 4-Mbit WAVE2). CS2x ROM contents, bus windows and sample descriptors must therefore not be used as an IC21 substitute.

References:
- CS1x service manual, DM circuit diagram and parts list: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=52 and https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=60
- CS2x service-manual architecture and parts references: https://www.manualslib.com/manual/3474933/Yamaha-Cs2x.html

### Implementation state remains intentionally conservative

- `Swp00WaveBusMap` still starts empty.
- The contiguous IC20-at-`0x000000` / IC21-at-`0x400000` layout remains a capacity-only hypothesis.
- No 512-KiB placeholder is loaded as audio data.
- No Wave ID, sample span or root-pitch record is assigned to IC21 without a real dump and a traced bus window.

### Next evidence gate

The next useful artifact is not another similarly sized ROM. It is one of:

1. A verified 512-KiB readback from the physical CS1x IC21, repeated twice with matching SHA-256 and the board/marking/read-method recorded; or
2. Legible, revision-matched DM-board evidence that closes IC21 address/data/CE/OE and IC20 BYTE wiring, enabling a controlled SWP00 read-port diagnostic to be validated against the known IC20 reference first.

Until one of those gates is met, IC21 stays `NO_DUMP` and the runtime must not claim full factory CS1x AWM2 coverage.
