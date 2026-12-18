# Portable SWP00 core and shared host adapter

This project contains a source-level port of MAME's Yamaha SWP00 AWM2/MEG sound-device algorithms, plus a deterministic MIDI block renderer and a shared host adapter for AU/Standalone audio callbacks. It remains a staged software instrument core, not yet a validated CS1x factory-sound emulator.

## SWP00 core

- 32 sample-streaming voices.
- 16-bit, 12-bit, 8-bit and compressed 8-bit sample decoders.
- Sample interpolation and pitch/frequency modulation.
- Per-voice envelope, filter and LFO blocks.
- Per-voice gain, pan and dry/reverb/chorus/variation sends.
- MEG reverb, chorus and variation processing.
- Register reads/writes via a portable 0x000–0x7ff register API.
- 24-bit waveform-ROM reads and 44.1 kHz stereo float output.

The original MAME CPU, device, address-space, save-state and audio-stream wrappers are not part of this portable core. MAME's voice/DSP algorithms are retained; host integration and ROM/audio interfaces were replaced. The MEG DSP program is a documented reimplementation, not a claim of cycle-accurate ASIC equivalence.

## MIDI/event renderer

\`renderSwp00MidiBlock()\` and its Multi/Panel/SPSC variants split a render block at the exact sample-frame of each scheduled event. Prepared Note On/Off, sustain and selected channel-mode paths have dedicated zero-heap tests. The full callback call graph is not yet certified for hard real-time use; controller/error paths and SWP00 core paths still require a full audit.

## Shared host adapter

\`Cs1xSwp00AudioHost\` is now a host-independent bridge for macOS AU and Standalone:
- accepts MIDI 1.0 Note On/Off, Pitch Bend, Sustain and All Notes Off; Multi mode additionally accepts the currently supported Multi controller/program/aftertouch events;
- accepts panel-control and key events through the same fixed-capacity SPSC ingress queue;
- serializes multiple non-audio producers before the SPSC enqueue while leaving the audio consumer lock-free;
- calls \`renderSwp00RealtimePanelModeBlock()\` and interleaves its planar 44.1 kHz float output into CoreAudio/AU stereo buffers;
- splits larger host buffers into fixed 512-frame chunks without allocating output buffers in the render callback;
- requires explicit caller-supplied release-speed arrays and setup-time dispatcher capacity preparation.

The host adapter unit test uses a synthetic PCM fixture and an explicitly hypothetical bus/voice map. It verifies the shared SWP00 host transport, not the sound of a Yamaha CS1x preset.

## Build and test

\`\`\`sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
\`\`\`

The Intel macOS workflow also compiles the AUv2 and Standalone wrappers and packages separate artifacts.

## Known gaps — still blocking authentic factory sounds

- No verified CS1x Wave ROM 1/2 images are included. \`Cs1xWaveRomSet\` only validates exact physical-chip sizes and computes file CRC32.
- The CS1x 4 MiB + 512 KiB physical ROM layout, chip-select/address transforms and SWP00 bus windows are not recovered. No chip concatenation or address map is assumed.
- No complete AWM2 sample directory (sample addresses, formats, loop points, interpolation guard spans) is populated.
- No production AWM2 Voice Zones are populated with verified root pitch words and per-voice SWP00 control profiles.
- No complete CS1x Performance-to-SWP00 register translator exists. The raw Yamaha Performance bytes are preserved, but AEG/FEG/filter/LFO/Detune transfer curves still require firmware traces or hardware captures.
- Release-speed conversion from Performance/Multi/Drum envelope fields to SWP00 release bytes is not established. The host adapter therefore requires explicit caller-supplied arrays and never invents defaults.
- The native AU/Standalone wrappers have not yet been switched to a loaded production SWP00 asset package. Their current audible source remains the clearly labelled Audition Tone until ROM/bus/sample/voice/control assets can be supplied and validated.
- No real-CS1x audio comparison has been completed.

## Upstream provenance

MAME SWP00 source inspected on 2026-12-01:
https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp
