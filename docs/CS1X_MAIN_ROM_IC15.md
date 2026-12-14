# Yamaha CS1x Main OS ROM — IC15 / V1.05

## Confirmed board identity

The Yamaha CS1x Service Manual (June 1996) parts list identifies:

| Field | Confirmed value |
|---|---|
| Board | DM, VU395100 / XR669B0 |
| Reference | IC15 |
| Yamaha part number | XR725C00 |
| Service-manual device marking | 272AV*** |
| Description | ROM 8M (MAIN) |
| Capacity interpretation | 8 Mbit = 1,048,576 bytes (1 MiB) |
| Bus role | H8 CPU main ROM, separate from the SWP00 wave memory |
| CPU-side signals | A0–A19, D0–D15, CS0, RD/OE |

This is not IC20 or IC21. The two SWP00 waveform devices remain IC20 = XR709A00 / MX23C3210MC-12 (32 Mbit) and IC21 = XS291A00 / MSM534021B (4 Mbit).

Primary hardware source: Yamaha CS1x Service Manual, DM-board parts list and main-ROM circuit section:
https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=52

## Physical V1.05 replacement EPROM listing

Studio Supplies lists Yamaha CS1X V1.05 OS EPROM:
https://www.studio.supplies/product/yamaha-cs1x-v1-05-os-eprom/

The page states:
- Quantity: one EPROM.
- Price shown when checked on 2026-12-15: $18.99.
- Stock status shown when checked: In stock.
- Seller-described V1.05 changes: fixes for system bugs, voice allocation, file compatibility and UI issues; improvements to patch import, MIDI SysEx compatibility and overall MIDI functionality.
- To check the installed OS version: boot the CS1x while holding [0], [-] and [ENTER].

A same-seller Reverb listing repeats the same product description and displayed 8 in stock when opened:
https://reverb.com/item/70057367-yamaha-cs1x-v1-05-os-eprom-new

These listings are physical-chip sales, not public firmware downloads. The seller has not published a BIN/HEX or checksum. The Reverb listing is a mirror/secondary storefront for the same seller, not an independent confirmation of the binary.

## What remains unknown

The listing does not identify the exact replacement EPROM manufacturer/part number, package and pin count, programming/read voltage, programmer algorithm, or binary image provenance. Do not assume the replacement chip itself is marked 272AV***; that is the OEM part/device marking recorded by Yamaha's service manual.

The seller's V1.05 claims are not yet independently verified against a read from a CS1x. A public Gearspace request for an actual CS1x IC15 8-Mbit firmware dump (opened 2026-09-26) had no replies when checked on 2026-12-15:
https://gearspace.com/threads/yamaha-cs1x-firmware-dump.1469082/

## Safe acquisition / dump workflow

1. Ask the seller for a sharp photograph of the actual chip top-marking and package, exact EPROM device type/capacity, and confirmation it is a programmed replacement for the CS1x IC15 footprint.
2. Ask whether they can supply a raw 1-MiB BIN read of the programmed device. If not, acquire the chip and read it using a programmer configured for the exact device and voltage. Do not guess a pinout or voltage.
3. Preserve at least two untouched reads. Confirm that the reads have identical size and SHA-256. Record programmer, selected device, adapter, pinout, VCC/read voltage and device-specific options.
4. Keep the raw image unchanged. Any word swap, byte-lane rearrangement, padding or other transformation must be a separately named diagnostic derivative with its own hash.
5. Verify the claimed version in a CS1x using the seller's boot-key sequence. A displayed V1.05 string is useful device-side identification but does not alone prove byte-perfect provenance or complete behavioral correctness.
6. Only after a stable raw image exists, inspect its executable vectors, H8 code/data regions, strings, tables and Yamaha protocol routines. Do not mix CPU firmware results with the SWP00 waveform-ROM map.

## Project status

IC15 dump: not yet obtained. The store listing is a concrete route to a physical V1.05 replacement, but no firmware binary has been read or verified. No candidate should be loaded into the emulator until its origin, size and hashes are recorded.

No binary firmware is included in this repository.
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


### Command line

