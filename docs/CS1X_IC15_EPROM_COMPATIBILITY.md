# CS1x IC15 replacement EPROM compatibility notes

## Confirmed Yamaha side

The CS1x Service Manual identifies IC15 as Yamaha XR725C00, marking 272AV***, ROM 8M (MAIN). The same manual identifies IC11 as HD6413002FP16 (H8/3002). Its block diagram places IC15 on the main CPU memory interface, controlled by CS0 and RD, with CPU address labels A0–A19 and data labels D0–D15. IC15 is not either SWP00 waveform ROM.

Primary reference: Yamaha CS1x Service Manual:
https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf

## Candidate comparison: ST M27C800

ST M27C800 is a real 8-Mbit (1 MiB) EPROM offered in PDIP-42 / FDIP42W and other package variants. It supports 1M×8 or 512K×16 and its datasheet describes the pinout as compatible with common 8-Mbit mask ROMs. It has 5-V read operation; available speed classes include -50, -70, -90, -100, -120 and -150. This makes it a technically plausible *candidate family* for asking about, not a proven drop-in replacement for Yamaha IC15.

ST datasheet:
https://arcarc.xmission.com/Tech/Datasheets/27C800.pdf

### PDIP-42 pin map (ST M27C800)

Pin numbering and package assignments below are taken from Figure 2A of the ST datasheet. The package pinout is 42-pin DIP; PLCC/SO variants have different pin numbering.

| M27C800 PDIP-42 pin | Signal | Relevance to CS1x hypothesis |
|---:|---|---|
| 1–10 | A18, A17, A7–A0 | 19-bit address input group; candidate CPU address mapping must be measured |
| 11 | /E | Active-low chip enable; CS0 is a candidate source, not yet pin-traced |
| 12, 31 | VSS | Ground |
| 13 | /G | Active-low output enable; RD is a candidate source, not yet pin-traced |
| 14–21, 23–30 | Q0–Q15 (interleaved pin order) | 16-bit data outputs to CPU D0–D15 in word mode |
| 22 | VCC | +5 V read supply |
| 32 | BYTE/VPP | Read organisation strap: HIGH = 16-bit word, LOW = 8-bit byte |
| 33–41 | A16, A15–A8 | Remaining address inputs |
| 42 | NC | Not internally connected |

### Read organisation

- BYTE/VPP HIGH selects 512K × 16 word-wide organisation. Q15A−1 functions as data output Q15.
- BYTE/VPP LOW selects 1M × 8 byte-wide organisation. Q15A−1 becomes address input A−1; A−1 selects lower vs upper byte of the 16-bit word.
- /E and /G are active-low Chip Enable and Output Enable.
- The datasheet states 5 V ±10% read supply and 50 ns for the fastest suffix; the exact speed grade must be matched to the real CS1x bus timing.

## What a pin-level match would need to show

At the functional level, a 512K × 16 organization is attractive because the H8/3002 main ROM interface is 16-bit wide and the nominal image is 1 MiB. A possible addressing hypothesis is that 19 CPU address bits select 512K words while the CPU's byte-lane signal is dealt with separately. This is only an architectural hypothesis: the service-manual block labels A0–A19 do not by themselves prove which exact CPU address pin reaches each EPROM address input.

Before calling M27C800 a drop-in, all of the following must be checked against the full IC15 circuit and/or a real board:

1. The actual factory IC15 DIP pin count and exact pin-1 orientation.
2. IC15 pin-to-pin mapping for all 19 address inputs and all 16 data outputs.
3. Whether IC15 /E and /G are wired to CS0 and RD, including polarity and any intervening logic.
4. The electrical level on BYTE/VPP during read mode. Word mode requires BYTE/VPP high; do not assume the board strap.
5. The CPU bus cycle / wait-state timing versus the chosen EPROM speed suffix.
6. Supply, decoupling, temperature and socket compatibility.

Neither the V1.05 Studio Supplies listing nor the low-resolution XR72500 board photo provides enough information to close these checks. The seller has not identified the replacement device marking, package, speed suffix or BYTE/VPP setting.

