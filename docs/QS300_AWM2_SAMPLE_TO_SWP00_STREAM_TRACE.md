# QS300 AWM2 sample → SWP00 stream and voice-register trace

**Evidence:** static H8/3002 disassembly of QS300 SubCPU ROM xq056e0.ic09 (CRC32 FF0ED0F9, SHA-1 be80b5e7c701db708e435c2c825d562cf20a284e), normalized with MAME's 16-bit word swap. Routine traces below are directly present in the supplied ROM. This is a QS300 host implementation, not a CS1x firmware trace.

## 1. Full data path

The QS300 code now provides the concrete chain:

1. A voice element's two Wave Number bytes select a descriptor group.
2. The H8 scans 16-byte descriptors until the current MIDI note matches the descriptor key range.
3. The selected descriptor pointer is stored at RAM 0x6115BA.
4. The parameter orchestrator 0x00B81C prepares pitch and other voice settings and calls sample conversion 0x00B8BC.
5. The register commit routine 0x0097B6 writes the prepared data into the selected SWP00 channel's register block.
6. Separate Key On mask code triggers the channel through one of four global registers.

This is the missing middle between the already extracted voice records/descriptors and the existing portable SWP00 stream/register APIs.

## 2. Wave Number selection — 0x005C82

Input: pointer to the QS300 voice element.

- Element byte 0 is shifted right by one; element byte 1 is combined to form the 14-bit Wave Number.
- The routine reads a 16-bit group offset from normalized SubCPU ROM address 0x43E98 + 2 × Wave Number.
- It adds descriptor base 0x3F748.
- Each descriptor is 16 bytes.
- It tests the current note in RAM 0x6115D2 against descriptor bytes +0x0E (low) and +0x0F & 0x7F (high).
- If the key is above the current descriptor high limit and byte +0x0F bit 7 is clear, the routine advances to the next descriptor (+0x10) and repeats.
- When a record is selected it stores its pointer at RAM 0x6115BA.

The loop therefore uses the high bit of descriptor byte +0x0F as a terminal-record marker, not as a MIDI key value.

## 3. Sample descriptor → stream staging — 0x00B8BC

The QS300 orchestrator 0x00B81C passes the active element pointer in ER1 and calls 0x00B8BC. This routine reads the selected descriptor through the pointer stored in RAM 0x6115BA.

| Descriptor byte(s) | Meaning confirmed by code | Runtime staging address |
|---|---|---|
| +0x04, +0x05 | 16-bit attack / pre-loop sample count | 0x611FA8, 0x611FA9 |
| +0x07, +0x08 | 16-bit loop sample count | 0x611FC2, 0x611FC3 |
| +0x09..+0x0B | 24-bit SWP00 waveform byte address, high/middle/low | 0x611FBC..0x611FBE |
| +0x0C | SWP00 sample format/control byte | 0x611FBB |

The element Address Offset is read from element bytes +0x4D and +0x4E (decimal offsets 77/78):

`addressOffset = ((element[0x4D] & 0x7F) << 7) | (element[0x4E] & 0x7F)`

The high byte is shifted right by one before being added to the low 7-bit value. The H8 subtracts this 14-bit count from the descriptor's attack/pre-loop count, clamps a negative result to zero, and stages the result at 0x611FA8/0x611FA9.

**Important correction:** QS300 Address Offset is not the sample ROM byte address and is not added to descriptor bytes +0x09..+0x0B. The actual 24-bit byte address is copied unchanged from the descriptor. Address Offset modifies the pre-loop sample count sent to the SWP00 stream.

This distinction must be preserved in the neutral AWM2 conversion layer.

## 4. Per-channel SWP00 register commit — 0x0097B6

The routine receives a SWP00 channel number in R0, doubles it, and forms the QS300 SubCPU target address:

`channelBase = 0x200000 + 2 × channel`

It then writes these prepared register values. The offset below is relative to channelBase. This matches MAME's QS300 map of the SWP00 0x000–0x7FF register aperture.

