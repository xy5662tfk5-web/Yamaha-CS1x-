# ROM manifest

No ROM binaries are distributed with this repository.

| Slot | Expected role | Candidate label / file | Size | CRC32 | SHA-1 | Status |
|---|---|---|---:|---|---|---|
| CS1X-WAVE-A | Wave ROM 1 — XR709A00 / MX23C3210MC-12 | 4 MiB physical chip | 4,194,304 | TBD | TBD | Not dumped / not verified |
| CS1X-WAVE-B | Wave ROM 2 — XS291A00 / MSM534021B | 512 KiB physical chip | 524,288 | TBD | TBD | Not dumped / not verified |
| CS1X-MAIN | Main OS ROM — Yamaha XR725C00 / 272AV*** | 8 Mbit | 1,048,576 (1 MiB) | TBD | TBD | Not dumped; V1.05 replacement EPROM is listed, but no binary is verified |

## External comparison leads

| Device/source | MAME filename | Size | CRC32 | SHA-1 | Interpretation |
|---|---|---:|---|---|---|
| Yamaha MU10 / CS1x Wave ROM 1 part identity | `xr709a0.ic11` | `0x400000` | `4261c0bc` | `5286b933976f9e3a9ca82523b8d591b616cf9479` | **Direct reference candidate:** CS1x Wave ROM 1 has exact Yamaha part no. XR709A00 and same 32-Mbit MX23C3210MC-12 chip; physical CS1x dump hash pending |
| Yamaha MU50 / DB50XG ROM A | `xq057c0.ic18` / `xq730b0.ic9` | `0x200000` | `d4adbc7e` | `32f653c7644d060f5a6d63a435ae3a7412386d92` | Cross-device comparison candidate |
| Yamaha MU50 / DB50XG ROM B | `xq058c0.ic19` / `xq731b0.ic10` | `0x200000` | `7b68f475` | `adf68689b4842ec5bc9b0ea1bb99cf66d2dec4de` | Cross-device comparison candidate |

## QY700 hardware part cross-check

The Yamaha QY700 parts list identifies IC32 as MX23C3210MC-12 / XR709A00, 32M WAVE ROM, and IC30 as TC170C120SF-003 / XQ036A00, SWP00. This corroborates the physical part number on a second SWP00-based Yamaha board. The QY700 manual does not provide a dumped hash for this chip in the current repository.

## Primary direct reference: MU10 / Yamaha XR709A00

The CS1x service parts list specifies Wave ROM 1 as XR709A00 / MX23C3210MC-12 (32 Mbit). MAME's MU10 image xr709a0.ic11 is exactly 4 MiB and carries CRC32 4261c0bc, SHA-1 5286b933976f9e3a9ca82523b8d591b616cf9479. The Yamaha QY700 service manual independently lists the same XR709A00 / MX23C3210MC-12 wave ROM. This same-part-number identity makes MU10 the primary direct reference candidate for CS1x Wave ROM 1. A physical CS1x dump is still required to establish the byte-for-byte match.

## Uploaded MU50 Wave ROM pair — hash-verified reference candidate

The two uploaded MU50 wave devices, concatenated in MAME SWP00 address order, produce a 4 MiB image with:
- CRC32: `4261c0bc`
- SHA-1: `5286b933976f9e3a9ca82523b8d591b616cf9479`
- SHA-256: `9756a9371d3c057b6fd7e1d6716c5e31fac9515356d056ab1ce651306a53ace9`

Those size/CRC/SHA-1 values match MAME MU10 `xr709a0.ic11`. Because CS1x IC20 has the same Yamaha XR709A00 / MX23C3210MC-12 part identity, this is a high-confidence **Wave ROM 1 reference candidate**. It is not a direct physical CS1x IC20 dump, and it does not prove the CS1x board uses the same address wiring or chip-select window.

The associated MU50 v1.05 descriptor audit covers 1,141 nominal SWP00 read intervals (519 PCM12, 254 PCM8, 368 DPCM), all within the 4 MiB candidate; min start byte 0, max end-exclusive byte 4,192,496. See `docs/MU50_V105_TABLE_EXTRACTION.md` for the exact read-footprint model. Nominal sample reads do not bound all possible external pitch modulation.

The separate CS1x test bundle's 512 KiB Wave ROM 2 placeholder is all `0xFF` and is not an IC21 dump. Keep the CS1X-WAVE-B slot as `TBD / Not dumped`.