## Exact questions for the seller

Ask for:
- A sharp photograph of the actual V1.05 EPROM top marking and package, with all pins visible.
- Exact manufacturer and full device number (for example, whether it is ST M27C800 or another 8-Mbit device).
- Package type and pin count (PDIP-42, PLCC-44, SO-44 or another format).
- Speed suffix / access time and confirmation it is designed for the original IC15 footprint without an adapter or board modification.
- Whether the device is configured for 16-bit word-wide or 8-bit byte-wide read operation, and how the BYTE/VPP mode pin is strapped.
- Whether the seller can supply a 1-MiB raw BIN dump of the programmed image, plus a checksum (preferably SHA-256), or confirm two independent reads are byte-identical.
- Confirmation that the image is specifically for Yamaha CS1x IC15 and the stated V1.05 version, not a Wave ROM or another model's firmware.

Until these answers or a direct physical inspection establish the pinout and timing, do not purchase a generic M27C800 as a known drop-in part and do not alter CS1x hardware. The project's IC15 firmware image remains not dumped / not verified.

## Project audit tool

Once a lawful raw dump is available, use:

```sh
python tools/audit_cs1x_main_rom.py --rom IC15.bin --json IC15-audit.json
```

The tool requires exactly 1 MiB, preserves the original file, hashes it and reports reset-vector bytes plus a separate word-byte-swap diagnostic. A hash or diagnostic layout match is not a substitute for verifying the physical chip pinout.

## Status

- IC15 identity and capacity: documented in the Yamaha service manual.
- M27C800 PDIP-42 as a generic 8-Mbit EPROM: datasheet-backed candidate.
- Exact V1.05 replacement EPROM part number: unknown.
- Exact CS1x IC15 socket/pin mapping and BYTE/VPP strap: not yet verified.
- Actual V1.05 binary / hash: not obtained.
- AU/C++ audio runtime: unchanged by this ROM hardware-research note.

### Seller product image check (2026-12-15)

The Studio Supplies product page's displayed image does not show the replacement EPROM. Its image link resolves to the site's generic 2017 rack/patch-panel banner photo. Therefore the listing currently provides no visual evidence for the chip manufacturer, top marking, pin count, package type, speed suffix or programming label. Do not use the page image to infer any physical EPROM property.

Image target linked from the product page: https://www.studio.supplies/wp-content/uploads/2017/09/Home-Slider-BG-B20-1920x1080.jpg

## Seller contact and public dump status (checked 2026-12-15)

Studio Supplies' official Contact page exposes a contact form and lists `shop@studio.supplies` for order-update communication. Use the contact form or verify that address on the seller's website before sending product questions: https://www.studio.supplies/contact/

The Gearspace thread specifically requesting a CS1x IC15 8-Mbit firmware dump remains at **0 replies** when checked 2026-12-15. The request is dated 2026-09-26 and explicitly distinguishes IC15 main firmware from waveform ROMs. No public IC15 binary has been located in this check: https://gearspace.com/threads/yamaha-cs1x-firmware-dump.1469082/

Next evidence action: ask the seller for the actual replacement chip's marking/package and an optional raw 1-MiB dump with checksum. Do not claim that a file exists or that the listing's V1.05 binary has been verified.

## Part-number/package pinout distinction (important)

The M27C800 PDIP-42 pin table above is correct for the **IC15 candidate EPROM**:
- pin 32 = BYTE/VPP
- pin 30 = Q15/A−1
- pin 31 = VSS
- pin 11 = /E, pin 13 = /G

Do not confuse this with the separate fitted **IC20** Wave ROM, Macronix MX23C3210MC-12 in SOP-44. Its datasheet/package uses a different pin numbering; the CS1x wave-ROM trace note records IC20's pin 33 BYTE and pin 31 D15/A−1. Those IC20 numbers must never be copied to an M27C800 PDIP-42 or to IC15.

The earlier investigation briefly conflated the two devices while discussing pin numbers. The M27C800 PDIP-42 table in this document itself was already consistent with the ST datasheet; the correction is to make the device boundary explicit.
