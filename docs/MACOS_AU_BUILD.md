# macOS Intel Audio Unit v2 development build

The optional `CS1X_BUILD_AU` target creates an AUv2 Music Device component with a native Cocoa/WebKit editor. GitHub Actions targets Intel `x86_64` and a macOS 12.0 deployment target for Monterey compatibility.

## Exact CS1x front panel

The visible editor uses the original vector artwork from the supplied SVG project. The artwork is not redrawn: the SVG's viewBox is cropped to the exact 2048×710 framing of the supplied reference screenshot and rendered at that aspect ratio. All visible lettering, switches, display, numeric controls, wheels, wooden background, blue faceplate and keybed are retained as drawn. The editor overlays only transparent hit areas for the knobs, pitch/modulation wheels and 61 key positions.

The compressed source asset is `ui/cs1x-front-panel.svg.gz`; CMake decompresses it into the Cocoa view bundle as `cs1x-front-panel.svg`.

## Local build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DCS1X_BUILD_TESTS=ON -DCS1X_BUILD_AU=ON \
  -DCMAKE_OSX_ARCHITECTURES=x86_64 \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
```

The component is created at `build/CS1x.component`. Install it into the user Audio Units folder:

```sh
mkdir -p "$HOME/Library/Audio/Plug-Ins/Components"
cp -R build/CS1x.component "$HOME/Library/Audio/Plug-Ins/Components/"
```

Restart Logic and rescan Audio Units if needed. The CI bundle is ad-hoc signed for local development; it is not Developer ID signed or notarized.

## Audio-engine fidelity boundary

The AU still uses a clearly labelled Audition Tone source (sine/saw/square) to validate the AU host, MIDI, editor and packaging path. The AU render callback does not yet call the portable SWP00 core. The visible panel is the supplied original vector artwork; factory Wave ROM, Performance/Multi voice maps and verified CS1x-to-SWP00 transfer curves remain separate sound-engine integration work.

Apple AudioUnitSDK is pinned to commit `bd98b31feff57a15989fcfab4cd86dc63382b1ac`; its Apache-2.0 license is packaged with the component.