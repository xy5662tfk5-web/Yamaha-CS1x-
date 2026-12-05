# Yamaha CS1x Standalone — macOS Intel test build

The optional \`CS1X_BUILD_STANDALONE\` target builds a native macOS \`.app\` around the same original vector CS1x front-panel editor as the AU. The first standalone target is Intel \`x86_64\` and has a macOS 12.0 deployment target for Monterey.

## What the standalone app does

- Opens as a normal macOS application; Logic Pro is not required.
- Displays the original CS1x SVG panel in the exact 2048×710 crop used by the supplied reference, with a native Performance bank/slot toolbar above it.
- When a complete Performance library directory is loaded, the toolbar shows all banks and all 128 Performance names per bank. Slots compatible with the active AWM2 voice map can be selected; the others are visibly disabled and annotated `AWM2 map required`. Selecting a playable bank/Performance queues an atomic bank/slot change for the next audio block; the already-loaded ROM/DSP session is retained. The status label polls the applied bank/slot rather than treating queue acceptance as proof that the change has completed. In the current experimental MU50 Wave1 reference bundle only the mapped WidePno (P002) slot is compatible; other library entries require their own verified sample/voice maps before they can be played.
- Plays a test audition oscillator through the system CoreAudio default output (sine/saw/square; sine is the initial waveform).
- Accepts the 61 on-screen keys, pitch wheel, modulation wheel and parameter controls through the panel's transparent hit areas.
- Opens an **Audio / MIDI Settings** panel from the top toolbar. Select a CoreAudio output device and a device-supported buffer size (64–2048 frames). The chosen output UID, buffer size and MIDI input are saved in the app's user preferences and restored on the next launch; if a saved device disappears, the app falls back to the current system output / first available MIDI input. Buffer size is a CoreAudio device property and may also affect other applications using that device.
- The current SWP00 engine rate is fixed at 44.1 kHz. The settings panel displays the selected device's nominal rate; it does not claim native 48 kHz SWP00 rendering. Start with 64 or 128 frames for lower latency; raise to 256/512 if the selected device crackles or cannot sustain the smaller setting.
- Lists CoreMIDI source endpoints and connects only the selected input by default. **All MIDI Inputs** is an explicit option, rather than silently connecting every source. The selected input is saved; if it disappears, the app falls back to the first available input.
- Reports MIDI transport drops and events rejected by the runtime, so queue overflow or voice-map/voice-pool rejection is visible instead of being mistaken for an audio-device setting.
- Each CoreMIDI input has an independent MIDI 1.0 stream parser. The parser handles Note/Control/Pitch messages, Program Change and Channel Pressure, running status, interleaved real-time bytes, SysEx boundaries and messages split across CoreMIDI packets.
- The ingress and audio-timeline queues each hold up to 1,024 scheduled events. The SWP00 renderer has 32 physical voice channels. When channels are exhausted, the Performance dispatcher now reclaims the oldest Note-Off release tails first; it does not cut voices whose MIDI keys are still held. If all channels are still held/sustained, additional Note Ons are rejected rather than silently stealing a held key. Multi-element AWM2 sounds consume more than one physical channel per MIDI note, so active polyphony can be lower than 32 notes. The settings panel displays the 32-channel ceiling and live MIDI drops, rejected-event and reclaimed-tail counters.
- When a valid, evidence-verified runtime bundle is present, routes CoreMIDI and panel events through the shared `Cs1xRuntimeSession` and portable SWP00 renderer used by the AU.
- To browse the supplied Performance library, place its `banks/` directory inside the RuntimeBundle and set `performance=banks` in `runtime.ini`. The selectors remain disabled until a runtime containing compatible Performance slots is loaded. Use File → Load Verified Runtime Bundle… to load or reload a bundle while the app is running.

## Build

\`\`\`sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \\
  -DCS1X_BUILD_TESTS=ON -DCS1X_BUILD_STANDALONE=ON \\
  -DCS1X_BUILD_AU=OFF \\
  -DCMAKE_OSX_ARCHITECTURES=x86_64 \\
  -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
\`\`\`

The app bundle is \`build/Yamaha CS1x Standalone.app\`. Move it to Applications or run it directly from Finder.

## Audio-engine fidelity boundary

This is a **standalone test application**, not yet a complete CS1x emulation. If no valid runtime bundle is found, it uses a clearly labelled lightweight sine/saw/square audition oscillator. With a verified bundle it enters the shared SWP00 path, but the repository does not ship original CS1x Wave ROM images, a production SWP00 bus map, a complete factory AWM2 sample/voice catalogue or measured Performance/Multi register-transfer calibration. Therefore a fresh install still uses the audition oscillator, and factory CS1x preset fidelity is not yet confirmed. See `docs/CS1X_RUNTIME_BUNDLE.md` for the evidence-gated bundle requirements and default location.

The test app is ad-hoc signed for local development and is not Developer ID signed or notarized. On first launch, macOS may require Control-click → Open.