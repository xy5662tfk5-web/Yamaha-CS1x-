# CS1x panel binding

The SVG artwork and hit-target overlay share a 1080x810 viewBox. Load the artwork first, then place \`ui/cs1x-interaction-overlay.svg\` directly over it with the same aspect ratio. The overlay contains stable control IDs and transparent hit targets; \`ui/cs1x-panel.js\` converts pointer/keyboard input into \`cs1x-panel-control\` messages. A native host may receive those messages through \`window.cs1xNativeBridge.postMessage\` or the macOS WebKit \`cs1xPanel\` message handler.

## Physical controls

- \`master_volume\`: output-stage gain, kept separate from Performance Level.
- \`attack\`, \`release\`, \`cutoff\`, \`resonance\`: Performance Sound Control Knobs. Their positions are added to each Layer's centered AEG/filter offsets (raw 0x40 is neutral).
- \`assign1\`: uses the Performance Common ASSIGN1 parameter selector.
- \`assign2\`: uses up to four layer/parameter assignments and the four signed sensitivity values.
- The supplied artwork has one Scene button. The SVG bridge cycles Scene 1 → Scene 2 → live knobs; in live mode the Sound Control Knobs unlock. `setSceneMorph(0..127)` blends both stored Scene snapshots, matching the documented Mod Wheel/Foot Controller behavior.
- The supplied keyboard drawing is a visual keybed, not yet a measured 61-key hit map. Host MIDI input is already represented by the event-queue functions; do not derive note numbers from the artwork until its key geometry is corrected.

## C++ adapter

Use \`Cs1xPanelBinding\` with the active \`DecodedPerformance\` and \`MultiModeState\`. Call \`setKnob\`, \`recallScene\`, \`storeScene\`, or the layer/part parameter setters from the UI bridge. For note and controller input, call the timestamped queue methods; the audio host must then render with the existing Performance or Multi block renderer.

The adapter preserves the original layer raw payloads while updating the semantic in-memory values used by \`routePerformanceNoteOn()\`. Effective filter cutoff/resonance and envelope offsets are carried in the layer control-offset contract. The effective Common block is also attached to each routed note request.

## Fidelity boundary

The adapter does not invent Yamaha-to-SWP00 register curves. Performance sound-control offsets and ASSIGN values are present in the routed model, but the selected voice's verified 16-byte SWP00 control profile remains authoritative until the missing AWM2/CPU transfer mapping is reconstructed. In Multi mode, the four direct Sound Control Knobs update the selected Part's documented Data List parameters. Existing mixer calibration remains required before live Part volume/pan/send changes affect SWP00 mixer registers.

The SVG button protocol emits `scene` values 0, 1 and 2 (Scene 1, Scene 2 and live-knob mode), and `mode` values 0 and 1 (Performance/Multi). The native host may pass each event's `control` and `value` directly to `Cs1xPanelBinding::handleControl()`: this dispatches all seven knob names, the Scene cycle, mode changes and Layer/Part selection.

The adapter is a portable core layer, not an AU/VST3 editor or a platform WebView host. The repository currently has no native plugin target. The small SVG/JS bridge defines the control protocol for that host without pretending the WebView is already connected to a compiled plugin.
