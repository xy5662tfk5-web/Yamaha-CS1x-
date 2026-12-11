# CS1x AU editor — original panel artwork and preset browser

The visible face is sourced from the uploaded CS1x SVG-project. The source SVG itself is retained; only its root viewBox is cropped to the 2048×710 framing from the supplied reference screenshot. Invisible hit zones are layered above the matching photographed/vector elements.

The 48 px toolbar above the panel is AU-specific host UI:
- BANK and PERFORMANCE menus are populated from the Audio Unit's own `kAudioUnitProperty_FactoryPresets` list.
- Selecting a mapped slot calls `AudioUnitSetProperty(kAudioUnitProperty_PresentPreset)`, which reaches `CS1xAudioUnit::NewFactoryPresetSet` and queues the bank/Performance change in that AU instance's private RuntimeSession.
- The displayed factory-preset label includes both the Performance bank name and the preset name.
- Only slots present in the AU's compatible Factory Preset catalog are selectable. In the current experimental MU50 Wave1 reference Runtime this may be only `UniversalCollection / WidePno (P002)`; unavailable AWM2 voice/sample maps are not fabricated.
- Audio device, I/O buffer and MIDI-input routing remain owned by Logic Pro for AU instances. The Standalone-only Audio/MIDI settings control is hidden in the AU editor.

Invisible hit zones:
- Master Volume, Attack, Release, Assign 1 Data, Cutoff, Resonance, Assign 2 and the upper-right assign selector send AU parameter changes.
- The PITCH and MODULATION wheels send standard MIDI Pitch Bend and CC1.
- The 61 visible keys send MIDI Note On/Off from C1 (MIDI 36) through C6 (MIDI 96).

The interactive surface is `ui/cs1x-plugin-editor.html`; the native AU bridge is `plugin/CS1xAUView.mm`; the artwork resource is `ui/cs1x-front-panel.svg.gz`. The bundled SVG is decompressed from that source at build time.
