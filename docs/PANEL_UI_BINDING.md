# CS1x panel binding

The SVG artwork and hit-target overlay share a 1080x810 viewBox. Load the artwork first, then place \`ui/cs1x-interaction-overlay.svg\` directly over it with the same aspect ratio. The overlay contains stable control IDs and transparent hit targets; \`ui/cs1x-panel.js\` converts pointer/keyboard input into \`cs1x-panel-control\` messages. A native host may receive those messages through \`window.cs1xNativeBridge.postMessage\` or the macOS WebKit \`cs1xPanel\` message handler.

## Physical controls

- \`master_volume\`: output-stage gain, kept separate from Performance Level.
- \`attack\`, \`release\`, \`cutoff\`, \`resonance\`: Performance Sound Control Knobs. Their positions are added to each Layer's centered AEG/filter offsets (raw 0x40 is neutral).
- \`assign1\`: uses the Performance Common ASSIGN1 parameter selector.
- \`assign2\`: uses up to four layer/parameter assignments and the four signed sensitivity values.
- The supplied artwork has one Scene button. The SVG bridge cycles Scene 1 → Scene 2 → live knobs; in live mode the Sound Control Knobs unlock. `setSceneMorph(0..127)` blends both stored Scene snapshots, matching the documented Mod Wheel/Foot Controller behavior.
- The keyboard drawing now has 61 transparent hit targets built from the source SVG geometry (36 white + 25 black). The first C key is MIDI 36 (C1); the final C is MIDI 96 (C6), with C3=60 as in the Yamaha MIDI table. White-key zones are layered first and black-key zones above them so the sharps/flats receive pointer events correctly.

## C++ adapter

Use \`Cs1xPanelBinding\` with the active \`DecodedPerformance\` and \`MultiModeState\`. Call \`setKnob\`, \`recallScene\`, \`storeScene\`, or the layer/part parameter setters from the UI bridge. For note and controller input, call the timestamped queue methods; the audio host must then render with the existing Performance or Multi block renderer.

The adapter preserves the original layer raw payloads while updating the semantic in-memory values used by \`routePerformanceNoteOn()\`. Effective filter cutoff/resonance and envelope offsets are carried in the layer control-offset contract. The effective Common block is also attached to each routed note request.

## Fidelity boundary

The adapter does not invent Yamaha-to-SWP00 register curves. `Swp00PerformanceControlCalibration` now provides the actual application point: a DumpVerified lookup table can map one effective CS1x layer-byte offset (0x00..0x28) to one SWP00 per-voice control byte (0x20..0x2F). Curves require a provenance note, cannot collide on the same target register, and are applied by `Swp00VoiceDispatcher` immediately before Key On. The dispatcher retains each active Performance voice's playback-plan snapshot. After `attachVoiceDispatcher(&dispatcher)`, every Performance edit automatically calls `refreshHeldPerformanceControls(performance)` and updates only changed, calibrated 0x20..0x2F bytes on currently held voices. Sample-stream, pitch and Key On registers are not touched by this refresh. Without a configured verified curve, the selected voice's original 16-byte control profile remains unchanged. Dispatch/update results report how many control-register bytes were calibrated. In Multi mode, the four direct Sound Control Knobs update the selected Part's documented Data List parameters. A successful Part parameter edit automatically calls `refreshMultiPartMixer()` and `refreshHeldMultiPartToneControls()` for the selected MIDI channel. `Swp00MultiPartControlCalibration` maps selected XG Part parameter bytes (for the panel's Attack/Release/Cutoff/Resonance this is the corresponding Part Data List offset) to SWP00 control bytes using separate DumpVerified lookup tables. The dispatcher stores a playback-plan snapshot for each live Multi Part voice and updates only calibrated control registers; held voices and Mono fallback snapshots remain synchronized. Existing DumpVerified mixer curves are still required before live Part volume/pan/send changes affect mixer registers.

The SVG button protocol emits `scene` values 0, 1 and 2 (Scene 1, Scene 2 and live-knob mode), and `mode` values 0 and 1 (Performance/Multi). The left-hand PITCH/MODULATION controllers emit `cs1x-panel-controller` messages with either a 14-bit pitch value or a 7-bit CC1 value. The native host listens for `cs1x-panel-control` and `cs1x-panel-note` messages; the keybed note number follows the Yamaha CS1x keyboard range (C1=36 through C6=96). The native host may pass each event's `control` and `value` directly to `Cs1xPanelBinding::handleControl()`: this dispatches all seven knob names, the Scene cycle, mode changes and Layer/Part selection.

The audio host can call `renderSwp00PanelMidiBlock()` or `renderSwp00PanelMultiPartMidiBlock()` instead of the lower-level renderers. These wrappers run the sample-accurate SWP00 MIDI block renderer, then apply the panel Master Output Volume to both float PCM output channels. The lower-level `renderSwp00MidiBlock()` / `renderSwp00MultiPartMidiBlock()` functions remain available when the host wants to own post-gain itself.

The current dispatcher/block path still allocates vectors and is documented as an offline/reference integration path, not an allocation-free real-time AU/VST callback. A production plugin host must first move voice leases/results/event handling to bounded preallocated storage and verify callback safety.

The adapter is a portable core layer, not an AU/VST3 editor or a platform WebView host. The Performance and Multi Part calibration classes are infrastructure only: no production CS1x Performance or XG Part AEG/FEG/filter/LFO transfer curves are installed yet. A synthetic unit-test table verifies routing, not Yamaha sound fidelity. The repository currently has no native plugin target. The SVG/JS bridge now defines both control and 61-key MIDI event protocols for that host without pretending the WebView is already connected to a compiled plugin.

Source for the keyboard/MIDI range: [Yamaha CS1x Owner's Manual, MIDI table and keyboard note-number diagram](https://data.yamaha.com/files/download/other_assets/6/333546/CS1xE1.pdf).
