# Yamaha CS1x Emulator

An independent research and development project for a software instrument inspired by, and aiming for behavioral compatibility with, the Yamaha CS1x.

**Current status: research scaffold only. This is not yet a working CS1x emulator.** No Yamaha firmware or waveform ROM images are included. The project deliberately does not replace missing ROM content with unrelated samples or claim that placeholder DSP is authentic AWM2.

## Goals

- Reconstruct the CS1x's documented Performance, Voice, MIDI and SysEx behavior.
- Identify and validate the correct ROM images from legitimate board dumps.
- Build a sample-based audio engine around verified CS1x data and measured behavior.
- Investigate the Yamaha sound hardware and reuse compatible, license-compliant research where appropriate.
- Deliver macOS Intel (x86_64, Monterey 12.7.6 target) builds for AU, VST3 and Standalone, with Logic Pro compatibility.

## Important terminology

AWM2 is Yamaha's sample-based synthesis technology, not a single universally identical chip implementation. The exact CS1x hardware configuration must be confirmed against the CS1x service manual and physical board markings before treating another Yamaha instrument's ROM or firmware as interchangeable.

The MAME `SWP00` implementation is a valuable reference for the SWP00 sound chip. It must **not** be assumed to be an exact drop-in CS1x implementation until the CS1x board/chip identity and register behavior are confirmed.

## Repository layout

```text
include/cs1x/     Public C++ interfaces
src/              Portable C++ research core (currently ROM inspection only)
tests/            Smoke tests
roms/             Empty location for user-supplied ROM dumps; binaries are ignored
tools/            ROM hash/size audit utility
docs/             Hardware, ROM, DSP and research notes
```

## Build the current scaffold

Requires CMake 3.20+ and a C++17 compiler.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build --output-on-failure
```

On an Intel Mac, use an x86_64 terminal/toolchain. The current scaffold does not yet build an AU/VST3 plugin and does not produce sound.

## Inspect a ROM dump

Place a dump you are authorized to use under `roms/` (ROM binaries are excluded from Git), then run:

```bash
python3 tools/rom_audit.py roms/your_dump.bin
```

The tool reports file size, CRC32, SHA-1 and SHA-256. A matching hash proves identity only against a known reference hash; a filename or chip label alone does not establish authenticity.

## ROM policy

Do not commit Yamaha firmware, Wave ROM contents, service-manual scans, or other copyrighted dumps unless you have the necessary rights. Keep private/local ROM files under `roms/`; `.gitignore` excludes binary images by default. Record hashes and provenance in `docs/ROM_MANIFEST.md` without uploading the image itself.

## Research references

- MAME SWP00 sound device: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp
- MAME SWP00 interface: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.h
- MAME Yamaha MU10 driver and ROM declarations: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu10.cpp
- MAME Yamaha MU50 driver and ROM declarations: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu50.cpp
- Yamaha CS1x documentation should be treated as the primary source for CS1x-specific facts; add exact revision/page references to `docs/REFERENCES.md` as they are verified.

See `docs/RESEARCH_STATUS.md` before making assumptions about compatibility.

## Licensing

Original project files are offered under the MIT License. Third-party code and documentation remain under their own licenses. No MAME source has been copied into this initial scaffold; if MAME code is incorporated later, preserve its BSD-3-Clause notice and document the provenance of each imported file.
