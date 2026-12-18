# CS1x SWP00 wave-ROM bus trace — evidence checkpoint (2026-12-15)

This note separates facts from the service manual, verified binary fingerprints, and still-open board-level wiring questions. It is a research record only; it does not change the CS1x runtime or assume the MU50 ROM set is a complete CS1x sound set.

## 1. Device identities confirmed by the CS1x service manual

| Ref | Yamaha part code | Marking / device | Service-manual function | Capacity |
|---|---|---|---|---:|
| IC18 | XQ036A00 | TC170C120SF-003 | SWP00 / AWM Tone Generator | — |
| IC20 | XR709A00 | MX23C3210MC-12 | WAVE1 mask ROM | 32 Mbit = 4 MiB |
| IC21 | XS291A00 | MSM534021B | WAVE2 mask ROM | 4 Mbit = 512 KiB |
| IC22 | X1348A00 | SC7SU04FEL | inverter | — |
| IC9 | XE462A00 | TC74HC139AF-TP1 | decoder | — |
| IC12 | XD835A00 | SN74HC138NSR | decoder | — |

The manual's SWP00 pin table defines a dedicated wave-memory bus:
- MA0–MA23 are SWP00 address outputs.
- MD0–MD7 are SWP00 wave-memory data inputs.
- The SWP00 also exposes CPU-side CA0–CA10/CD0–CD7 and a separate DRAM interface.

Selected SWP00 pin numbers from the manual:

| Signal | Pin | Direction | Signal | Pin | Direction |
|---|---:|---|---|---:|---|
| MD0 | 49 | input | MA0 | 59 | output |
| MD1 | 51 | input | MA1 | 60 | output |
| MD2 | 52 | input | MA2 | 61 | output |
| MD3 | 53 | input | MA3 | 62 | output |
| MD4 | 54 | input | MA4 | 63 | output |
| MD5 | 55 | input | MA5 | 64 | output |
| MD6 | 56 | input | MA6 | 65 | output |
| MD7 | 57 | input | MA7 | 67 | output |

The remaining address outputs continue MA8=68, MA9=69, MA10=70, MA11=71, MA12=72, MA13=74, MA14=75, MA15=76, MA16=77, MA17=78, MA18=79, MA19=81, MA20=82, MA21=83, MA22=84, MA23=85.

**Important limit:** the parts list and SWP00 pin table establish the devices and signal roles, but the searchable text extraction does not establish the exact IC20/IC21 CE/OE equations, address-bit split, byte/word strap, or IC22 output-to-ROM pin mapping. Those must come from a readable circuit-diagram trace or physical continuity measurements. Do not invent the select logic from the decoder part numbers alone.

## 1.1 IC20 organization versus the actual SWP00 data interface

The CS1x Service Manual's SWP00 LSI pin table is explicit: the Wave Memory Data Bus consists of **MD0–MD7 only**, eight input bits, on SWP00 pins 49 and 51–57. The Wave Memory Address Bus is MA0–MA23, 24 output bits, on pins 59–85 (with documented power/ground gaps). This is not the H8 host bus and must not be confused with the CS1x CPU's 16-bit D0–D15 bus.

The Macronix MX23C3210 datasheet offers two IC20 organizations:

| IC20 BYTE pin 33 | ROM organization | Active data outputs | Address organization | Compatibility with SWP00 MD0–MD7 |
|---|---|---|---|---|
| LOW | 4M × 8 byte mode | D0–D7; D8–D14 high impedance; pin 31 is A−1 | 22 byte-address bits (A−1 + A0–A20) | Width matches directly |
| HIGH | 2M × 16 word mode | D0–D15 | 21 word-address bits plus 16-bit data word | Needs a documented byte-lane route/selection: which byte reaches SWP00 MD0–MD7 and how it is chosen. A single connected lane is possible, but must be proven. |

This makes **byte mode the simplest direct-interface hypothesis**, but it does not prove the fitted board's BYTE strap. The service schematic must be traced from IC20 pin 33 and pin 31, through any inverter/buffer/multiplexer, before mode is promoted. A 16-bit mode must not be selected in software merely because the schematic OCR contains net labels WD0–WD15; those labels are not enough to prove that all 16 outputs are connected to SWP00, nor to identify a lane-reduction circuit.

The schematic's local `WA0–WA22` and `WD0–WD15` names are retained verbatim as *WAVE ROW net labels*. They are not yet equated to SWP00 MA0–MA23 / MD0–MD7 one-for-one. A valid reconciliation must account for:
- any upper-address lines used as chip-select or bank-decode inputs rather than ROM address pins;
- IC20's A−1 pin in byte mode;
- the 8-bit-only SWP00 MD input;
- IC21's separate 19-bit A0–A18 address and 8-bit D0–D7 output;
- the role, if any, of IC22 and the decoder IC9/IC12.

Implementation effect: `Cs1xMx23c3210Ic20Pinout` now records the eight-bit SWP00 constraint, byte-mode width compatibility and the fact that the word-mode byte-lane route/selection has not been identified. It does **not** set the board BYTE strap or change the runtime WaveBusMap.

