# macOS Intel Audio Unit v2 development build

The optional \`CS1X_BUILD_AU\` target creates an AUv2 Music Device component with a native Cocoa/WebKit editor. The GitHub Actions build targets Intel \`x86_64\` and sets a macOS 12.0 deployment target for Monterey compatibility.

## Local build

\`\`\`sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \\
  -DCS1X_BUILD_TESTS=ON -DCS1X_BUILD_AU=ON \\
  -DCMAKE_OSX_ARCHITECTURES=x86_64 \\
  -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
\`\`\`

The component is created at \`build/CS1x.component\`. Install it into the user Audio Units folder:

\`\`\`sh
mkdir -p "$HOME/Library/Audio/Plug-Ins/Components"
cp -R build/CS1x.component "$HOME/Library/Audio/Plug-Ins/Components/"
\`\`\`

Restart Logic and rescan Audio Units if needed. The CI bundle is ad-hoc signed for local development; it is not Developer ID signed or notarized.

## Audio-engine fidelity boundary

The first AU target verifies the host-facing Music Device, MIDI note input, stereo render callback, WebKit editor and x86_64 packaging. Its sound source is explicitly labelled **Audition Tone**: selectable sine, saw and square wave with independent audition attack/release controls.

This is not authentic CS1x preset audio. The repository still lacks the complete verified CS1x Wave ROM set, factory Performance/Multi zone maps and production CS1x-to-SWP00 transfer curves. The AU render callback does not yet call the portable SWP00 core. UI status text intentionally reports those resources as missing/pending.

Apple AudioUnitSDK is fetched at pinned commit \`bd98b31feff57a15989fcfab4cd86dc63382b1ac\`; its Apache-2.0 license is copied into the component's Resources directory for redistribution notices.