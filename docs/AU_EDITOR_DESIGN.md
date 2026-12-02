# CS1x AU editor — original panel artwork

The entire visible face is sourced from the uploaded SVG-project. The source SVG itself is retained; only its root viewBox is cropped to the 2048×710 framing from the supplied reference screenshot. There is no synthetic/redrawn faceplate, substitute font, replacement screen, added toolbar, parameter cards, or alternative keyboard.

Invisible hit zones are layered above the matching photographed/vector elements:
- Master Volume, Attack, Release, Assign 1 Data, Cutoff, Resonance, Assign 2 and the upper-right assign selector send AU parameter changes.
- The PITCH and MODULATION wheels send standard MIDI Pitch Bend and CC1.
- The 61 visible keys send MIDI Note On/Off from C1 (MIDI 36) through C6 (MIDI 96).

The interactive surface is `ui/cs1x-plugin-editor.html`; the artwork resource is `ui/cs1x-front-panel.svg.gz`. The bundled SVG is decompressed from that source at build time.

The AU's present audio source remains the separate Audition Tone oscillator. Exact panel artwork does not imply that factory CS1x sound generation has already been integrated.