| Channel-relative offset | SWP00 register pair | QS300 staging source | Function |
|---:|---|---|---|
| 0x100–0x101 | 0x08/0x09 | fixed 0x80, 0x00 | initial phase |
| 0x140–0x141 | 0x0A/0x0B | 0x611FA8/A9 | pre-loop/start count |
| 0x400–0x401 | 0x20/0x21 | 0x611FAA/FAB | LPF information word, range-clamped |
| 0x440 | 0x22 | 0x611FAC | LPF speed |
| 0x441 | 0x23 | 0x611FAD/AE | LFO amplitude modulation bits combined |
| 0x480–0x481 | 0x24/0x25 | 0x611FAF/B0 | LFO speed / frequency modulation |
| 0x4C0–0x4C1 | 0x26/0x27 | 0x611FB1 | attack speed / attack level |
| 0x500–0x501 | 0x28/0x29 | 0x611FB3/B4 | decay speed / decay level |
| 0x540–0x541 | 0x2A/0x2B | 0x611FB5/B6 | reverb send / dry level |
| 0x580–0x581 | 0x2C/0x2D | 0x611FB7/B8 | chorus / variation send |
| 0x5C0–0x5C1 | 0x2E/0x2F | 0x611FB9/BA | global level / pan |
| 0x600 | 0x30 | 0x611FBB | sample format/control |
| 0x601, 0x640, 0x641 | 0x31–0x33 | 0x611FBC..BE | sample address high/middle/low |
| 0x680–0x681 | 0x34/0x35 | 0x611FC0/C1 | pitch word |
| 0x6C0–0x6C1 | 0x36/0x37 | 0x611FC2/C3 | loop sample count |

The 0x20/0x21 word is range-clamped before commit: the lower 11 bits are capped at 0x7C0 while upper control bits are preserved. For AEG attack, the high bit of staging byte 0x611FB1 selects the register mode: one path writes attack speed with bit 7 set and attack level 0xFF; the other clears bit 7 and writes attack level 0.

The table documents the **final QS300 register assignment**. It does not claim that every staging byte's source curve has already been reconstructed.

## 5. Pitch preparation — 0x00B94A and 0x00991C

The orchestrator 0x00B81C calls 0x00B94A before the sample/register commit.

The directly decoded initial pitch accumulator is:

`(currentNote - descriptor[1]) × 100 + sign_extend_8(descriptor[2])`

where currentNote is read from RAM 0x6115D2 and the selected descriptor pointer is 0x6115BA.

The routine then adds model/part/element-dependent offsets, including:
- a branch using RAM 0x60FDC6 or an object at 0x6115B6;
- the active element's byte at offset +0x10, centred around 0x40;
- a further signed part offset from RAM 0x6115D6;
- additional tuning and voice-mode corrections through helper calls 0x005E16, 0x00537C and 0x00B3A2.

It stores an intermediate pitch amount at element/object offset +0x14 and calls 0x00991C. That function combines additional object fields and invokes a conversion helper at 0x009B14 before writing the final 16-bit SWP00 pitch word into 0x611FC0/0x611FC1.

The exact final cents-to-word lookup and all mode branches are not yet fully resolved. Therefore the accumulator above is a confirmed starting formula, not a complete pitch converter. The existing generic SWP00 pitch encoder can implement the device mathematics, but a faithful QS300 profile still needs the firmware's final calibration and lookup path.

## 6. Voice parameter orchestration — 0x00B81C and 0x00B19A

Routine 0x00B81C is the broad initial AWM2 element setup sequence. It calls:
- 0x00B94A — pitch preparation;
- 0x0129D4, 0x00BBA4, 0x00BCE0 — further voice/control preparation;
- 0x00B8BC — descriptor-to-stream staging;
- 0x00BA82, 0x00BC08, 0x00BCAE, 0x00BB0A and 0x01270A — additional voice setup.

Routine 0x00B19A is a related element/control path; it calls filter/LFO/level helpers, calls 0x00B21E to copy a precomputed stream tuple from another runtime object to the same staging bytes, and prepares the attack-level mode byte.

These call sequences are useful targets for subsequent parameter tracing. Do not assign undocumented helper inputs to exact CS1x parameter semantics.

## 7. How this maps to the portable CS1x project

Existing neutral types are already close to the hardware transaction:

- `Awm2SampleRecord` stores the 24-bit loop anchor, encoded byte span, pre-loop samples, loop samples and complete format-control byte.
- `encodeSwp00SampleRegisterWrites()` creates the eight stream writes (start, format, address, loop) after the evidence-aware read-footprint validator.
- `Awm2VoiceZone` stores key/velocity range, root pitch, sample ID and a separate 16-byte SWP00 voice-control profile.
- `Awm2VoicePlaybackPlan` combines stream values and pitch.
- `Swp00VoiceDispatcher` allocates channels and sends Key On/Note Off through the shared SWP00 core.

