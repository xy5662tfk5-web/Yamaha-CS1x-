# CS1x / CS2x ROM and dump inventory

Audit date: 2026-12-15
Scope: files currently found in the project's uploaded Library/conversation materials plus publicly indexed documentation/search results. "Not found" means not located in this audit, not proof that no private or unindexed dump exists.

## Executive result

- **CS1x:** useful Performance/SysEx data is present. No verified CS1x main CPU ROM (IC15) dump and no direct CS1x Wave ROM2 (IC21) dump were found. A 4-MiB Wave ROM1 candidate exists, but it is reconstructed from MU50 ROM files and is not a physical CS1x read.
- **CS2x:** no CS2x-specific CPU firmware or Wave ROM binary was found in the uploaded materials searched. The service manual identifies a different architecture: H8S/2653 CPU with 1-Mbit mask ROM, SWP30B, and 16-MiB Wave ROM. Do not reuse CS1x/MU50 images as CS2x ROMs.
- The two models are not interchangeable: CS1x uses SWP00 / H8/3002; CS2x uses SWP30B / H8S/2653.

## CS1x hardware ROM inventory

| Device | Service-manual identity | Expected capacity | Uploaded dump status | Assessment |
|---|---|---:|---|---|
| IC15 | XR725C00, 272AV***, MAIN ROM 8M | 1 MiB | Not found | Missing; no CS1x firmware image |
| IC20 | XR709A00, MX23C3210MC-12, WAVE1 32M | 4 MiB | Candidate found | MU50 xq057c0.ic18 + xq058c0.ic19 concatenated; byte-identical to MAME MU10 xr709a0.ic11 by CRC32/SHA-1. Strong same-part reference, not direct CS1x dump |
| IC21 | XS291A00, MSM534021B, WAVE2 4M | 512 KiB | Not found | Missing direct Wave2 image |
| IC16/IC17 | M5M5256CFP-70LL SRAM 256K each | 32 KiB each | Not ROM | RAM, not dump target for waveform assets |
| IC18 | TC170C120SF-003 SWP00 | — | Not ROM | Sound processor, not ROM |

### CS1x assets found in uploaded materials

**Firmware / Wave ROM**
- MU50 CPU firmware alternatives:
  - `xr174c0.ic7`, 512 KiB, MU50 v1.05
  - `xq332e0.bin`, 512 KiB, MU50 v1.02
  - `yamaha_mu50.bin`, 512 KiB, MU50 v1.04
  These are explicitly MU50 CPU ROMs, not CS1x IC15.
- MU50 waveform ROM:
  - `xq057c0.ic18`, 2 MiB
  - `xq058c0.ic19`, 2 MiB
  Combined image: 4 MiB; CRC32 `4261c0bc`; SHA-1 `5286b933976f9e3a9ca82523b8d591b616cf9479`; SHA-256 `9756a9371d3c057b6fd7e1d6716c5e31fac9515356d056ab1ce651306a53ace9`.
  It matches the MAME MU10 `xr709a0.ic11` reference byte-for-byte by reported hashes. Treat as **PROVISIONAL CS1x IC20 reference**, never as a verified physical CS1x dump.
- No exact-label or separately classified CS1x IC21 / XS291A00 image found.

**Performance and SysEx data (not ROM)**
- CS1x-Edit V1.24 package: editor EXE/DLL/help; no waveform or firmware ROM.
- CS1xEdit12 LHA: 27 single Performance files, four 128-slot editor banks (512 records).
- Performances.zip: 995 .syx entries; 8 unique full banks (1,024 slots) plus singles; checksum/structure issues are documented in the uploaded audit.
- csuser.zip / CSUSER.MID: 128 User Performance slots; 103 standard seven-message records, 25 structurally anomalous records.
- allpatch.zip: 51 single Performance files, 357 checksum-valid SysEx messages.
- 1550.syx: single Performance "Bangin2", 319 bytes.
These files support Performance/SysEx parsing and patch reconstruction, not AWM2 sample extraction.

