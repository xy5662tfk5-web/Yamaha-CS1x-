# Research status

Last updated: 2026-12-01

## Project target

- Product: Yamaha CS1x.
- Host target: Intel Mac / x86_64, macOS Monterey 12.7.6.
- Planned deliverables: AU, VST3 and Standalone; Logic Pro is the primary host for validation.
- Priority: original Performance behavior and sound-data fidelity, not UI work.
- No Yamaha firmware or waveform ROM images are distributed in this repository.

## Implemented and tested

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

- CMake builds the core library and cs1x_inspect.
- CTest smoke tests cover checksum calculation, a non-canonical edit-buffer packet order, 319-byte single Performance, 317-byte bank record, 128-slot parsing, corruption rejection, and byte-identical bank reconstruction.
- GitHub Actions run 46475705696 completed successfully on 2026-11-30. C++ build/tests, both archive inspections, and C++ inspection of all extracted Performance fixtures and the 128-slot bank passed.

## Research leads — not verified as CS1x ROM matches

- MAME contains a Yamaha MU10 xr709a0.ic11 image with size 0x400000, CRC32 4261c0bc, SHA-1 5286b933976f9e3a9ca82523b8d591b616cf9479. It is a MU10 ROM declaration. Do not label it as a CS1x ROM until physical chip markings, wiring/address mapping and content identity are independently confirmed.
- MAME MU50/DB50XG wave ROM images are useful cross-device comparison candidates, not proof of CS1x compatibility.
- MAME's SWP00 implementation is a reference for the Yamaha SWP00 device. Do not assume it is an exact CS1x engine until the CS1x board sound-chip identity and register behavior are established from primary documentation and board evidence.

## Open blockers

1. Confirm the exact CS1x main PCB revision and all relevant IC markings against primary service documentation and board photos.
2. Identify and legally obtain verified dumps for the Main ROM and each waveform ROM.
3. Reconcile cross-model ROM candidates against actual CS1x chip labels, bus organization and hashes.
4. Recover the PCM map: sample start/end, loop points, encoding, root key, key/velocity zones and multisample splits.
5. Establish the actual CS1x sound-generator ASIC / DSP architecture. Do not treat “AWM2” or the existence of a SWP00 implementation as a complete chip identification.
6. Implement and compare pitch, envelopes, filters, LFO, voice allocation and effect routing against a real CS1x or trusted captures.
7. Add host integration and build AU/VST3/Standalone for Intel macOS Monterey after the audio engine is sufficiently stable.

## Current limitation

The repository now has a useful, tested Performance/SysEx importer and a CLI for inspecting real CS1x parameter data. **It is not yet an audible CS1x emulator and does not yet generate sound.** The uploaded Performance banks are synthesis parameters, not PCM waveforms; they cannot replace missing waveform ROM data.

## Acceptance rules

- A feature is “implemented” only when code exists and a reproducible test passes.
- A ROM is “verified” only when provenance, size, chip identity, bus transformation and cryptographic hashes are recorded.
- A sound is “CS1x-matched” only after comparison against a real CS1x recording or measured behavior.