Therefore the QS300 adapter should **not** create a second audio engine or write SWP00 registers directly from the QS300 parser. Instead it should:
1. Parse QS300 Voice Common/Element blocks.
2. Resolve the selected Wave Number and key to the QS300 descriptor record.
3. Apply the element Address Offset to the descriptor's pre-loop count exactly as routine 0x00B8BC does.
4. Convert the descriptor into the neutral `Awm2SampleRecord`.
5. Convert QS300 pitch and control values into a model-tagged `Awm2VoiceZone`/voice-control profile.
6. Pass the prepared plan to the same `Swp00VoiceDispatcher` and SWP00 renderer.

The common SWP00 mechanism is reused; QS300's model-specific pitch/AEG/FEG/LFO/mixer conversions remain in a separate QS300 profile.

## 8. Evidence boundary

- QS300 SubCPU register writes are proven for the supplied QS300 ROM fingerprint and MAME's mapped SWP00 device.
- Descriptor group lookup and selected descriptor semantics are proven by the QS300 routine at 0x005C82.
- Pre-loop adjustment, loop count, format byte and 24-bit sample address copying are proven by 0x00B8BC.
- The final per-channel write map is proven by 0x0097B6.
- Final pitch calibration and the full source curves for each voice-control register are not yet fully reconstructed.
- None of these QS300 host RAM addresses or final values should be copied into CS1x firmware state. The CS1x adapter must call the same neutral sample/voice APIs after its own selectors, address maps and control mappings are recovered.

## Sources

- MAME QS300 main/sub CPU map and ROM declarations: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymqs300.cpp
- MAME SWP00 register decoder and sample streaming block: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp
- Official Yamaha QS300 Sound Lists and MIDI Data: https://data.yamaha.com/files/download/other_assets/6/320956/QS300E2.pdf


### Pitch curve table decoded at 0x2D99A

The QS300 SubCPU uses a 1,201-word big-endian table at normalized ROM address 0x2D99A inside its 0x009B14 cents-to-pitch conversion. The table has:
- 1,201 entries for fractional octave positions 0–1,200 cents;
- first word 0x0800 and final word 0x0400;
- 999 distinct values;
- SHA-256 827a7952c5ae7f22cdcd0c6e2c8ee6be13ad1ca68014796f257d8d1a4a60cac8.

A complete value-by-value audit against the normalized QS300 SubCPU ROM finds that every entry is exactly:

`round(2048 × 2^(-index / 1200))`

Thus the lookup's mantissa curve can be reproduced mathematically without embedding or redistributing the ROM table. Routine 0x009B14 divides the signed cents input into octave quotient and 0–1,200-cent remainder, obtains the matching mantissa, applies the firmware's exponent normalization and mode-dependent positive-octave bound, and packs the result into the 16-bit SWP00 pitch word.

This recovers the mathematical cents-to-mantissa curve. It does not eliminate the model-specific voice/part tuning additions performed before 0x009B14, nor does this note claim that CS1x uses the same host-side calibration path.

### ROM-extractor integration status

The AWM2 extractor now reads the 1,201-word pitch curve from the same normalized `xq056e0.ic09` image as the descriptor directory. It verifies the table SHA-256 and checks every entry against `round(2048 × 2^(-cents / 1200))`. The full QS300 ROM-set audit also attaches this pitch result to its JSON when it has reconstructed a full-size SubCPU region, and full-set RuntimeBundle generation carries it into the bundle manifest.

Confirmed from the supplied QS300 ZIP:
- normalized SubCPU address: `0x2D99A`;
- first entry / 0 cents: `0x0800`;
- final entry / 1,200 cents: `0x0400`;
- 1,201 entries, 999 unique words;
- table SHA-256: `827a7952c5ae7f22cdcd0c6e2c8ee6be13ad1ca68014796f257d8d1a4a60cac8`.

The shared SWP00 pitch word `0x0800` is therefore supported as the neutral pitch coefficient, rather than an arbitrary placeholder. Do not remove the model-specific caveat: the complete QS300 H8 pitch path still includes voice/part tuning accumulation and mode/exponent bounds before the final two-byte register write. Those branches have not yet been ported into the shared runtime.
