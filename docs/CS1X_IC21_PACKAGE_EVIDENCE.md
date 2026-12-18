# CS1x IC21 package evidence — MSM534021B / XS291A00

**Conclusion:** IC21's logical terminal map is transcribed from the CS1x DM schematic, and the exact marking is identified by the Yamaha BOM. The fitted physical package/geometry is still unverified. A related OKI 32-pin part has a pin diagram that matches the CS1x schematic symbol, but it is a different voltage variant and must not be treated as an exact MSM534021B datasheet.

## 1. Exact CS1x target

| Field | Evidence | Value |
|---|---|---|
| Board designator | Yamaha CS1x DM parts list | IC21 |
| Yamaha part number | Yamaha CS1x DM parts list | XS291A00 |
| Device marking | Yamaha CS1x DM parts list | MSM534021B |
| Capacity | Yamaha BOM description | 4 Mbit / 512 KiB |
| Organization | Datasheet Archive OCR text for exact MSM534021B | 524,288 words × 8 bits |
| Supply | Datasheet Archive OCR text for exact MSM534021B | Single 5.0 V supply, TTL compatible |

Sources: Yamaha CS1x Service Manual, parts-list page: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=60 ; exact-marking OCR record: https://www.datasheetarchive.com/?q=MSM534021B

## 2. What the CS1x schematic itself proves

The DM circuit sheet shows IC21 as a 32-terminal WAVE2 ROM symbol. The signal labels at those terminals are transcribed in `docs/CS1X_DM_WAVE_ROM_PIN_TRACE_WORKSHEET.md`:

| Schematic terminal | Signal | Schematic terminal | Signal |
|---:|---|---:|---|
| 1 | NC | 17 | D4 |
| 2 | A16 | 18 | D5 |
| 3 | A15 | 19 | D6 |
| 4 | A12 | 20 | D7 |
| 5 | A7 | 21 | VSS |
| 6 | A6 | 22 | CE |
| 7 | A5 | 23 | A10 |
| 8 | A4 | 24 | OE |
| 9 | A3 | 25 | A11 |
| 10 | A2 | 26 | A9 |
| 11 | A1 | 27 | A8 |
| 12 | A0 | 28 | A13 |
| 13 | D0 | 29 | A14 |
| 14 | D1 | 30 | A17 |
| 15 | D2 | 31 | A18 |
| 16 | D3 | 32 | VCC |

This is evidence for the CS1x schematic's named terminal numbering. It does not by itself prove the fitted chip's package outline, physical lead/pad geometry, pin-1 orientation, or the board nets beyond each terminal.

## 3. Related OKI part — useful comparison, not an exact substitute

The OKI MSM534031E datasheet gives a 32-pin DIP/SOP pin configuration and a 32-pin TSOP-I top view. The DIP/SOP symbol pin map is:

| Pin | Signal | Pin | Signal |
|---:|---|---:|---|
| 1 | NC | 17 | D3 |
| 2 | A16 | 18 | D4 |
| 3 | A15 | 19 | D5 |
| 4 | A12 | 20 | D6 |
| 5 | A7 | 21 | D7 |
| 6 | A6 | 22 | CE |
| 7 | A5 | 23 | A10 |
| 8 | A4 | 24 | OE |
| 9 | A3 | 25 | A11 |
| 10 | A2 | 26 | A9 |
| 11 | A1 | 27 | A8 |
| 12 | A0 | 28 | A13 |
| 13 | D0 | 29 | A14 |
| 14 | D1 | 30 | A17 |
| 15 | D2 | 31 | A18 |
| 16 | VSS | 32 | VCC |

The signal/terminal numbering agrees with the CS1x DM schematic symbol. However:
- MSM534031E is specified for 3.0 V or 3.3 V operation, not the 5.0 V target identified for MSM534021B.
- The OKI 1999 selection table lists MSM534001E as a 5-V 512K×8 part in 32-DIP, 32-SOP and 32-TSOP-I packages, and MSM534031E as the 3-V/3.3-V companion in the same package family. Neither entry is the exact target marking MSM534021B.
- The available evidence does not prove that the older MSM534021B uses the same package suffix, package outline, or pin assignment as either E-series device.

Therefore this comparison is recorded as a strong family-level lead only. Do not use the MSM534031E package drawing to count physical IC21 pins on a CS1x board, do not assign a package geometry in production code, and do not assume CE/OE polarity from the related variant.

References:
- OKI MSM534031E datasheet, page 2 pin configuration and page 1 electrical description: https://pdf.dzsc.com/MSM/MSM534031E_1249062.pdf
- OKI 1999 Datasheet CD-ROM, 4-Mbit mask-ROM package/organization table: https://en.wikichip.org/w/images/3/3e/OKI_Datasheet_%28July%2C_1999%29.pdf#page=66

## 4. Next decisive evidence

1. A sharp top-down photograph of the actual IC21 on a revision-identified CS1x DM board, showing body outline, lead count, pin-1 mark and complete top marking.
2. If the chip is DIP/SOP/TSOP, match that physical outline and pin-1 orientation to an exact MSM534021B source, not merely the 534031E family drawing.
3. With power removed, continuity-map the actual IC21 address/data/control pins to the CS1x WAVE ROW nets. Preserve the schematic-terminal numbering separately from physical pin numbering until the body geometry is known.
4. Only after the package map is established, probe CE/OE and address lines; then a repeatable raw IC21 readback can be attempted.

Until these checks are met, keep IC21 package geometry and PCB net connectivity unresolved, and keep the ROM image `NO_DUMP`.
