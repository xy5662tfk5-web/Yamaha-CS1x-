# Research status

Last updated: 2026-12-01

## Project target

- Product: Yamaha CS1x.
- Host target: Intel Mac / x86_64, macOS Monterey 12.7.6.
- Planned deliverables: AU, VST3 and Standalone; Logic Pro is the primary host for validation.
- Priority: original Performance behavior and sound-data fidelity, not UI work.
- No Yamaha firmware or waveform ROM images are distributed in this repository.

## Implemented and tested

### Portable SWP00 sound core

- Ported the MAME SWP00 voice and MEG DSP implementation into a standalone C++17 class, without MAME device, machine, address-space, save-state or audio-stream dependencies.
- 32 streaming voices with 16-bit, 12-bit, 8-bit and compressed 8-bit sample decoding, interpolation and pitch/frequency modulation.
- Per-voice envelope, filter, LFO, gain, pan and dry/reverb/chorus/variation sends.
- MEG reverb, chorus and variation processing retained from the MAME source reimplementation.
- Portable 0x000–0x7ff register read/write interface, 24-bit waveform-ROM byte access, and 44.1 kHz stereo float renderer.
- Wave ROM setter accepts up to the SWP00 24-bit address space; no CS1x ROM dumps or proprietary sample content are bundled.
- `cs1x_swp00_test` validates even/odd register-pair decoding, MEG offset/constants, the waveform-ROM byte port, hardware reset values, deterministic silence with no keyed voices, and nonzero stereo PCM output from an invented 16-bit test waveform.

### Performance / SysEx layer

- C++17 SysEx stream splitter for concatenated F0...F7 packets.
- Yamaha manufacturer and CS1x model-ID recognition.
- Observed 7-bit checksum verification for CS1x model 0x4B packets.
- Seven-message Performance parser for temporary/edit-buffer page 0x60 and bank page 0x70.
- Variable packet-order handling for MIDI-recorded edit-buffer snapshots.
- 317-byte bank-record and 319-byte individual/edit-buffer Performance formats.
- Preservation of the original order of all seven messages and the raw eight-byte Performance name.
- 128-slot bank parser with preamble/trailer retention and byte-stream serialization.
- Command-line inspector: cs1x_inspect.

### Real data validated

- The 4 CS1x Editor 1.2 bank files: 512 records, all checksum-valid.
- 8 unique 128-slot bank streams from Performances.zip: 1,024 records, all checksum-valid.
- Combined earlier collection: 12 complete bank sources, 1,536 record copies, 1,316 distinct record payloads by SHA-256.
- TD01-CS1xYE tutorial floppy: 30 MIDI files parsed; six new 319-byte temporary Performance snapshots extracted and checksum-validated:
  - Ap-DEMO1
  - Ap-DEMO2
  - Ap-DEMO3
  - Dist Kik
  - Synchord
  - SweepRun
- TUTORPFM.MID: 128 records extracted; each record checksum-valid. The extracted records match the earlier TutorialPFM.syx bank 128/128.
- The C++ CLI has been run against all six extracted individual snapshots and the reconstructed 128-slot bank.

### Automated validation

- CMake builds `cs1x_core`, `cs1x_inspect` and `cs1x_swp00_test`.
- CTest covers the SysEx checksum/Performance/bank parser and the portable SWP00 register map, ROM port, reset and silent render path.
- GitHub Actions run `46484235967` completed successfully after the synthetic-voice test and even/odd register-decode fix: all C++ build targets, both CTest tests, archive inspections, TD01 MIDI parsing, and validation of extracted Performance fixtures passed with no C++ compiler warnings.

## Hardware identity — confirmed from the June 1996 CS1x Service Manual

