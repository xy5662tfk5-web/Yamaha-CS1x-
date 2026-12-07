# MU50 v1.05 H8 to SWP00 register trace (cross-model reference)

**Scope:** static disassembly of the user-supplied Yamaha MU50 v1.05 xr174c0.ic7 (512 KiB, CRC32 902520A4, SHA-1 9ca892920598f9fdf08544dac4c0e54e7d46ee3c). This is not CS1x firmware and is not a verified CS1x conversion profile.

## Result

The MU50 firmware contains a directly traceable register-commit routine at **0x04CE92**. It accepts a voice/channel number in R0, forms the channel's SWP00 register window at 0x400000 + 2 × channel, and writes prepared parameter bytes held in RAM around 0x20B4CC..0x20B4E7. Four voice setup paths call this routine: 0x023066, 0x02319C, 0x023BDE, and 0x023CFC. The last path invokes it for two channel/element entries and subsequently writes Key On masks at 0x400008..0x40000B.

A separate voice-preparation function, **0x04A0A6**, calls helpers that derive filter, LFO, gain, pitch and effects fields before copying those values to the SWP00 register window. A static direct-call walk from reset entry 0x008C7A reached 629 distinct function entries; 628 decoded successfully, while one entry (0x03BECA) stopped at an unresolved branch and remains unresolved.

## Channel register map observed in the host firmware

The MAME SWP00 register decoder uses a two-byte per-channel stride. The H8 code accesses the same offsets as 0x400000 + offset + 2 × channel.

| SWP00 relative offset | Register pair | Meaning in SWP00 model | MU50 host-side source used by 0x04CE92 |
|---:|---|---|---|
| 0x100–0x101 | 0x08/0x09 | Phase | Explicit reset values 0x80, 0x00 |
| 0x140–0x141 | 0x0A/0x0B | Sample start | RAM 0x20B4CC, 0x20B4CD |
| 0x400–0x401 | 0x20/0x21 | LPF information | Word at 0x20B4CE, with a bounds clamp |
| 0x440–0x441 | 0x22/0x23 | LPF speed / LFO amplitude modulation | 0x20B4D0; 0x20B4D1 plus masked high bits from 0x20B4D2 |
| 0x480–0x481 | 0x24/0x25 | LFO speed / LFO frequency modulation | 0x20B4D3, 0x20B4D4 |
| 0x4C0–0x4C1 | 0x26/0x27 | Attack speed / attack level | 0x20B4D5 plus sign/trigger handling; second byte set to 0x00 or 0xFF |
| 0x500–0x501 | 0x28/0x29 | Decay speed / decay level | 0x20B4D7, 0x20B4D8 |
| 0x540–0x541 | 0x2A/0x2B | Reverb send / dry level | 0x20B4D9, 0x20B4DA |
| 0x580–0x581 | 0x2C/0x2D | Chorus send / variation send | 0x20B4DB, 0x20B4DC |
| 0x5C0–0x5C1 | 0x2E/0x2F | Global level / pan | 0x20B4DD, 0x20B4DE |
| 0x600–0x601 | 0x30/0x31 | Sample format / sample address high | 0x20B4DF, 0x20B4E0 |
| 0x640–0x641 | 0x32/0x33 | Sample address middle / low | 0x20B4E1, 0x20B4E2 |
| 0x680–0x681 | 0x34/0x35 | Pitch high / low | 0x20B4E4, 0x20B4E5 |
| 0x6C0–0x6C1 | 0x36/0x37 | Loop high / low | 0x20B4E6, 0x20B4E7 |

This combines the H8 writes with the SWP00 register switch in the MAME-derived src/swp00.cpp. It records the MU50 v1.05 host's RAM-to-register staging relationship. 0x20B4D6 and 0x20B4E3 are not written by this particular commit routine and remain unmapped here.

## Important routines

| H8 address | Static evidence | Current interpretation / boundary |
|---:|---|---|
| 0x049D72 | Sets SWP00 global control offset 0x00; loops over 32 channels, clears decay registers 0x500/0x501 and 0x5C0 | Channel-state initialization helper; exact high-level mode name not established |
| 0x03A6AE | Calls 0x049D72, writes defaults across the 32-channel register space including phase/start, filter, LFO, envelope, sends, sample/pitch/loop groups | Broad SWP00 channel initialization path |
| 0x049DCE | Cycles a 0..31 channel index, calls 0x04A0A6, accesses SWP00 state at 0x400001, and manages per-channel state bytes | Channel service/dispatch candidate; no exact scheduler contract is claimed |
| 0x04A0A6 | Calls 0x04B264, 0x04B78A, 0x04C3D2, 0x04C896, 0x04CDEA; prepares values such as pitch, filter, LFO, level, pan and sends | Main per-voice preparation/transfer path |
| 0x04CE92 | Copies the 0x20B4CC..0x20B4E7 staging fields into the per-channel SWP00 register window | Best current anchor for the MU50 channel register layout |
| 0x04349E | Generic helper stores a byte to 0x400000 + R0 using the value in R1L | Generic SWP00 byte-write helper; caller context required to assign semantics |
| 0x023CFC | Calls 0x04CE92 for two channel values and writes Key On bytes from 0x20B4C8..0x20B4CB to 0x400008..0x40000B | Paired-channel/element start path candidate |
| 0x024820, 0x024892, 0x024906 | Writes 0xFE/0xFF to Decay Speed/Level (0x500/0x501) and changes voice-state fields | Note-release/voice-stop helpers; full state machine needs more caller tracing |

