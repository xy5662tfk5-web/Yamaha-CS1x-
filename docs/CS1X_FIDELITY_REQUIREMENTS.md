# Yamaha CS1x Fidelity Requirements

## Mission

The target is the Yamaha CS1x itself, not a generic XG module, MU10/MU50 derivative, or sound-alike. Any borrowed implementation must be treated as an implementation reference and verified against CS1x hardware documentation, ROMs, SysEx behavior, or measurements.

## Non-negotiable identity constraints

- Main CPU: HD6413002FP16, H8/3002, 16 MHz (CS1x DM board).
- Tone generator: TC170C1205F-003 SWP00 at 33.8688 MHz.
- Main program ROM: IC15, 8 Mbit (1 MiB nominal); do not substitute MU-series CPU firmware.
- Wave ROM 1: IC20, MX23C3210MC-12 / XR709A00, 32 Mbit (4 MiB).
- Wave ROM 2: IC21, MSM534021B / XS291A00, 4 Mbit (512 KiB).
- Work SRAM: IC16 and IC17, each 256 Kbit (32 KiB); together 64 KiB across the bus lanes.
- Keyboard-side controller and panel scan logic must follow the CS1x board topology; do not replace the whole control system with an invented generic serial controller.
- Performance, Multi, Scene morph, arpeggiator, six knobs, MIDI and effects behavior must follow CS1x documentation and observed behavior.

## Rules for borrowing code

1. MAME MU10/MU50 sources may be used to understand the SWP00 device API, H8 integration patterns, ROM region organization, and tested emulator conventions.
2. Never copy their CPU clock, firmware ROM, address map, RAM layout, Wave ROM population, preset bank, or model-specific behavior without independent CS1x evidence.
3. Shared SWP00 silicon does not imply identical register initialization, wave address wiring, ROM contents, or host address decode.
4. The 4 MiB image assembled from MU50 files is a reference candidate for CS1x IC20 based on matching part marking and hashes, not a verified CS1x physical dump. It must be labeled as provisional until a CS1x dump or authoritative cross-check is available.
5. IC21 remains unknown until its actual image or authoritative equivalent is found.
6. No synthetic waveform, placeholder preset, MU50 factory voice, or generic XG patch may be presented as an original CS1x factory sound.

## Evidence labels

Every hardware/software claim and asset must be tagged in engineering notes as one of:
- **CONFIRMED-CS1X** — directly supported by CS1x service documentation, physical dump, or repeatable measurement.
- **CROSS-MODEL-REFERENCE** — borrowed from MU10/MU50/other Yamaha model; useful but not proof of CS1x behavior.
- **PROVISIONAL** — plausible interpretation awaiting schematic trace or measurement.
- **PLACEHOLDER** — temporary test implementation; never described as authentic.

## Implementation order

1. Complete CS1x DM schematic net trace: H8 chip-selects, IC9 decoder outputs, SRAM CE/OE/WE, SWP00 CS2 host decode, Wave Row bus to IC20/IC21.
2. Establish the actual CS1x CPU address map. Keep unknown windows explicitly unmapped or instrumented; do not guess from MU10.
3. Implement a dedicated `ymcs1x` MAME machine driver using H8/3002 at 16 MHz and SWP00 at its documented clock. Reuse device code, not another model's map.
4. Load only CS1x-confirmed program/wave ROM assets. Provisional IC20 and unknown IC21 must be separately identified in configuration and logs.
5. Reconstruct CS1x boot and device initialization from the real IC15 ROM or physical bus captures.
6. Validate MIDI, Performance (four layers), Multi Parts, Scenes/morph, arpeggiator, controllers, effects, and factory presets against the actual instrument or trusted recordings/SysEx.
7. Integrate the validated engine into the existing AU/Standalone plugin only after the standalone engine passes repeatable tests.

## Acceptance criteria

A build is not called a CS1x emulator merely because it boots, produces sound, or uses SWP00. It must:
- execute CS1x-specific firmware or a demonstrably equivalent, documented model-specific implementation;
- use the CS1x hardware clocking and verified address/bus topology;
- reproduce CS1x factory programs and Performance/Multi behavior without MU-series substitutions;
- pass repeatable reference comparisons for representative factory sounds, velocity/key ranges, envelopes, filters, effects, and modulation;
- keep all unverified ROM/map behavior visibly marked as provisional.

## Current known gaps

- No verified CS1x IC15 firmware dump in the currently inspected project archives.
- IC21 physical Wave ROM dump not located.
- IC20 4 MiB MU50/MU10-matching candidate is not a direct CS1x dump.
- Exact IC9 output-to-chip-enable wiring and complete H8 address decode still need pin-to-net trace.
- SWP00 host register base and any mirrors must not be assumed from MU10.
