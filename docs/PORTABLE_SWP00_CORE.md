# Portable SWP00 core: first migration milestone

This milestone moves MAME's Yamaha SWP00 sound device algorithms into a standalone C++ class. It is a source-level port of the upstream voice/DSP implementation, not yet a validated CS1x instrument emulator.

## Ported from MAME

- 32 sample-streaming voices.
- 16-bit, 12-bit, 8-bit and compressed 8-bit sample decoders.
- Sample interpolation and pitch/frequency modulation.
- Per-voice envelope, filter and LFO blocks.
- Per-voice gain, pan and dry/reverb/chorus/variation sends.
- MEG reverb, chorus and variation processing.
- SWP00 register read/write behavior via a portable 0x000–0x7ff register API.
- 24-bit little-endian waveform ROM reads.
- 44.1 kHz stereo float output.

The original MAME CPU, device, address-space, save-state, and audio-stream wrappers are not part of this portable core. The MAME voice/DSP algorithms are retained; only the host integration and ROM/audio interface were replaced. Register writes are applied before the next render call; a future event scheduler must split audio blocks at MIDI/control event timestamps to retain sample-accurate timing.

## Build and test

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel
    ctest --test-dir build --output-on-failure

The SWP00 smoke test validates register-pair/channel decoding, MEG offset/constant access, the SWP00 waveform-ROM byte port, the hardware phase reset value, deterministic silence with no keyed voices, and nonzero left/right output from a synthetic 16-bit PCM voice. This synthetic data is created inside the test and is not an original Yamaha sample dump. CI run 46484235967 passed both CTest tests and the archive/TD01 fixture validation.

## Known gaps

- No verified CS1x waveform ROMs have been included; set_wave_rom() accepts user-supplied bytes only.
- The CS1x's 4 MiB + 512 KiB ROM physical layout and any bus/address transformations are not yet represented as a named CS1x ROM map.
- No CS1x Performance-to-register translator exists yet.
- The synthetic PCM test validates the internal audio path only; no real-CS1x audio comparison has been performed.
- The MAME MEG block itself is a reimplementation of an internal DSP program, as documented upstream; this port does not make it more cycle-accurate.
- This is not yet integrated into AU/VST3/Standalone and must not be advertised as a finished sound plugin.

## Upstream provenance

MAME SWP00 source inspected on 2026-12-01:
https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp
