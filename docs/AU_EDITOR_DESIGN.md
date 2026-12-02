# CS1x AU editor

The editor uses a dark blue control-room layout around a vector front-panel recreation derived from the uploaded CS1x SVG project. The physical front-panel illustration is visual artwork; the new AU's live controls are the host parameter area and the 61-key audition keybed.

- **Performance / Multi / Utility** are editor pages. They currently change the editor view and do not claim to load original factory Performance or Multi patches.
- **Audition Tone** exposes AU parameters: Master Level (0), Attack (1), Release (2) and Waveform (3: Sine/Saw/Square).
- **61-key audition keybed** sends MIDI Note On/Off from C1 (MIDI 36) through C6 (MIDI 96).
- **Engine Status** reports the present AU development boundary: MIDI and component path enabled; factory Wave ROM and SWP00 preset maps pending.

The panel illustration is shipped as \`ui/cs1x-hardware-panel.svg\`; the WebKit editor source is \`ui/cs1x-plugin-editor.html\`.