## Conversion helpers reached from 0x04A0A6

- 0x04B264 writes 0x20B4DD, later committed to Global Level (0x5C0). It combines voice data and runtime fields; exact scaling inputs need more tracing before its curve can be reused.
- 0x04B78A modifies the filter-related word at 0x20B4CE, committed to LPF information (0x400/0x401). It preserves low control bits and clamps the calculated value.
- 0x04C3D2 writes 0x20B4D1..D3, later committed to the LFO modulation/speed pair (0x441, 0x480).
- 0x04C896 derives pan and effect-send staging values (0x20B4DA..DE), later committed to Reverb/Dry/Chorus/Variation/Global Level/Pan. It has mode- and part-dependent branches; no single universal curve is inferred.
- 0x04CDEA computes the pitch word staged at 0x20B4E4, later committed to SWP00 pitch (0x680/0x681).

These are ROM address and data-flow observations, not a finished formula catalogue. Each branch, voice-record offset, table and mode flag must be traced before transferring numerical conversions into the CS1x engine.

## Reproducible tooling

The repository includes tools/h8_callgraph.py, which repeatedly invokes the verified H8 disassembler, expands only direct in-ROM calls, and writes a local assembly listing plus a JSON summary:

    python3 tools/h8_callgraph.py \
      --disassembler ./tools/cs1x-h8-disasm/target/release/cs1x-h8-firmware-disasm \
      --firmware /path/to/xr174c0.ic7 \
      --entry 0x8C7A \
      --assembly mu50-v105-callgraph.asm \
      --summary mu50-v105-callgraph.json

The firmware is not copied to Git or included in the generated summary. The H8 disassembler checks the input fingerprint before decoding. Five Python tests cover call-target filtering, SWP literal detection, summary output and decoder failures.

## Fidelity boundary

The MU50 host is H8/3003; the CS1x service manual identifies an H8/3002. These are related H8/300H-family processors, but that does not establish identical firmware, register staging, voice structures or mode behavior. Use these findings as a cross-model reverse-engineering lead, not to enable DumpVerified CS1x voice profiles. A CS1x firmware dump or controlled hardware capture is still needed to promote a mapping to CS1x-specific evidence.

## Sources

- MAME SWP00 register decoder: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp
- MAME Yamaha MU50 host/ROM declaration: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu50.cpp
- H8 decoder used by the tool: https://github.com/MattJackson/h8-asm


## Helper-level trace refinement — 2026-12-07

The following details were checked against the normalized v1.05 H8 disassembly, not inferred from SWP00 register names alone.

### LPF/cutoff path: 0x04B78A and 0x04B898

- The helper at 0x04B78A reads voice-record fields at offsets 25, 33 and 74 and consults the current part/performance context through pointers at 0x20B49C / 0x20B4A8. Field 74 selects a separate mode path.
- The helper at 0x04B898 sign-extends voice byte +79, subtracts 0x40, takes the magnitude of that delta, multiplies by 0x24 (36), and chooses a complementary scale: (0x80 - voice byte +73) for non-negative delta, or voice byte +73 for negative delta. It divides by 0x0200 and returns a non-negative correction magnitude. The caller subtracts that magnitude from its note-dependent filter amount.
- The caller clamps a derived cutoff amount at zero, applies a 0..0x1f range, shifts it left three places and masks it with 0xF8. It merges those high five bits into RAM word 0x20B4CE while retaining the low three pre-existing control bits.
- Register-commit routine 0x04CE92 later writes this RAM word to SWP00 channel offsets 0x400/0x401 (register pair 0x20/0x21).

This proves a five-bit cutoff field with preserved low control bits in the MU50 path. It does not yet provide the CS1x Data List-to-register curve, and the +73/+79 offsets are MU50 internal voice-record fields, not direct Yamaha CS1x SysEx byte offsets.

### Pitch path: 0x04CDEA and 0x04CE1C

