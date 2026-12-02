# Yamaha CS1x Standalone — macOS Intel test build

The optional \`CS1X_BUILD_STANDALONE\` target builds a native macOS \`.app\` around the same original vector CS1x front-panel editor as the AU. The first standalone target is Intel \`x86_64\` and has a macOS 12.0 deployment target for Monterey.

## What the standalone app does

- Opens as a normal macOS application; Logic Pro is not required.
- Displays the original CS1x SVG panel in the exact 2048×710 crop used by the supplied reference.
- Plays a test audition oscillator through the system CoreAudio default output (sine/saw/square; sine is the initial waveform).
- Accepts the 61 on-screen keys, pitch wheel, modulation wheel and parameter controls through the panel's transparent hit areas.
- Connects available CoreMIDI input sources when the app starts, so an attached MIDI keyboard can play it.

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

This is a **standalone test application**, not yet a complete CS1x emulation. It uses a lightweight sine/saw/square audition oscillator for the standalone audio callback. The application does not yet call the portable SWP00 core or reproduce factory CS1x presets. Original Wave ROM and verified factory Performance/Multi voice maps remain required for that next integration step.

The test app is ad-hoc signed for local development and is not Developer ID signed or notarized. On first launch, macOS may require Control-click → Open.