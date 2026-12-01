# AWM2 voice-zone map: Performance to sample preparation

## Purpose

The Performance decoder exposes a layer's bank MSB/LSB, normalized program number (1..128), output note after Note Shift, velocity, volume, pan and effect sends. The sample map separately exposes verified SWP00 sample spans. `Awm2VoiceMap` connects these by explicit multisample zones.

## Zone schema

Every `Awm2VoiceZone` records:
- bank MSB/LSB and 1-based CS1x Data List program number;
- inclusive key and velocity ranges;
- root key and optional fine tune in cents;
- referenced `Awm2SampleMap` sample ID;
- evidence grade and source note.

A zone is not a waveform. It only points from a documented voice selector/key/velocity rectangle to a sample record whose PCM address/format/loop metadata is managed separately.

## Resolution

`prepareLayerNote()` accepts a `LayerNoteRequest` from `routePerformanceNoteOn()`, selects the zone that matches bank/program/output-note/input-velocity and validates the referenced sample against the SWP00 wave-bus map. If valid, it emits an `Awm2VoicePlaybackPlan` containing the sample register writes plus note/root-key offset and Performance mix controls.

`applySwp00SampleRegisterWrites()` applies only the validated sample-stream block from a prepared plan. It checks the 24-bit address, target channel and every register/value pair against the plan's canonical source fields before performing any writes. It is atomic with respect to validation and does not issue Key On.

The plan deliberately does not convert semitone offset/fine tune into a SWP00 pitch register value: that conversion profile must be measured or derived from the CS1x control path. It also does not apply the exact Performance velocity-sensitivity curve or translate AEG/FEG/filter/LFO into their SWP00-native values. Those remain separate reverse-engineering tasks.

Overlapping key+velocity rectangles for the same bank/program are rejected because this first resolver expects a single winning zone, not crossfaded velocity layers. Future evidence may justify a dedicated crossfade model.

## No guessed voice/sample data

The repository initially contains no CS1x wave dumps or recovered AWM2 multisample split directory. Therefore no preset zones are prepopulated. Tests use a synthetic sample, synthetic zone and an explicitly hypothetical bus map. Production zones must be added only after the physical Wave ROM and sample directory are recovered.

## Tests

The test covers zone selector/range validation, duplicate/overlapping zones, matching and non-matching Performance layer requests, sample reference checks, evidence gating, root-key offset, mix-parameter passthrough and sample-register encoding.
