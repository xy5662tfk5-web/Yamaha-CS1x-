# Intel Mac core build

The `macOS Intel Core Build` GitHub Actions workflow builds the current portable CS1x/SWP00 core on the Intel `macos-15-intel` runner.

## Build target

- Architecture: `x86_64`
- Minimum deployment target: macOS 12.0 (Monterey)
- Configuration: Release
- Checks: full CTest suite and the MU50 metadata-extractor Python tests

## Artifact

The workflow uploads `CS1x-Intel-Mac-Core.zip` as a 30-day GitHub Actions artifact. The package contains:

- `bin/cs1x_inspect`: command-line SysEx/Performance inspector.
- `lib/libcs1x_core.a`: portable static C++ core.
- `tools/`: ROM audit and Wave ROM comparison scripts.
- `docs/`: ROM manifest and Performance/Multi/Arpeggiator technical notes.

The workflow explicitly verifies that the executable contains an x86_64 slice and reports the macOS deployment load command.

## Important limitation

This package is **not** an AU, VST3 or graphical Standalone music instrument. The repository does not yet contain a plugin processor/editor or AU/VST3/Standalone CMake targets. The core is not yet a complete playable CS1x because the verified factory Wave ROMs, complete AWM2 sample map and measured CS1x SWP00 voice profiles are still missing. The README included in the artifact repeats this limitation.

The intended next plugin milestone is a JUCE host integration that consumes the sample-frame MIDI path, uses the SWP00 renderer at the required 44.1 kHz rate, handles audio/MIDI callback lifecycle without allocations or locks, and packages AU, VST3 and Standalone formats. That must not be represented as complete until it plays verified CS1x wave data and is tested in Logic on Monterey.
