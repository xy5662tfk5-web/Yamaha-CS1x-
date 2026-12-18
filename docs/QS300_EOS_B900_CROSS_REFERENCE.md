# Yamaha QS300 / EOS B900 ROM archive — CS1x cross-reference

**User-supplied source:** qs300.zip  
**Archive size:** 4,286,165 bytes  
**Entries:** 6  
**Inspection date:** 2026-12-16  
**Purpose:** use QS300 ROMs as controlled Yamaha H8/3002 + SWP00 comparison material, without promoting them to CS1x ROMs.

## 1. Archive verification

All six archive entries match the MAME QS300/EOS B900 ROM declarations by filename, size, CRC32 and SHA-1:

| File | Size | MAME role | CRC32 | SHA-1 |
|---|---:|---|---|---|
| t6963c_0101.bin | 1 KiB | T6963C character-generator ROM | 547D118B | 0dd3e3acd3d47e6ece644c98c390fc86587373e9 |
| xq055e0.ic04 | 1 MiB | Main H8/3002 program ROM, offset 0 | ABDBCC1F | 998c3cd5b14d407cb0e1fcdea9a9f585cf73fe5a |
| xq056e0.ic09 | 512 KiB | Second H8/3002 program ROM (subcpu) | FF0ED0F9 | be80b5e7c701db708e435c2c825d562cf20a284e |
| xq057c0.ic10 | 2 MiB | SWP00 Wave ROM chip 1, offset 0 | D4ADBC7E | 32f653c7644d060f5a6d63a435ae3a7412386d92 |
| xq058c0.ic11 | 2 MiB | SWP00 Wave ROM chip 2, offset 2 MiB | 7B68F475 | adf68689b4842ec5bc9b0ea1bb99cf66d2dec4de |
| xq320e0.ic24 | 1 MiB | Main H8/3002 program ROM, offset 1 MiB | 5FE1A151 | 7e06716795fdd24e33a922f1f3fe77e6082a2abb |

The checksums above were computed from the uploaded archive. The same values are listed in the MAME QS300/EOS B900 ROM metadata. Sources:
- MAME QS300 driver source: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymqs300.cpp
- MAME QS300 ROM metadata: https://data.spludlow.co.uk/mame/machine/eosb900
- QS300 ROM listing: https://www.planetemu.net/en/rom/mame-roms-merged/qs300

## 2. Important discovery: QS300 Wave ROM pair is byte-identical to the MU10/MU50 4-MiB image

Concatenating the QS300 waveform files in the MAME order:
1. xq057c0.ic10 at offset 0x000000;
2. xq058c0.ic11 at offset 0x200000;

produces a 4-MiB region with:

| Digest | Result |
|---|---|
| CRC32 | 4261C0BC |
| SHA-1 | 5286b933976f9e3a9ca82523b8d591b616cf9479 |
| SHA-256 | 9756a9371d3c057b6fd7e1d6716c5e31fac9515356d056ab1ce651306a53ace9 |

This is an exact byte match to the MAME MU10 Wave ROM image xr709a0.ic11. The MAME QS300 driver explicitly comments that its two SWP00 ROMs are identical to the MU50 ROMs. Thus this archive independently confirms the same 4-MiB SWP00 reference image already held in the project.

**CS1x interpretation:** the result strengthens the existing IC20 reference candidate because CS1x IC20 is also listed as Yamaha XR709A00 / MX23C3210MC-12, 32 Mbit. It is still not a direct read from a physical CS1x IC20. The second CS1x Wave ROM IC21 (XS291A00 / MSM534021B, 512 KiB) is not included in this QS300 SWP00 pair.

## 3. QS300 host architecture according to MAME

The MAME driver describes QS300 and EOS B900 as a different, dual-H8 arrangement:

| Device | CPU / clock | Program ROM | Relevant mapping in the MAME driver |
|---|---|---|---|
| Main CPU | Hitachi H8/3002, 16 MHz | 2 MiB: xq055e0.ic04 + xq320e0.ic24 | Main ROM at 0x000000-0x1FFFFF; RAM at 0x200000-0x207FFF; mailbox at 0x420000; LCD controller at 0x440000; additional RAM at 0x600000-0x67FFFF with mirror |
| Sub CPU | Hitachi H8/3002, 16 MHz | 512 KiB: xq056e0.ic09 | Sub ROM at 0x000000-0x07FFFF; SWP00 host registers at 0x200000-0x2007FF; mailbox at 0x400000; RAM at 0x600000-0x61FFFF |
| Tone generator | Yamaha SWP00, 33.8688 MHz | 4 MiB from the two 2-MiB files above | SWP00 is attached to the **sub CPU** in the MAME address map |
| LCD controller | Toshiba T6963C | Separate 1-KiB character ROM | LCD memory is separately mapped |