## CS2x hardware ROM inventory

The CS2x Service Manual (1999) and block diagram identify a substantially different tone-generation platform:

| Device / block | Service-manual identity | Capacity / role | Uploaded dump status |
|---|---|---|---|
| IC5 CPU | HD6432655A00F / H8S/2653 | CPU with 1-Mbit mask ROM indicated in block diagram | No CS2x CPU ROM dump found |
| IC17 tone generator | TC203C760HF-002, SWP30B | AWM tone generator | Not a ROM |
| IC18 / IC19 | Parts XV537A00 / XV538A00; block diagram labels two 64-Mbit Wave ROMs | 2 × 64 Mbit = 16 MiB total Wave ROM | No CS2x-specific images found |
| Wave ROM chip family | KM23C64000G-KF74B5 / KM23C64000G-KF74B6 listed as new parts | 64-Mbit mask ROM devices; association to IC18/IC19 should be confirmed against schematic/markings | No dumps found |
| IC20 / IC21 | Part list and block diagram associate with DRAM circuitry (4-Mbit DRAM devices) | Working sample memory, not Wave ROM | Not ROM assets |
| DRAM | M5M44260CTP-7 / MSM514260C-60TS-K | 4-Mbit DRAM devices | Not ROM assets |

The CS2x block diagram shows H8S/2653 at 16 MHz, SWP30B at 33.8688 MHz, two 64-Mbit Wave ROMs (16 MiB total), and DRAM. The service manual identifies 256 Preset + 256 User Performances and 16-MiB AWM2 Wave ROM. No CS2x ROM dump was present in the searched project files.

Do not assume that CS2x has an external CS1x-like 8-Mbit IC15. Its H8S/2653 CPU block is documented with a 1-Mbit mask ROM; the exact internal mask-ROM extraction is not available here.

## Public-search findings

- CS1x Service Manual identifies IC15 MAIN ROM 8M, IC20 WAVE1 32M XR709A00 and IC21 WAVE2 4M XS291A00.
- A public Gearspace thread asks for a CS1x IC15 firmware dump (.bin/.hex), indicating the main firmware image is not readily surfaced in that discussion. This is corroborative context, not a complete internet census.
- CS1x public patch pages host CSUSER.ZIP / ALLPATCH.ZIP and individual .SYX files; these are Performance data, not ROMs.
- CS2x Service Manual is publicly readable and identifies SWP30B / 16-MiB Wave ROM architecture. No publicly indexed CS2x ROM binary was located in this search pass.
- Public availability is not established by manuals, parts listings, or patch libraries. No ROM binary was downloaded from an unverified third-party source.

## Next acquisition targets

1. **CS1x IC15:** read the physical XR725C00 EPROM/mask-ROM if readable, or locate a trusted 1-MiB dump; preserve chip marking, board revision, dump tool and hash.
2. **CS1x IC21:** obtain a 512-KiB read of XS291A00; do not substitute MU50 512-KiB CPU BIOS files.
3. **CS2x IC18 + IC19:** obtain both 8-MiB Wave ROM dumps (total 16 MiB), confirm exact chip markings and order from the CS2x DM schematic.
4. **CS2x CPU:** investigate H8S/2653 internal 1-Mbit mask ROM access / trusted firmware extraction; do not invent an external ROM chip file.
5. Keep each model's ROM namespaces and sample maps separate. Similar Yamaha branding or AWM2 does not imply binary compatibility.

## Evidence labels

- **CONFIRMED-MANUAL:** model-specific part, capacity or architecture stated in that model's service manual.
- **UPLOADED-DUMP:** actual binary file present in uploaded project materials.
- **CROSS-MODEL-CANDIDATE:** a dump from another Yamaha model matching a part number/hash or plausible device.
- **NOT-FOUND:** not present in the searched upload inventory or not surfaced by public search; not proof of global nonexistence.
