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