```sh
python tools/audit_cs1x_main_rom.py --rom /path/to/IC15.bin --json /path/to/IC15-audit.json
```

For an authorized local reference comparison, add `--reference /path/to/reference-IC15.bin`. The tool reports a raw exact match separately from a diagnostic word-byte-swap-only match; neither result establishes the physical chip pinout or the origin of a reference image.


## M27C800 compatibility check

See [CS1X_IC15_EPROM_COMPATIBILITY.md](CS1X_IC15_EPROM_COMPATIBILITY.md) for the PDIP-42 pin table, word/byte mode, timing grades and the list of physical continuity checks still required. M27C800 is only a datasheet-backed candidate family; the V1.05 seller has not published the exact chip marking or package.


### Seller product image check (2026-12-15)

The Studio Supplies product page's displayed image does not show the replacement EPROM. Its image link resolves to the site's generic 2017 rack/patch-panel banner photo. Therefore the listing currently provides no visual evidence for the chip manufacturer, top marking, pin count, package type, speed suffix or programming label. Do not use the page image to infer any physical EPROM property.

Image target linked from the product page: https://www.studio.supplies/wp-content/uploads/2017/09/Home-Slider-BG-B20-1920x1080.jpg

## Seller contact and public dump status (checked 2026-12-15)

Studio Supplies' official Contact page exposes a contact form and lists `shop@studio.supplies` for order-update communication. Use the contact form or verify that address on the seller's website before sending product questions: https://www.studio.supplies/contact/

The Gearspace thread specifically requesting a CS1x IC15 8-Mbit firmware dump remains at **0 replies** when checked 2026-12-15. The request is dated 2026-09-26 and explicitly distinguishes IC15 main firmware from waveform ROMs. No public IC15 binary has been located in this check: https://gearspace.com/threads/yamaha-cs1x-firmware-dump.1469082/

Next evidence action: ask the seller for the actual replacement chip's marking/package and an optional raw 1-MiB dump with checksum. Do not claim that a file exists or that the listing's V1.05 binary has been verified.

## H8/3002 reset vector bus modes

The H8/3002 hardware manual shows two distinct reset-vector bus sequences:
- Modes 1 and 3 (MD2:MD1:MD0 = 001 or 011): initial bus width is 8 bits; ABWCR resets to 0xFF; vector bytes are fetched at addresses 0x0000, 0x0001, 0x0002 and 0x0003 on D15–D8.
- Modes 2 and 4 (MD2:MD1:MD0 = 010 or 100): initial bus width is 16 bits; ABWCR resets to 0x00; two words are fetched at addresses 0x0000 and 0x0002 on D15–D0.

The CS1x board's actual MD2–MD0 strap has not yet been verified. The IC15 audit tool therefore reports both reset bus patterns and labels the big-endian PC as a candidate based on a linear byte dump. It does not infer the active CPU mode or physical ROM lane order.

Renesas H8/3002 hardware manual:
- Reset vector address range and reset sequence: https://www.renesas.com/en/document/mah/microcomputer-h83002-hd6413002-hardware-manual
- Mode selection table and initial bus widths: same manual, Table 3-1.
- ABWCR reset values and data-bus lane behavior: same manual, section 6.2.1.


## Important version distinction: MU50 v1.05 is not CS1x v1.05

MAME's MU50 driver documents a v1.05 CPU ROM called `xr174c0.ic7`, size 512 KiB, CRC32 `902520A4`, SHA-1 `9ca892920598f9fdf08544dac4c0e54e7d46ee3c`. It belongs to the Yamaha MU50 H8/3003 machine, not to the CS1x H8/3002.

The CS1x service manual identifies IC15 as a separate 1-MiB Main ROM. The Studio Supplies CS1x V1.05 listing is a distinct commercial replacement claim and has no published binary/checksum. Do not use MU50's `xr174c0.ic7` as a candidate IC15 image or treat MAME's MU50 version history as confirmation of the CS1x OS version.

MAME source and hashes: [ymmu50.cpp](https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu50.cpp) and [MDK_CAB_MAME_YAMAHA_ROM_INDEX.md](MDK_CAB_MAME_YAMAHA_ROM_INDEX.md).
