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