This is the key reason the archive is useful: xq056e0.ic09 is a real 512-KiB H8/3002 program image from the CPU that the MAME driver maps directly to SWP00. It is therefore the best file in this archive for studying Yamaha's SWP00 host-register access code as a **cross-model reference**.

The MAME driver's mainmap() and submap() are useful address-map hypotheses for QS300. The driver currently declares QS300/EOS B900 as MACHINE_NOT_WORKING; these software mappings must not be misrepresented as a complete, verified electrical trace of either product.

## 4. Which QS300 files can help with CS1x?

| QS300 file | CS1x research value | Permitted interpretation |
|---|---|---|
| xq056e0.ic09 (subCPU H8/3002 firmware) | **High comparative value** | Disassemble and identify SWP00 register read/write routines, startup sequence, channel/register conventions and call structure. Every finding remains cross-model until checked against CS1x IC15 or hardware capture. |
| xq057c0.ic10 + xq058c0.ic11 (SWP00 Wave ROMs) | **High reference value** | Confirms the same 4-MiB waveform image already matched to MU10. Useful as the CS1x IC20 content candidate, not IC21. |
| xq055e0.ic04 + xq320e0.ic24 (main CPU ROMs) | Moderate comparative value | H8/3002 startup, panel, MIDI, mailbox and general board-control code. The QS300 main CPU does not directly map SWP00 in MAME; the subCPU does. Do not use these as CS1x IC15 firmware. |
| t6963c_0101.bin | Low value | LCD character glyphs for the QS300/EOS B900 display. Not CS1x sound or Wave ROM data. |
| xq320e0.ic24 alone | Limited | It is the second half of the QS300 2-MiB main program region, not the missing CS1x IC15. |

## 5. Hardware-model boundary — do not copy the QS300 map into CS1x

The CS1x target under development has one H8/3002 host CPU and a separate MKS2 keyboard controller, while the QS300 MAME driver describes two H8/3002 CPUs and places SWP00 on the second CPU.

Therefore:
- The QS300 subCPU firmware may reveal reusable SWP00 protocol routines, but it is not CS1x firmware.
- QS300 maps SWP00 at 0x200000-0x2007FF on its subCPU; the CS1x schematic evidence associates SWP00 with its own CPU /CS2 area and the current CS1x candidate is 0x400000-0x4007FF. Do not copy the QS300 base address.
- QS300's two 2-MiB Wave ROM chips are one 4-MiB SWP00 image. They do not document the CS1x's separate 512-KiB IC21, its CE/OE decode, or any CS1x-specific ROM boundary.
- QS300's second H8 firmware cannot replace the CS1x IC15 Main ROM or the separate CS1x keyboard-controller firmware.

## 6. Next concrete analysis target

Analyze xq056e0.ic09 first, not the QS300 main ROM pair. Its MAME subCPU mapping places SWP00 at 0x200000-0x2007FF, so the code to inspect is the controller firmware that owns this register window.

Recommended analysis sequence:
1. Preserve the archive and record the per-file hashes above.
2. Apply the MAME ROM_LOAD16_WORD_SWAP byte ordering to xq056e0.ic09 for H8 instruction decoding; compare the raw and transformed reset-vector interpretations before disassembling.
3. Follow reset-reachable code and direct callees. Locate writes to H8 port direction/chip-select registers and the code that accesses the SWP00 register window.
4. Identify the routines and data structures that write SWP00 registers. Keep offsets, write widths, ordering and initialization separate from any CS1x hypotheses.
5. Compare those patterns with a verified CS1x IC15 dump or instrument-side capture when available.

Do not commit the copyrighted ROM bytes to this repository. Store only hashes, derived analysis reports and code; keep local binary inputs under the user's control.

## 7. Repository tooling change

tools/audit_mu50_wave_rom_pair.py now accepts both MAME filename pairs:
- MU50: xq057c0.ic18 + xq058c0.ic19;
- QS300/EOS B900: xq057c0.ic10 + xq058c0.ic11.

The tool preserves the MAME address order, reports each chip hash, computes the combined 4-MiB hash and can optionally write an ordered local image without modifying the source ZIP. Its report continues to label the CS1x IC20 relationship as a candidate and explicitly states that IC21 is absent.
