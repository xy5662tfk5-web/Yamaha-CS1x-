# CS1x Performance semantic decoding and layer routing

This stage decodes the seven validated Performance SysEx packets into named CS1x parameters and routes note-on events through the four layer key/velocity windows.

## Yamaha Data List mapping

The decoder implements Yamaha CS1x Data List tables 2-3 through 2-6:

- Current/User Performance Common base block: 0x2E bytes at common address 0x00.
- Common effect block: 0x17 bytes at current-performance address 0x30, or 0x15 bytes in user-bank records.
- Common controller block: 0x09 bytes at address 0x50.
- Each layer block: 0x29 bytes at layer address 0x00.
- Layer order and bank/current-buffer addressing are preserved; layer packet payload starts after the three-byte address.

It exposes the layer voice bank MSB/LSB and voice number, play mode, centered note shift, detune bytes, volume, velocity sensitivity, pan, note and velocity limits, sends, LFO, filter, AEG, FEG and PitchEG parameters. Common arpeggiator, scene/knob, effects, controller and portamento data are decoded as well.

The signed Data List controls now also travel as a typed PerformanceLayerControlOffsets value through LayerNoteRequest and Awm2VoicePlaybackPlan, while the original 41-byte layer payload remains unchanged. This makes the semantic values available to a future evidence-based control mapper without reparsing or losing the source bytes.

The signed Data List controls now also expose centered semantic offsets: AEG attack/decay/release/sustain, FEG attack/decay/sustain/release, PitchEG levels/times and LFO speed/depths. The neutral value is raw 0x40. LFO AMod, PMod and FMod depth ranges are checked separately against their documented -31..+31, -63..+63 and -15..+15 domains. These methods only decode the Yamaha parameter representation; they do not convert offsets into SWP00 register values.

The original 0x29-byte layer payload is copied verbatim into every `LayerNoteRequest` and `Awm2VoicePlaybackPlan`. A separate `effectiveLayerParameterBytes` snapshot overlays the typed semantic fields on a copy of the original payload; panel edits therefore change this second block while raw source bytes remain unchanged. This covers all AEG/FEG/PitchEG/filter/LFO offsets and preserves the source block for provenance. The `cs1x_inspect` CLI also prints grouped raw AEG, FEG, PitchEG, filter, LFO and detune values plus the complete 41-byte payload as hex for every layer. This is raw preservation/inspection only: it does not claim that the CS1x CPU's parameter-to-SWP00 conversion has been reconstructed.

## Evidence-gated Performance control transfer

`Swp00PerformanceControlCalibration` accepts one 128-entry lookup table for a CS1x Layer parameter byte offset (0x00..0x28) and one SWP00 per-voice control-register index (0..15, corresponding to 0x20..0x2F). A table is accepted only with `WaveMapEvidence::DumpVerified` and a non-empty provenance note. Two CS1x parameters cannot target the same SWP00 control byte.

The Performance voice dispatcher copies the selected voice-zone's existing 16-byte control profile, then overlays only configured calibration destinations using `effectiveLayerParameterBytes`. Unconfigured destinations are byte-for-byte unchanged. The per-layer dispatch result reports how many registers were overlaid. No production curve is installed by default: the included synthetic fixture proves the code path and guardrails only, not an actual Yamaha transfer function.

## XG Multi Part tone control transfer

XG Multi Part note requests now preserve the selected Part's effective 0x29-byte parameter block separately from the original Performance-layer data. `Swp00MultiPartControlCalibration` provides independent 128-entry transfer tables from XG Part parameter offsets 0x00..0x28 to SWP00 control bytes 0x20..0x2F. As with the Performance calibration, only DumpVerified tables with provenance are accepted, duplicate SWP00 destinations are rejected, and the 0x28 release-trigger bit is guarded.

The dispatcher applies these tables before Key On for normal Multi Part and Drum Setup voices. It stores each active Multi Part playback plan and refreshes only changed calibrated tone-control registers after a panel Part edit. Mono fallback snapshots are updated as well. The current unit tests use synthetic tables to verify this path; they do not constitute authentic Yamaha transfer measurements, and no production XG Part tone curves are installed by default.

## Router behavior

`routePerformanceNoteOn()` returns one request per enabled layer whose note and velocity windows accept the incoming note-on. It applies the documented note shift and preserves the source bank/program and all currently known per-layer mix/velocity controls on the request.

