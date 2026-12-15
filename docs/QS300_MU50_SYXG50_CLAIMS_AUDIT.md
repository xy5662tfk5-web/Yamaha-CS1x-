# QS300 / MU50 / S-YXG50 Claims Audit for CS1x Development

**Date:** 2026-12-16  
**Branch:** `feature/cs1x-au-plugin`

This document audits claims supplied in a search-engine summary against the current MAME source, the QS300 ROM set inventory, the CS1x service manual, and the S-YXG50 maintainer's own page. It is a cross-model research note; it does not redefine the CS1x hardware architecture.

## 1. QS300 MAME ROM set

The current MAME QS300 driver declares six ROM images:

| File | Declared role | Size |
|---|---|---:|
| `t6963c_0101.bin` | LCD character-generator ROM | 1 KiB |
| `xq055e0.ic04` | Main H8 program, first half | 1 MiB |
| `xq320e0.ic24` | Main H8 program, second half | 1 MiB |
| `xq056e0.ic09` | Second H8 program (subCPU) | 512 KiB |
| `xq057c0.ic10` | SWP00 Wave ROM, offset 0 | 2 MiB |
| `xq058c0.ic11` | SWP00 Wave ROM, offset 2 MiB | 2 MiB |

Declared image data totals 6,816,768 bytes (6.5 MiB + 1 KiB) before ZIP compression. The MAME merged archive listing reports six files and 4.09 MB compressed. The search summary's approximate 28-MB uncompressed figure is not supported by the current MAME ROM declarations: the SWP00 wave region is exactly 4 MiB, not 28 MiB.

MAME source:
- https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymqs300.cpp
- Archive inventory: https://www.planetemu.net/en/rom/mame-roms-merged/qs300

The set is complete relative to the ROM images declared in the current MAME driver. This is not proof that every production board revision or optional peripheral ROM is represented.

## 2. What MAME currently emulates for QS300

The current `ymqs300.cpp` source configures:
- two Hitachi H8/3002 CPUs at 16 MHz;
- a Yamaha SWP00 device with stereo outputs;
- LCD controller;
- MIDI input/output connections;
- the six ROM images listed above.

However, both QS300 and EOS B900 are registered with `MACHINE_NOT_WORKING`. The driver maps SWP00 into the **subCPU** address space at `0x200000–0x2007FF`; the two H8 CPUs communicate using mailbox/latch logic.

Interpretation: the machine-level emulation is unfinished. The status flag does not, by itself, prove that the SWP00 device produces absolutely no audio. Conversely, the presence of a SWP00 device and MIDI wiring does not establish a fully working QS300 emulation. Google’s phrasing that it is not a finished playable emulator is directionally right; a stronger claim that it cannot produce any sound would need a direct run test.

## 3. Strong verified relationship: QS300 and MU50 Wave ROM

The current MAME source explicitly comments that the QS300 4-MiB SWP00 wave ROM is identical to the MU50 ROM pair:

- QS300: `xq057c0.ic10` + `xq058c0.ic11`
- MU50: `xq057c0.ic18` + `xq058c0.ic19`

The two ordered pairs use identical per-chip CRC/SHA-1 values. The MU50 driver separately comments that its pair is identical to the DB50XG ROMs. The archive submitted for this project independently matched those hashes.

This gives a well-supported cross-model equivalence for the **4-MiB waveform image** across QS300, MU50 and DB50XG as represented by MAME. It does not mean that their CPU firmware, voice programs, register maps, effects configuration or complete sound behavior are identical.

## 4. What transfers to the CS1x — and what does not

The CS1x service manual identifies:
- IC11: HD6413002FP16 H8/3002 CPU;
- IC15: 8-Mbit Main ROM;
- IC18: Yamaha SWP00 (TC170C1205F-003);
- IC20: 32-Mbit (4-MiB) Wave ROM 1, part XR709A00;
- IC21: 4-Mbit (512-KiB) Wave ROM 2, part XS291A00.

Therefore the QS300/MU50 shared 4-MiB wave image is a valuable **candidate for comparison with CS1x IC20**, because the CS1x IC20 marking belongs to the XR709A00 family already noted in the project inventory. It is still not a physical CS1x IC20 readback. No QS300 ROM image supplies the separate 512-KiB CS1x IC21.

