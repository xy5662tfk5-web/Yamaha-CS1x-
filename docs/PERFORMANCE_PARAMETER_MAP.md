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

The original 0x29-byte layer payload is now copied verbatim into every `LayerNoteRequest`. It is preserved again in `Awm2VoicePlaybackPlan`, so all AEG/FEG/PitchEG/filter/LFO bytes and any future/unknown flags survive the complete Performance → note-routing → voice-preparation path. The `cs1x_inspect` CLI also prints grouped raw AEG, FEG, PitchEG, filter, LFO and detune values plus the complete 41-byte payload as hex for every layer. This is raw preservation/inspection only: it does not claim that the CS1x CPU's parameter-to-SWP00 conversion has been reconstructed.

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

## Performance Mode Portamento mapping remains unresolved

The parser currently decodes one Common Portamento Switch/Time pair from the nine-byte `0x60 00 50` control block. However, the CS1x Owner's Manual says Portamento Switch is per Layer while Time is shared across Layers. The 41-byte native Performance Layer payload map does not list a switch byte. Do not use the XG Multi Part `nn 67/68` offsets as a substitute. See [CS1X_PERFORMANCE_PORTAMENTO_GAP.md](CS1X_PERFORMANCE_PORTAMENTO_GAP.md).
## Controlled evidence needed for Performance Portamento

The Owner's Manual says the Portamento Switch is independently set per Layer, while the common Time applies to all Layers. The official Data List only documents a Common Controller block with Switch/Time at offsets `0x57/0x58`; the 41-byte Layer mapping contains no named Portamento field. The Reset All Controllers table separately sets CC65=On in Performance Mode and Off in Multi Mode.

Do not infer a per-layer switch byte from this discrepancy. Use the raw `1Perf` capture procedure and diff tool in [CS1X_PERFORMANCE_PORTAMENTO_CAPTURE.md](CS1X_PERFORMANCE_PORTAMENTO_CAPTURE.md).