# Research status (initial scaffold)

Last updated: 2026-11-30

## Verified project decisions

- Target product: Yamaha CS1x.
- Target host: Intel Mac / x86_64, macOS Monterey 12.7.6 compatibility target.
- Planned deliverables: AU, VST3 and Standalone; Logic Pro is the primary host for validation.
- First priority is sound generation and original-data fidelity, not UI work.
- No ROM images are included in this repository.

## Research leads — not yet accepted as CS1x ROM matches

- MAME contains a Yamaha MU10 `xr709a0.ic11` image with size `0x400000`, CRC32 `4261c0bc`, SHA-1 `5286b933976f9e3a9ca82523b8d591b616cf9479`. It is a **MU10** ROM declaration. Do not label it a CS1x ROM until physical chip markings, wiring/address mapping and content identity are independently confirmed.
- MAME's MU50 and DB50XG drivers declare two 2 MiB wave ROM regions with hashes `d4adbc7e / 32f653c7644d060f5a6d63a435ae3a7412386d92` and `7b68f475 / adf68689b4842ec5bc9b0ea1bb99cf66d2dec4de`. These are valuable comparison candidates, not proof of CS1x compatibility.
- MAME's `swp00.cpp` and `swp00.h` are an implementation/reference for the Yamaha SWP00 device. The CS1x board's actual sound-chip identity and register-level compatibility must be verified from primary CS1x service documentation and board photos before adapting this device as the CS1x engine.

## Open blockers

1. Confirm exact CS1x board revision and all relevant IC markings from primary service documentation and/or physical board photos.
2. Identify and legally obtain verified dumps for every required waveform ROM and main program ROM.
3. Reconcile MAME candidate hashes against actual CS1x chip labels and data-bus organization.
4. Build a complete waveform map: sample start, loop points, encoding, root key, key/velocity zones and any multisample splits.
5. Determine whether the CS1x uses SWP00 or another Yamaha/custom sound engine; document the evidence.
6. Validate voice allocation, envelopes, filters, LFOs, effects and Performance layering against a real instrument or trusted captures.

## Acceptance rule

A feature is marked **implemented** only when code exists and has a reproducible test. A ROM is marked **verified** only when its provenance, size, chip identity, bus transformation and cryptographic hashes are recorded. A sound is marked **CS1x-matched** only after comparison against a real CS1x reference recording or measured behavior.