- 0x04CDEA builds a signed pitch-related word from 16-bit fields at offsets 252 and 200 of one input structure, plus a 16-bit field at offset 20 of another. It also reads a control byte at offset 146 and calls 0x04CE1C.
- 0x04CE1C uses the constant 0x04B0 (1200 decimal) as its octave/cents normalization divisor. The positive-input branch divides by 1200, increments the octave quotient, and forms a lookup index of 1200 minus the remainder. The negative-input branch divides the absolute value, negates the quotient, and uses the remainder directly as the lookup index.
- The word lookup instruction is indexed addressing, not an absolute 0x10100 address: it reads from **0x00000100 + 2 × index**. The table contains 1,201 big-endian 16-bit words in the interval [0x00000100, 0x00000A62). An audit of the exact v1.05 ROM finds values descending monotonically from 0x0800 (index 0) to 0x0400 (index 1200), with 999 distinct values. The extracted table byte range has SHA-256 827a7952c5ae7f22cdcd0c6e2c8ee6be13ad1ca68014796f257d8d1a4a60cac8. The table itself remains local analysis data and is not copied into the repository.
- After the lookup, the helper normalizes negative octave values down to the -8 boundary, limits the positive exponent range to +7 (or +3 for the register-format class selected by the input type bits), rotates the quotient into the high nibble, masks with 0xF000, and ORs in the lookup word.
- 0x04CDEA stores the returned pitch word at 0x20B4E4. Commit routine 0x04CE92 sends it to SWP00 offsets 0x680/0x681 (register pair 0x34/0x35).

This is strong evidence that the host builds the SWP00 exponent/mantissa pitch word through a ROM lookup, rather than simply writing MIDI note numbers. The table's numeric shape and address range are now verified for MU50 v1.05; the exact semantic interpretation of the input structure fields has not yet been exported or reconciled with CS1x layer parameters.

### LFO path: 0x04C3D2

- The function checks voice-record byte +74. When it equals 1, the path zeros 0x20B4D1 and 0x20B4D2 and disables the associated modulation amount.
- Otherwise it calls 0x04C296 and 0x04C304 to prepare part/voice modulation context. It combines voice byte +109 and another control byte (offset +21) through the lookup table at 0x000227F4; a second table at 0x0002289A contributes a packed modulation field staged into 0x20B4D3.
- Its D4 path reads voice/part fields at offsets +72/+73/+74/+79/+82 and consults tables beginning at 0x00022674, 0x000226F4 and 0x00022774. The result is clamped and staged into 0x20B4D4.
- The commit routine writes D1/D2-derived bytes to SWP00 LFO amplitude modulation at 0x441, and D3/D4 to LFO speed/frequency modulation at 0x480/0x481.

This is a table-driven LFO conversion, with separate voice-mode branches and part-specific context. The table values and complete field semantics are not yet decoded, so the routine is recorded as a trace target rather than a ready conversion formula.

### What remains for these helpers

1. Export and label the ROM lookup tables at 0x00100, 0x22674, 0x226F4, 0x22774, 0x227F4, 0x2289A and the referenced pitch/level tables.
2. Trace the callers that populate the two input structures passed to 0x04B78A, 0x04C3D2 and 0x04CDEA.
3. Map those MU50 internal fields back to MU50 MIDI/XG/voice-program structures.
4. Repeat the trace against CS1x H8/3002 firmware or a real-device register capture before applying any of these transformations to CS1x Performance parameters.


## Global level and effect-send lookup follow-up — 2026-12-07

The lookup-table audit now includes 0x0C67, 0x0CE8, 0x0D68 and the first 32 active bytes at 0x0E68. Helper-level evidence:

- 0x04B264 accepts voice-record byte +80 in R0, byte +81 in E0, a part/context pointer in ER1 and an additional voice/performance structure. It first normalizes R0 × (context[+2] + 1) / 0x80, floors a zero result to one, and then follows mode/voice/part branches. The ordinary path can apply a key-dependent correction via ER5 + 0x7B + key-index, adds voice word +254, clamps to 0..0x80 and uses the nonzero 0x0C67 lookup; index zero is handled as 0x7F. Voice byte +100, the saved +81 value and mode-3 +8 are added, clamped to 0..0x7F, then doubled into 0x20B4DD.
- 0x04B264 mode 4 is a separate branch using voice bytes +11 and +122 plus controller state; do not reuse the ordinary velocity/key path for it.
- 0x04C896 first stages voice byte +129 directly as pan at 0x20B4DE. It chooses the 0x0E68 coarse conversion branch when the global mode byte at 0x207DF3 equals 4. Other modes use 0x0CE8/0x0D68 lookups and additional part/voice/controller branches for dry/reverb/chorus/variation.
- The 0x0CE8..0x0D67 and 0x0D68..0x0DE7 sequences are distinct addresses but byte-identical 128-byte data sequences in the normalized firmware. The full 0x0D68..0x0E67 region is 256 bytes and its upper half is a distinct rising/saturated section.

These are MU50 internal field transformations and table extents. They do not establish a direct mapping from CS1x Performance SysEx bytes or their control knobs to the SWP00 registers.

