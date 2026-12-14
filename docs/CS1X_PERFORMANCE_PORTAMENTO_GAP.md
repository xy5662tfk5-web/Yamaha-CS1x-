# CS1x Performance Mode Portamento — data-layout gap

## Confirmed behavior from the Owner's Manual

The CS1x Owner's Manual describes Performance Portamento as two parameters:

- **SWITCH:** turns Portamento on/off separately for each Layer.
- **TIME:** controls the time for pitch to reach the next note and applies to all Layers.

Owner's Manual, Performance Mode / PORTA page 26 (printed page): https://thesnowfields.com/manuals/yamaha_cs1x_owners_manual.pdf#page=27

## What the native Performance SysEx decoder currently receives

The repository's strict Performance decoder expects seven native SysEx packets:

| Native block | Address | Size | Current parser representation |
|---|---|---:|---|
| Common base | `0x60 00 00` | `0x2E` | `PerformanceCommon` name, scenes, knobs, arpeggiator, etc. |
| Common effects | `0x60 00 30` | `0x17` for Current Performance / `0x15` for User bank | Effect types and parameters |
| Common controller block | `0x60 00 50` | `0x09` | `PerformanceCommon` controller fields |
| Four Layer blocks | `0x60 0L 00` or User Performance `0x7L pp 00` | `0x29` each | `PerformanceLayer::raw[0x29]` plus named Data List fields |

The nine-byte Common controller block is documented in Data List MIDI Data Table 2-3, at offsets `0x50..0x58`. It contains one `Portamento Switch` value at `0x57` and one `Portamento Time` value at `0x58`. The parser currently exposes these as `PerformanceCommon::portamentoSwitch` and `PerformanceCommon::portamentoTime`.

The 41-byte current Performance Layer block is documented in Data List MIDI Data Table 2-4, offsets `0x00..0x28`. It exposes voice selection, play mode, note shift, detune, volume, velocity, pan, key/velocity windows, sends, EG, filter, LFO and PitchEG fields. It does not list a Portamento Switch or Portamento Time field within the `0x29` bytes.

Official Yamaha CS1x Data List, MIDI Data Table 2-3 and 2-4: https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf

## Do not conflate Performance storage with XG Multi Part data

The Data List's separate XG Multi Part extended parameter block has `nn 67` Portamento Switch and `nn 68` Portamento Time. The repository's `MultiPartState` implements these and the Multi dispatcher uses CC65/CC5 plus optional CC84 source-key selection. These values belong to the XG Multi Part data path; they are not evidence that the same byte offsets represent native Performance Layer storage.

## Current code behavior

- Multi Mode: frame-based SWP00 Portamento ramps are implemented behind a 128-entry `Swp00PortamentoCalibration` curve. The curve is accepted only with `DumpVerified` provenance; no authentic CS1x timing curve is currently bundled, so production glide remains disabled by default.
- MIDI block routing: CC65 now enters `Swp00VoiceDispatcher`, allowing a queued Portamento Off event to cancel a live voice ramp at its exact sample offset. CC121 cancels the ramp and restores base pitch.
- Performance Mode: `PerformanceCommon::portamentoSwitch` and `portamentoTime` are decoded and retained. The current Performance dispatcher does not yet create a Portamento ramp from these fields. This remains deliberately unimplemented until the per-Layer switch storage/semantics are reconciled with the Owner's Manual and the native SysEx representation.

## Resolution needed before implementing Performance glide

1. Inspect actual checksum-valid Current/User Performance SysEx examples and compare all four `0x29` Layer payloads when only one Layer's PORTA SWITCH is changed in the instrument/editor.
2. Determine whether the per-Layer switch is encoded in a currently unknown/reserved byte, in a different native packet, or is represented only through a real-time control path not present in the seven saved packets.
3. Verify the common TIME value's relationship to CC5 and the Data List's `0x58` field on a real instrument or firmware trace.
4. Only after identifying the switch source, reuse the existing sample-frame ramp engine with explicit per-layer enable flags and the shared Performance TIME value. Continue requiring a dump-verified 128-point frame curve; do not invent milliseconds.

No production Performance Portamento value or hidden Layer byte is currently inferred.
## New evidence: controller reset defaults and a controlled capture tool

The official Data List's Reset All Controllers table shows Portamento Switch reset differently by mode: Multi Mode = OFF, Performance Mode (other than Parts 5–16) = ON. This is the default received CC65 controller state after CC121, not the same thing as the serialized Performance Common Controller byte at `0x57` (whose Data List default is OFF). Keep those two state domains separate.

References: Yamaha CS1x Data List, Reset All Controllers table at printed p.19, and MIDI Data Table 2-3 at printed p.23: https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf

The project now includes [`tools/compare_cs1x_performance_portamento.py`](../tools/compare_cs1x_performance_portamento.py). Capture two raw `1Perf` SysEx dumps around a change to only one Layer's PORTA SWITCH and compare them. It validates packet length/checksum; reports Common offsets `0x57` and `0x58`; shows all Layer payload differences with Data List field names; and flags undocumented per-layer extension addresses without assigning meaning to them.

Capture instructions and limitations: [CS1X_PERFORMANCE_PORTAMENTO_CAPTURE.md](CS1X_PERFORMANCE_PORTAMENTO_CAPTURE.md).