# CS1x front-panel control wiring

## Control route

The shared front-panel HTML is used by Standalone and the AU Cocoa editor. Every
knob sends the same parameter ID to the host; the host routes it to the existing
`Cs1xRuntimeSession::enqueuePanelControl` event queue. Edits are applied at an
audio-block boundary rather than mutating the DSP from WebKit's UI thread.

| Panel control | Parameter ID | Runtime control | Current core behavior |
|---|---:|---|---|
| Master Volume | 0 | `master_volume` | Updates the panel output gain. |
| Attack | 1 | `attack` | Updates the selected Performance's effective AEG Attack layer byte; in Multi it edits the selected Part AEG Attack. |
| Release | 2 | `release` | Updates the selected Performance's effective AEG Release layer byte; in Multi it edits the selected Part Release. |
| Cutoff | 4 | `cutoff` | Updates the effective Performance filter-cutoff byte; in Multi it edits the selected Part cutoff. |
| Resonance | 5 | `resonance` | Updates the effective Performance filter-resonance byte; in Multi it edits the selected Part resonance. |
| Assign 1 Data | 6 | `assign1` | Applies the value to the currently selected Assign 1 destination, when supported by the Yamaha assignment table. |
| Assign 2 Data | 7 | `assign2` | Applies the value through each layer's Assign 2 destination/sensitivity table. |
| Assign 1 Parameter Selector | 8 | `assign1_selector` | Selects one of the documented Assign 1 destinations (0..29); the next Assign 1 Data movement uses this destination. |

The selector range is 0..29. Zero is Off. Values outside the documented selector
range are rejected by the panel binding instead of being silently wrapped.

## Visual/UI feedback

The shared HTML draws a small pointer over each transparent knob hit area.
Dragging changes its angle immediately. The native host polls its current AU
parameter/Standalone parameter snapshot and returns it to WebKit, so the dial
indicator follows Logic automation as well as manual movement. The selector
uses its real 0..29 range rather than the generic 0..127 range.

## What is not yet a verified sound transfer

The control route updates Yamaha's decoded Performance/Multi parameter model.
For Performance mode, Attack, Release, Cutoff, Resonance and Assign values are
preserved in effective 0x29-byte layer data, and held voice plans are refreshed.
However, the production CS1x-to-SWP00 transfer curves for AEG/FEG/filter/LFO
controls are not yet recovered from IC15 firmware or controlled captures.
No guessed transfer table is installed. Thus a knob can update the panel/model
state without yet producing a fully calibrated change in every QS300-derived
voice's audible envelope/filter. This is an explicit remaining DSP/control task,
not a claim that native CS1x controls are fully emulated.

## AU and Standalone

Both hosts share the parameter IDs and runtime control names. AU parameter IDs
0..9 remain host-readable/writable; ID 8 now has a 0..29 range and routes to the
Assign 1 selector. The Cocoa view reads current AU parameter values outside the
render callback. Standalone uses its atomic parameter snapshot and the same
panel-event queue. No new automatable parameter IDs are inserted, preserving
existing Logic automation IDs.

## Assign 1 selector values

The selector is a 0..29 indexed AU parameter and is shown with named values in
Logic's parameter list as well as in the shared editor's knob tooltip:

| Value | Assign 1 destination |
|---:|---|
| 0 | Off |
| 1 | Performance Level |
| 2 | Arpeggiator Tempo |
| 3 | Arpeggiator Type |
| 4 | Arpeggiator Subdivision |
| 5–12 | Modulation wheel, pitch-bend, foot-controller and portamento controls |
| 13 | FEG Decay Time |
| 14 | AEG Decay Time |
| 15 | Chorus-to-Reverb Send |
| 16 | Variation Control (not yet mapped) |
| 17 | Combined Reverb/Chorus Send |
| 18–22 | Chorus Send, Reverb Send, Pan, LFO Speed, LFO Pitch Modulation |
| 23 | Vibrato Delay (not yet mapped) |
| 24–25 | LFO Amplitude and Filter Modulation |
| 26–27 | FEG Attack and Sustain |
| 28 | FEG Velocity Sensitivity (not yet mapped) |
| 29 | Oscillator Pitch (read-only) |

