# QS300 H8/3002 SubCPU → SWP00 static register trace

**Evidence class:** static disassembly of the user-supplied QS300 SubCPU ROM, cross-checked against MAME's QS300 memory map and SWP00 register decoder. This is not a runtime capture and is not a CS1x firmware trace.

## ROM and disassembly provenance

- QS300 SubCPU ROM: xq056e0.ic09
- Capacity: 0x80000 bytes (512 KiB)
- CRC32: FF0ED0F9
- SHA-1: be80b5e7c701db708e435c2c825d562cf20a284e
- MAME declares this image with ROM_LOAD16_WORD_SWAP; the disassembler input was word-swapped accordingly.
- H8/3002 reset entry observed in the normalized image: 0x000116.

The static direct-call walk from that entry reached 409 functions, decoded 408, and counted 21,075 instruction lines. One path stopped conservatively at an unresolved branch near 0x0190F6. Three decoded functions contain the literal SWP00 base 0x200000: 0x00283E, 0x00642C, and 0x027676. This is a static code walk, not proof that every path executes on a real QS300.

## QS300 host map boundary

MAME maps the SWP00 registers at 0x200000–0x2007FF in the **QS300 SubCPU** address space. The QS300 also has a separate main H8/3002, CPU mailbox latches and separate RAM regions.

Do not copy this address into the CS1x host profile. The CS1x has one H8/3002 main CPU and a different candidate SWP00 window (0x400000–0x4007FF, still evidence-gated in this project). The reusable result here is the host-side register programming pattern and the shared SWP00 device semantics, not the QS300 board decoder or dual-CPU topology.

Source: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymqs300.cpp

## Directly decoded routines

### 1. SWP00 channel initialization — 0x00283E

The routine:

1. Writes 0x01 to host address 0x200000.
2. Clears a four-byte mask/working area at 0x611FA4.
3. Writes 0x01 to 0x20000E, 0x20000D and 0x20000C.
4. Iterates a channel index from 0 through 31.
5. Calculates ER2 = 0x200000 + 2 × channel.
6. Writes 0xFE at ER2 + 0x500, 0xFF at ER2 + 0x501, and 0xFF at ER2 + 0x5C0.

The MAME SWP00 decoder identifies these channel-relative register pairs as:
- 0x500 + 2 × channel: Decay Speed (AEG decay/release control);
- 0x501 + 2 × channel: Decay Level;
- 0x5C0 + 2 × channel: Global Level.

The byte values above are what the QS300 ROM writes during this initialization path. Their precise intended sound-state semantics should not be generalized to a CS1x factory preset without tracing the corresponding CS1x firmware.

### 2. Four-byte Key On mask commit — 0x00642C

This routine reads four pending bytes from 0x611FA4–0x611FA7 and writes them to the SWP00 global control registers:

| Host address | SWP00 register | Channel group |
|---:|---:|---|
| 0x200008 | 0x08 | channels 24–31 |
| 0x200009 | 0x09 | channels 16–23 |
| 0x20000A | 0x0A | channels 8–15 |
| 0x20000B | 0x0B | channels 0–7 |

The channel grouping is from the MAME SWP00 keyon_w<3..0> register implementation. The routine then clears the first pending mask byte. This is direct evidence that the QS300 host batches voice Key Ons into four eight-channel masks.

### 3. Byte and word register-write helpers — 0x027676, 0x02769E, 0x0276CE, 0x027702

- 0x027676 takes an offset and byte value, then writes the byte to 0x200000 + offset.
- 0x02769E writes a 16-bit value as two consecutive byte writes: high byte at the supplied offset, then low byte at offset + 1.
- 0x0276CE uses the same high/low write sequence while calling the surrounding lock/unlock helpers at 0x028E04 and 0x028E14.
- 0x027702 performs the two-byte write without that lock wrapper.

These are useful host-bus primitives for understanding how the H8 programs adjacent SWP00 registers. They do not, by themselves, identify the higher-level meaning of each argument or provide the full voice conversion routine.

## What this gives the CS1x project

Reusable device-level facts and tests:
- 32 physical SWP00 channels;
- per-channel two-byte host stride in the QS300 memory map;
- four global Key On mask registers with eight channel bits each;
- a host software pattern that initializes channel state and commits Key On masks;
- generic byte and adjacent high/low word writes.

Still missing:
- a complete QS300 sample/voice setup call path from Wave Number to the 24-bit SWP00 sample address;
- a QS300 firmware-derived full voice-control conversion table;
- any equivalent trace from the CS1x IC15 firmware or a physical CS1x bus capture.

MAME sources:
- QS300 machine/CPU maps and ROM declarations: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymqs300.cpp
- SWP00 register map, channel stride, Key On dispatch and streaming blocks: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp

**Important:** the QS300 driver's MACHINE_NOT_WORKING status describes the incompleteness of that MAME machine driver. It does not mean that the standalone SWP00 device model or the static register sequences above are unusable as research references.


## Direct AWM2 sample-to-channel register path

The deeper static trace is now documented separately in [QS300 AWM2 sample → SWP00 stream trace](QS300_AWM2_SAMPLE_TO_SWP00_STREAM_TRACE.md).

Key routines recovered from the same verified QS300 SubCPU image:
- 0x005C82: Wave Number pointer lookup and descriptor key-range scan.
- 0x00B81C: voice/element parameter orchestrator.
- 0x00B8BC: copies descriptor loop count, format byte and 24-bit sample address into staging RAM; applies element Address Offset to the **pre-loop sample count** only.
- 0x0097B6: writes the complete prepared AWM2 stream + voice-control register set to channelBase = 0x200000 + 2 × channel.
- 0x00B94A / 0x00991C: pitch preparation and final pitch-word conversion. The high-level correction path is partly unresolved; do not treat the base cents accumulator as the final pitch formula.

This resolves the main adapter contract: a QS300 host-specific preparation stage emits neutral sample/voice values, then the existing SWP00 device layer consumes the corresponding stream/control register writes. The CS1x board map and CS1x-specific parameter conversion remain separate.
