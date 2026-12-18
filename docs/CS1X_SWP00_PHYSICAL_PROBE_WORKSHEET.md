# CS1x SWP00 Wave1 physical-probe worksheet

This worksheet is for a future measurement on an identified physical CS1x DM board. It is not firmware and does not access hardware by itself.

## Why Wave1 comes first

The project's 4-MiB Wave1 image is a high-confidence content reference for IC20 XR709A00, but it is not a readback from the user's CS1x board. A sparse physical read through the SWP00 port must match known bytes at several positions before we try the unknown IC21 range.

The modeled Wave ROM port exposes:
- Channel 31 (`0x1F`) address bytes at SWP00 offsets `0x63F`, `0x67E`, `0x67F`.
- Status at `0x002`.
- Data byte at `0x003`; the MAME model increments the sample address after a data read.

The real hardware command/busy handshake at `0x002` is not established. The probe format records status raw and does not ask the operator to write an undocumented command.

## 0. First, run Yamaha's built-in WAVE ROM self-test (no board probing required)

Before opening the instrument or connecting a programmer/logic analyzer, the service manual provides a read-only end-to-end check of the installed Wave ROM subsystem:

1. Turn the CS1x power OFF.
2. Turn power ON while pressing the numeric `[0]` key. Then press and hold `[-]`, followed by `[ENTER]`, as described in the service manual's Test Program entry procedure.
3. Confirm the display enters `Test Mode` and shows the numbered test list.
4. Use `[PROGRAM+]` / `[PROGRAM-]` to select `08: WAVE ROM`.
5. Press `[ENTER]` to execute T8. The test performs a read test of the WAVE ROMs.
6. Record the exact LCD result: `08: WAVE ROM / OK` or `08: WAVE ROM / NG`.

Important distinction: the service manual separately describes factory initialization as power-on while pressing `[7]`, then `[8]`, then `[9]`. **Do not use that initialization key sequence for this test.** The required T8 path begins with `[0]`, `[-]`, `[ENTER]`.

Interpretation:
- `OK` confirms the unit's own test routine could read the WAVE ROM subsystem under its normal firmware configuration. It does not identify individual IC20 vs IC21 contents, disclose their address windows, or provide a dump/hash.
- `NG` means the installed waveform-read path failed its firmware test. It does not prove which device failed: IC20, IC21, IC22, decoder/select wiring, power, or a bus connection could be involved.
- This is a service-mode diagnostic, not an operating procedure for everyday use. Exit the test program using the documented `[PERFORMANCE]` action after recording the result.

Please record the board revision/marking and exact T8 result if a physical CS1x is available. That single result will decide whether we continue first with the chip-select/address path or with the ROM contents.

Source: Yamaha CS1x Service Manual, Test Program entry and T8 WAVE ROM TEST, printed pp.28–29 / PDF pp.19–20: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=19

## 1. Record the physical board

Record the DM silkscreen/revision, assembly label, CS1x serial/region if visible, and top markings/orientation of IC11, IC18, IC20 and IC21. The service documentation has a DM suffix discrepancy, so the actual board markings matter.

For the H8 mode, the CS1x LSI pin table identifies IC11:
- Pin 75 = MD0
- Pin 76 = MD1
- Pin 77 = MD2

Record all three logic levels during reset release. The conventional mode code is written `MD2:MD1:MD0`: `011` = Mode 3 (initial 8-bit bus); `100` = Mode 4 (initial 16-bit bus).

Use a high-impedance probe and a board-safe measurement setup. Do not short adjacent package pins. Check voltage compatibility before connecting a logic analyzer; use a suitable 5-V-tolerant input or level interface where required.

## 2. Resolve Area-2 width and CPU byte stride

The H8/3002 Hardware Manual §6.3.3/Table 6-4 distinguishes:
- An 8-bit area uses the upper data lane D15–D8 for every byte address. Consecutive SWP00 register offsets therefore have CPU byte-address stride **1**.
- A 16-bit area uses both lanes; D15–D8 is valid on even byte addresses and D7–D0 on odd byte addresses. With SWP00 on the upper lane, its CPU byte-address stride is **2**.

For CS1x, the 8-bit Area-2 case (`ABWCR` bit `ABW2 = 1`) is the stronger hypothesis because SWP00 is an 8-bit host device on the upper lane. It is not measured yet. Record the actual post-initialization ABWCR Area-2 bit if available from a known-safe debugger or bus trace.

| Candidate | Stride | CPU address for SWP00 data port offset `0x003` |
|---|---:|---:|
| Area 2 is 8-bit | 1 | `0x400003` |
| Area 2 is 16-bit, upper lane | 2 | `0x400006` |

Do not infer the stride from MD2–MD0 alone: firmware can change ABWCR after reset.

## 3. Confirm that the CPU enables CS2

CS2 is on IC11 pin 91. H8 Port 8 DDR (`P8DDR`) controls whether CS2 is driven as an output. Its reset value is `0xF0`; CS2 is not enabled as an output by that reset value. Firmware must configure P8DDR bit 2 before the external SWP00 window can be selected.

`P8DDR` is write-only. Do not attempt an unsafe read-modify-write or blindly write a guessed byte to the live instrument. Record evidence from a firmware trace, maintained software shadow, or approved diagnostic environment that preserves the other Port 8 direction bits.

This is a prerequisite: a plausible `0x400000` window will not respond while CS2 remains an input.

## 4. Capture the sparse Wave1 vectors

Start from `CS1X_SWP00_WAVE1_CAPTURE_TEMPLATE.json`. Fill in board identity and strap fields, the measured mode and Area-2 ABWCR setting where known, `cpu_address_stride` (1 or 2 only after bus-width evidence), CPU register addresses, raw status byte, and one returned data byte for each of the 13 reference addresses.

For each sample address:
1. Write the high, middle and low address bytes to channel 31 through the verified SWP00 CPU window.
2. Read status offset `0x002` and record the raw byte.
3. Read data offset `0x003` once and record the returned byte.
4. Re-address before the next sparse vector; do not assume the status read or another access leaves the sample address unchanged unless hardware confirms it.

Do not issue a guessed write to the access-control latch. If the board does not return known Wave1 bytes with the read-only sequence, stop and characterize the hardware handshake before reading further.

## 5. Verify the capture

Run the committed verifier on the completed JSON:

```sh
python3 tools/verify_cs1x_wave1_probe_capture.py \
  CS1X_SWP00_WAVE1_CAPTURE.json \
  --reference-wave1 CS1x_WaveROM1_XR709A00_reference_candidate.bin \
  --json-out CS1X_SWP00_WAVE1_PROBE_REPORT.json
```

A passing sparse comparison proves only that these sampled addresses returned the expected reference bytes under the recorded setup. It does not prove the entire 4-MiB IC20 image, full CS2 decode, status-handshake semantics, or IC21.

Only after the sparse Wave1 bytes match should a diagnostic examine the boundary at `0x400000`. IC21's 512-KiB range remains a capacity-only address hypothesis until its CE/OE/address path is traced. A candidate IC21 readback must be repeated twice and both full 512-KiB SHA-256 values must match before it is promoted to a verified dump.
