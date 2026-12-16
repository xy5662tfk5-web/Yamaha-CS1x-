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
