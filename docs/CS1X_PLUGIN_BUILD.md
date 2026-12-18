# CS1x AU and Standalone plugin shell

The `CS1xPlugin` CMake target uses JUCE 9.0.7 to build an Audio Unit instrument for Logic Pro and a macOS Standalone application.

Enable the targets with:

```sh
cmake -S . -B build-plugin -DCMAKE_BUILD_TYPE=Release -DCS1X_BUILD_PLUGINS=ON
cmake --build build-plugin --config Release --parallel
ctest --test-dir build-plugin --output-on-failure
```

For an Intel Monterey build, set `CMAKE_OSX_ARCHITECTURES=x86_64` and `CMAKE_OSX_DEPLOYMENT_TARGET=12.0`. The GitHub Actions workflow builds both formats, checks the Intel architecture and runs AU validation with `auval`.

## What this first shell does

- Presents a native JUCE editor and MIDI input monitor.
- Receives MIDI note-on/note-off events.
- Links the repository's native `cs1x_core` / SWP00 implementation.
- Persists the Diagnostic Sine switch in the host session.
- Keeps audio output silent by default. Optional Diagnostic Sine mode produces a simple sine voice only to verify MIDI input and audio output through AU/Standalone.

## What it does not yet do

This is a plugin/host integration milestone, not yet a playable CS1x emulation. The repository still lacks verified IC20/IC21 Wave ROM contents, the physical SWP00 address-window map, complete AWM2 sample-zone definitions and measured 16-register voice profiles. The editor reports that Wave ROM and voice maps are unavailable. The diagnostic sine is not represented as a factory patch and is off by default.

The native SWP00 renderer remains in `cs1x_core`; it must be supplied with valid sample bytes and complete calibrated register programming before it can reproduce CS1x preset voices. The next sound milestone is to bind validated local ROM dumps and verified sample/voice maps into the processor without file I/O or allocation in the audio callback.

## JUCE version

JUCE 9.0.7 is pinned in CMake for reproducible configuration. It is fetched at configure time and is not vendored into this repository.
