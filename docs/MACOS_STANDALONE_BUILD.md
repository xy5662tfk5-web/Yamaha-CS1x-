# Yamaha CS1x Standalone — macOS Intel test build

The optional \`CS1X_BUILD_STANDALONE\` target builds a native macOS \`.app\` around the same original vector CS1x front-panel editor as the AU. The first standalone target is Intel \`x86_64\` and has a macOS 12.0 deployment target for Monterey.

## What the standalone app does

- Opens as a normal macOS application; Logic Pro is not required.
- Displays the original CS1x SVG panel in the exact 2048×710 crop used by the supplied reference, with a native Performance bank/slot toolbar above it.
- When a complete Performance library directory is loaded, the toolbar lists only slots compatible with the active AWM2 voice map. Selecting a bank or Performance queues an atomic bank/slot change for the next audio block; the already-loaded ROM/DSP session is retained.
- Plays a test audition oscillator through the system CoreAudio default output (sine/saw/square; sine is the initial waveform).
- Accepts the 61 on-screen keys, pitch wheel, modulation wheel and parameter controls through the panel's transparent hit areas.
- Connects available CoreMIDI input sources when the app starts, with an independent MIDI 1.0 stream parser for each source. The parser handles Note/Control/Pitch messages, Program Change and Channel Pressure, running status, interleaved real-time bytes, SysEx boundaries and messages split across CoreMIDI packets.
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