## MU50 reference image (secondary comparison; not a CS1x ROM set)

MAME's MU50 driver places two 2 MiB mask ROMs in a 4 MiB SWP00 region:
- XQ057B00 / xq057c0.ic18: offset 0x000000, size 0x200000, CRC32 d4adbc7e, SHA-1 32f653c7644d060f5a6d63a435ae3a7412386d92.
- XQ058B00 / xq058c0.ic19: offset 0x200000, size 0x200000, CRC32 7b68f475, SHA-1 adf68689b4842ec5bc9b0ea1bb99cf66d2dec4de.

This 4 MiB image is a useful comparison candidate for the CS1x 4 MiB Wave ROM 1 and is hash-identical to the MAME MU10 `xr709a0.ic11` image. Do not label either MU50 chip as a direct CS1x physical dump.

## S-YXG50 software TBL files (comparison assets; not physical CS1x ROMs)

The original S-YXG50 pair `SXGBIN41.TBL` / `SXGWAVE4.TBL` is not present in the uploaded Library or in the current project repository. Known SXG-Create fingerprints:
- 4.1-MiB decoded pair: voice table CRC32 `32919DF0`; waveform file CRC32 `10F63E24`.
- 2.0-MiB encrypted pair: voice table CRC32 `B23C8878`; waveform file CRC32 `BC2AA577`.

The portable S-YXG50 package says the decoded resources are embedded in `syxg50.dll`. If a legally obtained DLL becomes available, `spessasus/syxg2sfe/src/convert/extract_rom.py` can extract the two RCDATA resources: identify the voice-table resource by its 17-length header, then read the associated waveform resource name at offset `0x10`. The method and the unresolved `0x5C` decoder discrepancy are documented in `docs/CS1X_S_YXG50_TBL_FORMAT_REFERENCE.md`. The project also has a local helper at `tools/extract_syxg50_tables_from_dll.py`; it extracts the pair byte-for-byte, reports CRC32 and rejects ambiguous matches. It has five synthetic tests but has not yet been run against a real Yamaha DLL.

These software assets must never be listed as physical CS1x IC20/IC21 dumps. They are only reference material for cross-checking MU-family voice/sample metadata and software decode paths.

## Required provenance fields for each physical dump

- Product and PCB revision
- IC reference designator and complete chip marking
- Chip datasheet / organization
- Dump tool, voltage, pinout and read mode
- Raw dump size and read count
- Whether the bytes were word-swapped, lane-interleaved or otherwise transformed
- CRC32, SHA-1 and SHA-256 of the untouched raw dump
- Reference source and date
- Any mismatch between expected and observed size/hash

Never overwrite the untouched raw dump with a transformed image. Keep Wave ROM 1 and Wave ROM 2 as independent physical files; the current code does not presume their concatenation or SWP00 chip-select mapping.


## Embedded keyboard-controller firmware (not a separate ROM IC)

| Target | Device | Capacity | Status | Notes |
|---|---|---:|---|---|
| CS1X-MKS2-CPU | HD63B05V0D73P / Yamaha XR951A00 | 4,096 bytes internal mask ROM (HD6305V0 family) | No CS1x dump in this repository | CPU resides on the MKS2 keyboard board; firmware is integrated into the MCU, not a socketed ROM file |

The Hitachi HD6305V0 family handbook specifies 4 KiB ROM and 192 bytes RAM. The CS1x service manual identifies the actual fitted model as HD63B05V0D73P. Any dump must retain the exact chip marking, board revision and extraction method. A ROM from another Yamaha HD6305V0-based instrument is not interchangeable without a byte comparison and evidence of identical firmware.


## Main firmware public-search status

As of 2026-12-14, no verified CS1x IC15 Main ROM image has been located in the repository or the public search pass. The Gearspace thread opened 2026-09-26 requesting an 8-Mbit IC15 dump still shows zero replies when checked 2026-12-14. The thread's mention of version 1.05 as possibly latest is unverified. Do not add a guessed version label or substitute MU10/MU50/AN1x firmware. Thread: https://gearspace.com/threads/yamaha-cs1x-firmware-dump.1469082/


## CS1x Main OS ROM / IC15 — V1.05 acquisition lead (2026-12-15)

