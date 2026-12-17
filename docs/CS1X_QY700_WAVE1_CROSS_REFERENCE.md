# QY700 as a Wave1 / SWP00 cross-model reference

## Purpose and evidence scope

The QY700 is a useful comparator for the **common SWP00 + 32-Mbit Wave1 component family** because its service manual identifies the same SWP00 part used in CS1x and the same Yamaha/ROM part fitted as CS1x IC20. It is not a CS1x board and its schematic nets or address decode must not be transplanted into CS1x.

## Component comparison

| Function | CS1x | QY700 | What the comparison establishes |
|---|---|---|---|
| SWP00 | IC18, TC170C120SF-003 | IC30, TC170C120SF-003 | Same SWP00 device marking |
| 32-Mbit Wave1 ROM | IC20, MX23C3210MC-12, Yamaha XR709A00 | IC32, MX23C3210MC-12, Yamaha XR709A00 | Same ROM part/Yamaha part number for the common Wave1 component |
| Wave2 ROM | IC21, 4-Mbit / 512-KiB MSM534021B, Yamaha XS291A00 | No separate WAVE2 ROM listed | QY700 cannot supply CS1x IC21 bytes or prove its decode |
| DM board | XR669 revision family (suffix discrepancy remains) | XR922B0 | Different board design; board nets are not interchangeable |

## SWP00 pin-interface cross-check

The QY700 SWP00 LSI pin table independently assigns:
- Wave memory data input MD0–MD7: eight input bits (pin 49 and pins 51–57).
- Wave memory address output MA0–MA23: twenty-four output bits (pins 59–85 with power/ground gaps).

This matches the CS1x SWP00 pin table and supports the shared 24-bit-address / 8-bit-data interface as a common SWP00 device property. It does not prove the local QY700 or CS1x board-level net names.

## QY700 ROM organization caution

The QY700 DM schematic describes its waveform device as `ROM-32M (8/16)`, and the parts list identifies it as MX23C3210MC-12. This is consistent with the memory's selectable byte/word organizations. However, the retrieved schematic text does not expose a confirmed logic level at the ROM BYTE pin. Therefore:
- The QY700 manual corroborates the same 32-Mbit ROM family and SWP00 interface.
- It does not prove QY700's fitted BYTE strap from the text extraction.
- It does not prove the CS1x IC20 BYTE strap.
- It does not identify a word-mode byte-lane selector or any IC22 function in CS1x.

## Public QY700 ROM-package check

A current QY700 preservation page lists a downloadable ROM pack with **four program EPROM images only**: IC12 side 1/2 and IC13 side 1/2, each 512 KiB 27C040. The page explicitly labels these as Program ROM v1.10; it does not list the 32-Mbit Wave ROM IC32 in the download. Thus this public archive is not a Wave1 or Wave2 dump and does not close the IC20/IC21 gap.

Source: Analog Polyphonic QY700 ROM inventory, lines 58–82: https://analogpolyphonic.com/yamaha-qy700

## What can and cannot transfer to CS1x

| Item | Transfer status | Reason |
|---|---|---|
| SWP00 part identity and package-side MA/MD width | Component-level corroboration | Same TC170C120SF-003 and same signal widths in both manuals |
| IC20/IC32 mask-ROM part identity and capacity | Component-level corroboration | Same MX23C3210MC-12 / XR709A00 part |
| Byte-matched 4-MiB Wave1 content candidate | Content candidate only | The existing MU50/MU10 reference image matches XR709A00 identity, but is not a physical CS1x IC20 readback |
| QY700 address decode / chip-select equations | Not transferable | QY700 has a different H8 host, DM revision, memory inventory and board routing |
| IC21 address window or image | Not transferable | QY700 does not list the CS1x 4-Mbit Wave2 device |
| IC22 function or CE/OE inversion | Not transferable | The QY700 inverter component set/designators differ; no CS1x IC22 endpoint evidence is created |

## Code representation

`include/cs1x/cs1x_wave1_qy700_comparison.hpp` records this cross-model evidence and explicit non-transfer flags. Its CTest target `cs1x_wave1_qy700_comparison_test` asserts that the QY700 reference cannot authenticate a physical CS1x IC20 dump, cannot supply IC21 data, and cannot enable a production CS1x address map.

## Sources

- QY700 Service Manual, specification/block diagram and DM circuit/parts list, printed p.76 / PDF page 75: https://medias.audiofanzine.com/files/qy700-service-manual-481770.pdf#page=75
- QY700 Service Manual, DM board component/pattern-side identification and board revision XR922B0, printed p.72 / PDF page 71: https://medias.audiofanzine.com/files/qy700-service-manual-481770.pdf#page=76
- CS1x Service Manual, DM circuit/parts list, printed p.62 / PDF page 52: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=52
