# DSP Preview versus native SWP00 MEG

## What is now audible

The RuntimeBundle can optionally select a small stereo software DSP audition stage after the SWP00 renderer:

- `room`: short room reverb;
- `hall`: longer hall reverb;
- `chorus`: modulated stereo delay/chorus;
- `hall_chorus`: chorus feeding a longer reverb;
- `off`: bit-transparent bypass.

The DSP processor is fixed-buffer, stereo float, 44.1 kHz and allocates no memory in its audio callback. Its wet mix is configured from 0–60 percent. The experimental QS300 and MU50 reference bundle builders select `hall_chorus` at 28 percent wet.

## Critical distinction

This is **software DSP preview after the SWP00 output**. It is not the native Yamaha SWP00 MEG. It does not write a guessed coefficient image to registers 0x180–0x1FF or 0x200–0x37F. The native MEG calibration path remains strict: it accepts only a complete effect image with DumpVerified provenance and an exact XG Effect1 state match.

The preview stage is intended to let users hear a spacious Hall/Chorus treatment while the actual Yamaha MEG coefficient path is being recovered from QS300 host firmware. It is not evidence that the CS1x or QS300 uses these exact reverb/chorus coefficients or this software algorithm.

## RuntimeBundle keys

Optional keys in `runtime.ini`:

```ini
dsp_preview=hall_chorus
dsp_preview_mix=28
dsp_preview_provenance=software_preview_post_swp00_not_native_meg
```

Allowed presets: `off`, `room`, `hall`, `chorus`, `hall_chorus`.

If the preset is not `off`, the exact provenance token above is mandatory. The wet percentage must be 0–60. Bundles without these keys remain dry and unchanged.

## Work still required for native MEG

QS300 firmware supplies MEG register-index maps and shows how the host commits 16-bit constants from runtime RAM. The index maps alone are not a complete coefficient image. The actual MEG constants are constructed from model-specific effect state. The next reverse-engineering stages remain:

1. trace the QS300 effect-parameter handler from input state through the runtime coefficient RAM at 0x600064;
2. identify the QS300 default Effect1 or a controlled parameter set;
3. reproduce the firmware's coefficient generation and MEG offset writes;
4. compare the resulting full image against a trace from a real QS300/MU50/CS1x device or a validated MAME execution trace;
5. only then add an explicitly QS300-sourced native MEG profile, and keep any CS1x mapping separately gated.

No native MEG profile is being claimed by this preview implementation.