The June 1996 CS1x Service Manual identifies the main CPU ROM as IC15, Yamaha part XR725C00, device marking 272AV***, described as ROM 8M (MAIN). The 8-Mbit capacity corresponds to 1,048,576 bytes (1 MiB). This is distinct from the SWP00 waveform ROMs IC20 (32 Mbit) and IC21 (4 Mbit).

Studio Supplies lists “Yamaha CS1X V1.05 OS EPROM” and says the item consists of one EPROM. When checked on 2026-12-15, the page showed $18.99 and In stock. The seller claims V1.05 fixes system bugs, voice-allocation issues, file-compatibility issues and UI issues, and improves patch import, MIDI SysEx compatibility and overall MIDI functionality. The page says the installed OS version is displayed at boot while holding [0], [-] and [ENTER].

Product page: https://www.studio.supplies/product/yamaha-cs1x-v1-05-os-eprom/

A Reverb listing by the same Studio.Supplies seller repeats the description and showed 8 available when inspected; treat this as a duplicate sales lead, not independent firmware provenance: https://reverb.com/item/70057367-yamaha-cs1x-v1-05-os-eprom-new

Important limits: these are listings for a physical programmed EPROM, not downloadable BIN/HEX files. Neither listing publishes the binary, CRC/SHA hash, replacement chip manufacturer's exact device type, package/pin count, programming voltage/read algorithm, or source provenance. The seller's V1.05 description has not been independently verified by reading an IC15 device in a CS1x. The service-manual OEM marking 272AV*** must not be assumed to be the replacement EPROM's part number.

Acquisition and dump checklist:
1. Ask the seller for a sharp photograph of the actual chip top-marking and package, the exact EPROM type/capacity, and confirmation that the item is a programmed replacement intended for the CS1x IC15 footprint.
2. Ask whether the seller can provide a raw 1-MiB BIN read. If not, obtain the physical chip and read it with a programmer explicitly configured for the exact device and voltage.
3. Preserve at least two untouched reads. Require identical size and SHA-256 before treating the dump as stable; record programmer model, selected device, voltage, adapter/pinout and device-specific options.
4. Keep the raw dump unchanged. Any byte-lane, word-swap or padding hypothesis must be a separately named diagnostic derivative with its own hash.
5. After installing/booting a compatible part, verify the seller's version-check key sequence and record the displayed version. A successful version display confirms the instrument identifies the image as V1.05; it does not by itself prove byte-perfect provenance or every OS behavior.

Until an actual dump is obtained and audited, CS1X-MAIN remains Not dumped / not verified. Do not substitute MU10, MU50, AN1x or any other Yamaha firmware.
## OEM chip photograph and version discrepancy

A separate, ended Reverb sale for an original CS1x XR669 DM main board describes the included BIOS/OS EPROM as XR72500. Its low-resolution board photograph shows a large DIP-style ROM with a visible top marking that appears to read “©1996 YAMAHA XR72500”. This is useful corroboration for the physical OEM marking family, but the small image is not sufficient to establish every character or the chip's exact semiconductor type. Listing: https://reverb.com/en-fr/item/78987049-yamaha-cs1x-original-main-board-full-working-part-xr669-dm-eprom-bios-xr72500

The manual's parts list continues to be the stronger document for the service identity: IC15 = XR725C00 / 272AV*** / ROM 8M (MAIN). The photographed XR72500 marking should be recorded as an observed top-marking variant, not silently substituted for XR725C00. It may be the corresponding Yamaha marking, but that equivalence needs a better image or direct board/chip inspection.

A September 2026 Sequencer.de thread contains a participant's claim that OS v1.02 was the final version; the same post explicitly ends with “... says the AI”. The thread starter responds that they found two commercial V1.05 EPROM offers. Neither post provides a ROM dump, Yamaha release document or successful device-side V1.05 verification. Accordingly, V1.05 remains a seller-claimed version, and the claim that v1.02 was final remains unsupported forum speculation. Thread: https://www.sequencer.de/synthesizer/threads/firmware-fuer-yamaha-cs1x.179923/

An original board photograph and the V1.05 sales listing are separate evidence: the former helps identify the factory ROM marking, while the latter claims to sell a programmed replacement. The replacement EPROM's top marking, package compatibility and data image still need direct confirmation.
## Replacement EPROM package/organization candidate

The seller's listing still does not identify the replacement chip marking. A technically plausible candidate family is the 8-Mbit M27C800 class: the ST datasheet specifies a 42-pin DIP option, 1 Mbit × 8 or 512 Kbit × 16 organization, and explicitly describes it as pin-compatible with common 8-Mbit mask ROMs. The Yamaha service manual identifies IC15 as an 8-Mbit Main ROM on the H8/3002 CPU's D0–D15 data bus. The Reverb photograph of an original board shows a large DIP-style factory ROM, but its resolution is insufficient to prove the exact pin count or pin function assignments.

Sources:
- ST M27C800 datasheet, overview and package organization: https://arcarc.xmission.com/Tech/Datasheets/27C800.pdf
- CS1x Service Manual: IC15 is 272AV*** / XR725C00, ROM 8M (MAIN); the CPU-side main-memory block uses A0–A19 and D0–D15: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf

**Interpretation:** M27C800 / equivalent 8-Mbit 512K×16, 42-pin mask-ROM-compatible EPROM is a candidate to ask the seller about, not an identified part. Do not buy or program a generic M27C800 on this basis alone. The exact CS1x IC15 pinout, socket/board connections, access-time requirement, byte-mode strap and replacement EPROM part number must be confirmed from the actual replacement specification or board continuity.

## Main ROM dump audit utility

`tools/audit_cs1x_main_rom.py` accepts only a 1-MiB IC15 image and reports untouched CRC32/SHA-1/SHA-256, zero/0xFF byte counts, the first four reset-vector bytes and a candidate big-endian 32-bit decode. It also calculates a separate in-memory adjacent-byte swap diagnostic and can compare a supplied local reference in raw and transformed form. No image is rewritten. The reset-vector interpretation is diagnostic only and does not assert the board's H8 operating mode or ROM chip-select mapping. Unit tests are in `tools/test_audit_cs1x_main_rom.py` and run in the Python reverse-engineering CI matrix.


## IC15 EPROM candidate and pin-compatibility status

The ST M27C800 is a datasheet-backed 8-Mbit candidate family with PDIP-42, 512K×16 word mode, 1M×8 byte mode, /E and /G controls and a BYTE/VPP mode pin. The CS1x service manual establishes an 8-Mbit Main ROM on the H8/3002 CPU's 16-bit data bus, but does not yet provide verified IC15 EPROM pin-to-pin continuity or the mode strap in this repository. The Studio Supplies V1.05 listing does not state the exact replacement IC. Do not mark M27C800 as the fitted V1.05 part or a confirmed drop-in. See [CS1X_IC15_EPROM_COMPATIBILITY.md](CS1X_IC15_EPROM_COMPATIBILITY.md).


## MAME host firmware fingerprints — comparison only, not CS1x firmware

The MAME MU10 and MU50 drivers include useful host-ROM metadata for testing the ROM audit tools and for understanding the H8/Wave engine lineage. These entries must not be placed in the CS1x IC15 production slot.

| Machine / role | MAME file | Size | CRC32 | SHA-1 | Interpretation |
|---|---|---:|---|---|---|
| MU10 Main CPU ROM, Ver0.05 (94-Nov-24) | `xs289a0.ic07` | 512 KiB | `6438c5a7` | `4c2bb0c53a756d64cf6315b85642cab3b86e39fc` | H8/3002 host reference only; word-swapped by MAME loader |
| MU50 Main ROM v1.05 (Aug 21, 1995) | `xr174c0.ic7` | 512 KiB | `902520a4` | `9ca892920598f9fdf08544dac4c0e54e7d46ee3c` | H8/3003 MU50 firmware; not CS1x V1.05 |
| MU50 Main ROM v1.04 (May 22, 1995) | `yamaha_mu50.bin` | 512 KiB | `507168ad` | `58c41f10d292cac35ef0e8f93029fbc4685df586` | H8/3003 MU50 firmware; not CS1x IC15 |
| MU50 Main ROM v1.02 (Apr 20, 1995) | `xq332e0.bin` | 512 KiB | `6fe5bdf5` | `74bb630f8cc575e059cc52cd43b3310e09f26a49` | H8/3003 MU50 firmware; not CS1x IC15 |

Source declarations: MAME `ymmu10.cpp` and `ymmu50.cpp`. See [MDK_CAB_MAME_YAMAHA_ROM_INDEX.md](MDK_CAB_MAME_YAMAHA_ROM_INDEX.md).