The current implementation preserves and applies the destinations implemented
by `Cs1xPanelBinding::applyAssign1Value`. The entries marked not mapped remain
visible so a Performance file's selector value is not misrepresented, but
selecting them does not invent a parameter transfer.

## Scene and panel-mode controls

The standalone editor and AU editor expose Scene 1, Scene 2, and Live buttons,
plus Performance, Multi, and Utility mode buttons. They send existing
`Cs1xPanelBinding` commands through timestamped panel-control events.

AU parameter IDs 10 and 11 extend the existing 0..9 list without moving any
previous parameter ID:
- 10: Scene Select (0=Scene 1, 1=Scene 2, 2=Live)
- 11: Panel Mode (0=Performance, 1=Multi, 2=Utility)

Both are indexed, host-readable/host-writable AU parameters with named values.
Standalone and AU WebKit editors poll the host parameter state and mirror the
selected button state so Logic automation, button clicks and the visible UI
stay synchronized.

## Scene morph over the Mod Wheel

When Scene 1 or Scene 2 is selected, incoming MIDI CC1 is routed to
`Cs1xPanelBinding::setSceneMorph()` at its timestamped audio-block boundary.
The method interpolates all six stored Scene knob snapshots (0..127), rebuilds
the effective Performance layer parameters and refreshes held voice plans.
The shared UI's Mod Wheel sends the same CC1 stream as a physical MIDI device,
so both paths use the same morph implementation.

The Live button clears the scene lock. The CC1 scene-morph path is therefore
only active while Scene 1/2 is selected. In Live Performance mode, CC1 is
explicitly rejected until the ordinary Mod Wheel-to-LFO/filter transfer
destinations are recovered; it does not mutate hidden Multi Part state.

## Multi Part selection

AU parameter ID 12 selects one of the 16 XG Multi Parts (0..15, displayed as
Part 1..16). It is appended after Scene Select (10) and Panel Mode (11), so all
older Logic automation IDs remain unchanged. The shared editor reveals the
Part selector only in Multi mode and mirrors the selected part from the host.
Standalone and AU route it through `Cs1xPanelBinding::selectPart`; Attack,
Release, Cutoff, Resonance and supported Data List edits then target the
selected part.

## Data Encoder, Edit Matrix and LCD

The shared editor exposes a Data List matrix selector, Layer selector, Data
Encoder and LCD readout. The matrix selects a one-byte Data List field; Layer
chooses 1..4 in Performance mode, while the existing Part selector chooses
Part 1..16 in Multi. The encoder supports pointer drag, mouse wheel and arrow
keys. Each change is queued as a panel event and applied at the audio block
boundary through `setPerformanceLayerParameter` or `setMultiPartParameter`.

The LCD reads a small atomic edit snapshot containing mode, layer/part, Data
List offset and current byte value. It does not inspect the mutable Performance
or Multi model from the WebKit thread. Performance offsets 0..40 are named by
the CS1x Data List. Multi offsets use the XG Part Data List labels; its 09/0A
Detune pair is disabled in this one-byte editor until a paired 14-bit edit is
implemented. Utility mode disables Data List editing.

## Data Encoder, Edit Matrix and LCD integration test

The core realtime block regression now drives the Edit Matrix parameter selection,
Data Encoder UP/DOWN events and layer selection through the same SPSC ingress as
the editor/host. It verifies the corresponding decoded layer byte changes only
on the selected layer and that the lock-free edit snapshot returns the selected
owner, offset and updated byte value for the two-line LCD.

The AU multi-instance smoke test separately sends the custom edit-command
Audio Unit property to one AU instance, renders both, and confirms the state and
Data Encoder change are isolated to that Logic instance.

## AU multi-instance smoke fixture selection

The AU smoke test no longer infers RuntimeBundle activation from whether the
configured path happens to exist. The macOS workflow passes
`CS1X_EXPECT_RUNTIME_BUNDLE=0` for the no-runtime fallback test and
`=1` for both synthetic-ROM runtime tests. This keeps the fallback test from
attempting Data List commands when the AU correctly has no active RuntimeSession,
while preserving the real edit-command and per-instance isolation checks in the
two runtime-backed smoke runs.