- Sound generator: **TC170C120SF-003 (Yamaha code XQ036A00), SWP00**.
- Main CPU: **HD6413002FP16 (XQ375A00)**.
- Wave ROM 1: **MX23C3210MC-12, 32 Mbit = 4 MiB**.
- Wave ROM 2: **MSM534021B, 4 Mbit = 512 KiB**.
- Main ROM: **272AV***, 8 Mbit = 1 MiB.
- Total waveform capacity: **36 Mbit = 4.5 MiB**, matching the published CS1x specification.
- The MAME SWP00 device is therefore a justified implementation reference for the CS1x ASIC. The remaining question is porting/validating its behavior in the CS1x context, not identifying whether the CS1x uses SWP00.

## Cross-model leads — relevant but not yet ROM-verified

- The MAME MU50 driver uses the same SWP00 ASIC and is a useful reference for XG host programming. It declares a 4 MiB sample region made from two 2 MiB ROMs (`xq057c0.ic18`, `xq058c0.ic19`); MAME comments that those images are identical to the DB50XG ROMs.
- Contemporary CS1x reviews state that its GM/XG voices are sourced from the MU50. This supports using the MU50 set as an **XG-only comparison/fallback**, but it does not prove that the physical MU50 ROM files are byte-identical to CS1x Wave ROM 1 or establish the CS1x address wiring.
- The CS1x differs from the MAME MU50 machine: CS1x specifies an HD6413002FP16 CPU, 1 MiB Main ROM and 4.5 MiB waveform ROM; the MAME MU50 driver uses an H8/3003 at 10 MHz, a 512 KiB CPU ROM region and 4 MiB waveform ROM. The MU50 machine configuration/firmware is not a CS1x driver.
- MAME's SWP00 source describes an AWM2 sample engine plus internal MEG effects DSP. The MEG program is internal and not dumpable; MAME documents a reimplementation. It is not yet proven cycle-accurate or output-identical to a physical CS1x.
- MAME contains a Yamaha MU10 `xr709a0.ic11` image (size 0x400000, CRC32 4261c0bc, SHA-1 5286b933976f9e3a9ca82523b8d591b616cf9479). Keep it classified as MU10 data unless a separate hardware/content comparison establishes a CS1x match.

## Open blockers

1. Confirm the actual target board revision and fitted IC markings against the service-manual revision and board photographs.
2. Legally obtain verified dumps of the CS1x Main ROM and both waveform ROMs; record chip provenance, raw size and hashes.
3. Compare MU50's 4 MiB Wave ROM data with CS1x Wave ROM 1, including any byte-order/address transformation.
4. Recover the PCM map: sample start/end, loop points, encoding, root key, key/velocity zones and multisample splits, especially for the additional 512 KiB region.
5. Compare the portable SWP00 register semantics, timing and audio output against real-CS1x captures; synthetic PCM playback now validates the complete internal render path, but not Yamaha ROM mapping or authentic CS1x timbres.
6. Decode the CS1x CPU-side control path: Performance/Layer setup, arpeggiator, panel scans and SWP00 register writes. A native plugin can implement this control layer without booting the original H8 firmware; a complete MAME machine would require it.
7. Compare pitch, envelopes, filters, LFO, voice allocation, effects and output against a real CS1x or trusted captures.
8. Add host integration and build AU/VST3/Standalone for Intel macOS Monterey after the audio core is sufficiently stable.

## Current limitation

The repository now has a tested portable SWP00 voice/MEG renderer plus the tested Performance/SysEx importer. The renderer can generate stereo float audio from waveform data and SWP00 register programming, but **the project is not yet an audible CS1x instrument**: there are no verified CS1x waveform dumps, no Performance-to-SWP00 voice/register translator, no arpeggiator/control layer, no real-CS1x audio comparison and no AU/VST3/Standalone plugin. The uploaded Performance banks are synthesis parameters, not PCM waveforms; they cannot replace missing waveform ROM data.

## Acceptance rules

- A feature is “implemented” only when code exists and a reproducible test passes.
- A ROM is “verified” only when provenance, size, chip identity, bus transformation and cryptographic hashes are recorded.
- A sound is “CS1x-matched” only after comparison against a real CS1x recording or measured behavior.