The board topologies are different:
- QS300 MAME: two H8/3002 CPUs; SWP00 hosted by the subCPU; QS300 SWP00 window at `0x200000–0x2007FF`.
- CS1x: one H8/3002 main CPU plus a separate MKS2 keyboard controller; SWP00 is connected to the CS1x H8 /CS2 interface. The project's current CS1x address candidate is `0x400000–0x4007FF`, pending full physical decode verification.

Do not copy QS300's CPU count, firmware, mailbox scheme, or `0x200000` SWP00 mapping into the CS1x driver. The QS300 subCPU ROM is useful as a comparative software example for SWP00 register transactions, not as CS1x firmware.

## 5. MU50 under MAME

The current MAME `ymmu50.cpp` driver configures:
- H8/3003 CPU;
- SWP00 with stereo output;
- MIDI input and output handlers;
- the 4-MiB wave ROM pair shared with DB50XG and QS300.

The MAME machine database reports the MU50 driver as good/runnable. This makes MAME MU50 the more mature existing system-level reference for SWP00 playback and MIDI routing.

However, "fully working" should not be interpreted as bit-perfect in every case. For example, MAME issue #14007 reports audible noise and attack artifacts with selected MIDI material in MAME 0.278. That report does not negate the generally good driver status, but it shows that there are still edge cases worth checking against a hardware or trusted reference render.

References:
- https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu50.cpp
- https://github.com/mamedev/mame/issues/14007
- https://www.arcade-museum.com/tech-center/machine/mu50

## 6. S-YXG50: useful comparator, not a CS1x plugin

The S-YXG50 maintainer describes the portable build as a Windows VSTi and says it contains the official 4-MiB wavetable data embedded in the DLL resources (or supplied through external `SXGBIN41.TBL` / `SXGWAVE4.TBL` files). The author also states that the portable patch does not alter synthesis and was tested to be bit-identical to the original S-YXG50 output for the same settings.

What this supports:
- it is a useful software XG sound reference;
- the official 4-MiB wavetable is accessible for analysis in principle;
- the portable VSTi is not an AU build and the page documents Windows use.

What the source does **not** support:
- that the S-YXG50 waveform data is byte-identical to the CS1x IC20+IC21 contents;
- that the CS1x and S-YXG50 use identical voice parameter maps or performance behavior;
- that its samples are "8-bit compressed" or lower quality for that reason.

No sample-bit-depth conclusion should be stated without inspecting the actual wavetable format or a verified decoded dump. The 4-MiB S-YXG50 wavetable and the QS300/MU50 ROM pair should be compared by extracting and hashing the actual data, not by relying on product-family labels.

Reference: https://veg.by/en/projects/syxg50/

## 7. Kontakt QS300 sample-library claim

A third-party listing for "BL Sounds – Yamaha QS 300" describes a Kontakt NKI library in 16-bit/44.1-kHz stereo. A Kontakt library is a sampled playback instrument, not a firmware/ROM-level emulator. The listing alone does not establish that the patches are unique to QS300, nor that the recordings reproduce every original voice, velocity zone, element switch, controller response or effect path.

It may be useful as an audio/patch reference if a legitimate copy and provenance are available. It must not be used as proof of the CS1x AWM2 map or as a substitute for the SWP00 engine.

## 8. Engineering decision for this CS1x project

Prioritize the sources in this order:

1. **Reuse and inspect MAME's SWP00 implementation** as the sound-chip core, while keeping a CS1x-specific host interface and board model.
2. **Use the confirmed QS300/MU50 4-MiB wave image as a candidate IC20 comparison fixture.** Keep a provenance flag: cross-model match, not direct CS1x dump.
3. **Use the QS300 subCPU ROM only to study SWP00 register programming sequences.** Translate concepts only after comparing with CS1x schematics or direct captures.
4. **Keep IC21 and CS1x firmware as separate blocking evidence.** Neither the QS300 set nor the S-YXG50 page fills those gaps.
5. Use MU50 MAME and S-YXG50 renders as reference outputs, not as a replacement architecture for CS1x.

The target remains a CS1x-faithful emulation: CS1x main CPU/keyboard behavior, its own Performance and Multi modes, its own wave-ROM map (including IC21), and its own SWP00 host programming.