Source: Yamaha CS1x Service Manual, SWP00 pin description, printed p.17 (PDF page 15), and DM circuit drawing, printed p.62 (PDF page 52): https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf. Macronix MX23C3210 datasheet P/N PM0247: https://www.alldatasheet.com/datasheet-pdf/pdf/74423/MCNIX/MX23C3210MC-12.html.

## 2. IC20 candidate binary: strong match, not a CS1x chip readback

The user's Library file `CS1x_WaveROM1_XR709A00_reference_candidate.bin` was fingerprinted directly:

- size: 4,194,304 bytes;
- CRC32: `4261C0BC`;
- SHA-1: `5286b933976f9e3a9ca82523b8d591b616cf9479`;
- SHA-256: `9756a9371d3c057b6fd7e1d6716c5e31fac9515356d056ab1ce651306a53ace9`.

I then concatenated the two actual MU50 Wave ROM files from the user's `mu50.zip` in MAME order (`xq057c0.ic18` followed by `xq058c0.ic19`). The resulting 4 MiB image is **byte-identical** to the CS1x candidate: same length, CRC32, SHA-1 and SHA-256, and a direct byte-for-byte equality check returned true. MAME's MU10 driver independently lists `xr709a0.ic11` with the same CRC/SHA-1 and describes it as the same MU10 wave data grouped into one ROM. This is no longer merely a CRC match against MU10: the candidate is verified to be exactly the uploaded MU50 4 MiB Wave ROM pair.

Because the CS1x service manual independently identifies IC20 as Yamaha XR709A00 / Macronix MX23C3210MC-12, the candidate is now a **high-confidence IC20 content candidate**. It remains not a physical readback of a CS1x IC20; only that final device-level identity is still unverified.

However, it is still a **reference candidate**, not a physical dump read from a CS1x board. A matching Yamaha part code and ROM CRC are strong corroboration, but they do not prove that every CS1x revision used an identical mask image.

## 3. IC21 remains the missing ROM

The service manual identifies IC21 as Yamaha XS291A00 / OKI MSM534021B, 4 Mbit (512 KiB), WAVE2. No independently checksum-verified dump for this exact device was identified in this pass.

Do not substitute the MU10 `xs289a0.ic07` merely because it is also a 512 KiB image: it has a different Yamaha code, and the MU10 archive labels it as a different ROM. Likewise, do not concatenate it with IC20 or treat it as the CS1x WAVE2 without a board-level identity check.

## 4. What this says about the address map

- SWP00 generates a 24-bit wave-memory address (MA0–MA23); this is a bus fact, not proof that every installed ROM decodes all 24 bits.
- IC20's 4 MiB x8 organization requires 22 byte-address bits in byte mode (or 21 word-address bits in word mode).
- IC21's 512 KiB capacity requires 19 byte-address bits in x8 organization.
- The remaining address space and any upper-bit bank/select logic must be explained by the actual IC20/IC21 CE/OE wiring and IC22 inverter path. A contiguous 4.5 MiB concatenation is not yet justified.
- The SWP00's DRAM pins are a separate interface; do not merge IC28 DRAM addresses with the mask-ROM address map.

## 5. Optional physical-board check from the service manual

If a working CS1x is available, the service manual provides a built-in **T8 WAVE ROM TEST**. Enter the test program by powering on while pressing `0`, then hold `-` and press `ENTER`. Use `PROGRAM+` / `PROGRAM-` to select test 08 and press `ENTER`; the display reports `08: WAVE ROM / OK` or `NG`.

This is a useful end-to-end read test of the WAVE ROM subsystem. It does **not** identify which physical chip failed, reveal the IC20/IC21 address windows, or provide a dump/hash. A passing T8 result supports that the installed Wave ROM path is readable; a failing result would justify checking IC20/IC21, IC22 and their select/address wiring before interpreting any software sample map.

## 6. Next verification gate

1. Obtain a readable DM circuit-diagram image or a physical DM-board photograph showing IC20, IC21, IC22 and the traces/pin numbers.
2. Trace SWP00 MA0–MA23 to the address pins of each ROM; note any swapped, omitted or inverted lines.
3. Trace IC20 and IC21 CE/OE and the IC22 inverter input/output. Record active polarity and any high-address decode.
4. Confirm IC20's byte/word mode strap from the physical pin connection; the MX23C3210 supports both 4M x 8 and 2M x 16.
5. Obtain a real IC21 XS291A00 dump and compare its CRC/SHA against any candidate before mapping its address range.

## Sources

- Yamaha CS1x Service Manual, SWP00 pin description, DM circuit diagram and parts list: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf
- Macronix MX23C3210 datasheet: https://www.alldatasheet.com/datasheet-pdf/pdf/74423/MCNIX/MX23C3210MC-12.html
- MAME MU10/MU50 driver declarations and ROM hashes: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu10.cpp and https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu50.cpp