The router deliberately passes the original velocity through after key/velocity window filtering. The CS1x velocity-sensitivity depth/offset values are retained, but their exact velocity response curve has not yet been measured or reconstructed. Real Editor Performance examples show Receive Note values of 1 on active layers and 0 on unused layers; the model treats 1 as enabled. The output requests are an intermediate voice-allocation contract, not SWP00 register writes.

## Raw layer value statistics

`cs1x_inspect` emits the entire original 0x29-byte layer payload. `tools/summarize_cs1x_layer_payloads.py` builds per-offset histograms from those reports without translating the values. The current TD01 snapshot has 1,048 inspected layer rows and 450 unique payloads; see `docs/TD01_LAYER_PARAMETER_DISTRIBUTION.md`. These counts are useful for choosing test inputs and spotting constants, but they do not establish the conversion curves.

## Remaining connection to SWP00

The SWP00 engine requires a resolved sample start address, loop point, sample format and pitch increment, plus SWP00-native envelope/filter/LFO/mixer register values. The Performance's voice bank/program identifiers are now available to a future verified CS1x AWM2 voice/sample map. The Data List does not define the CPU's conversion curves from CS1x layer controls to SWP00 register encodings, so this stage does not guess those conversions or trigger a voice with invented sample addresses.

The next dependency is a verified voice/sample map for the CS1x 4 MiB + 512 KiB Wave ROM organization, together with measured or reverse-engineered conversion profiles from CS1x AEG/FEG/PitchEG, filter, LFO and detune values to SWP00 register codes.

## Source

- Yamaha CS1x Data List, MIDI Data Table 2-6 (official Yamaha-hosted PDF, table lists signed AEG/FEG/PitchEG/LFO offsets and depth ranges): https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf
- Yamaha CS1x Data List, MIDI Data Table 2-1 through 2-6 (ManualMachine transcript): https://manualmachine.com/yamaha/cs1x/5412103-data-list/
- Yamaha-hosted Japanese CS1x Data List PDF: https://jp.yamaha.com/files/download/other_assets/1/316611/CS1xJ2.pdf


## Detune decoding

The two CS1x Performance-layer Detune bytes contain one packed 8-bit value:
the low nibble of the first byte becomes bits 7..4, and the low nibble of the
second byte becomes bits 3..0. The neutral encoded value is 0x80 (SysEx bytes
08 00). The signed offset is packed_value - 0x80, in tenths of a hertz, giving
-128..+127 = -12.8..+12.7 Hz.

The decoder exposes this as detuneTenthsHz() and carries it through
LayerNoteRequest and Awm2VoicePlaybackPlan without changing source bytes.
It is not yet added to pitchRegisterWord: a frequency offset in Hz must be
translated using the sample's actual playback/root frequency, not treated as
a fixed cent offset. That requires verified sample-rate/root-frequency data.

Source: Yamaha CS1x Data List, MIDI Data Tables 1-5 and 2-4/2-6:
https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf


## Applying the decoded Detune to SWP00 pitch

The SWP00 sample-streamer advances its source position by the pitch-step
register once per output frame. The phase increment is therefore linear in
playback frequency. The voice preparation path now applies the documented
additive CS1x Detune offset in Hz as:

`newStep = calibratedStep * (f(note, fineTune) + detuneHz) / f(note, fineTune)`

The adjusted step is re-encoded with the existing SWP00 mantissa/exponent
encoder. A non-positive resulting frequency or an unrepresentable pitch is
rejected instead of being clamped to an arbitrary value.

This is a physical frequency conversion based on the Data List's Hz units and
the SWP00 linear phase accumulator. It is not claimed to reproduce the exact
internal fixed-point arithmetic of the unavailable CS1x CPU firmware. The
root pitch word must still be calibrated for the selected sample and root key.


Before using a routed layer note, AWM2 preparation verifies that the signed
Detune value still matches the two original SysEx nibbles. The same canonical
Detune calculation is repeated by the pitch-register write validators, so a
prepared pitch word cannot be silently altered after preparation.


## Archive-wide same-selector variation

The new [PRE layer parameter variation audit](CS1X_PRE_LAYER_PARAMETER_VARIATION.md) groups archived layer payloads by identical PRE selector and compares only the remaining parameter bytes. This is designed to distinguish per-Performance overrides (mix/filter/envelope/velocity controls) from the underlying voice selector. It does not translate layer values into SWP00 control-register units; those conversions remain evidence-gated.
