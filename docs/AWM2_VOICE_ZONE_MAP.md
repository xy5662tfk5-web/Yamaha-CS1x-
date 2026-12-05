# AWM2 voice-zone map: Performance to sample preparation

## Purpose

The Performance decoder exposes a layer's bank MSB/LSB, normalized program number (1..128), output note after Note Shift, velocity, volume, pan and effect sends. The sample map separately exposes verified SWP00 sample spans. `Awm2VoiceMap` connects these by explicit multisample zones.

## Zone schema

Every `Awm2VoiceZone` records:
- bank MSB/LSB and 1-based CS1x Data List program number;
- inclusive key and velocity ranges;
- root key, optional fine tune in cents, and a calibrated root-key SWP00 pitch word (required; never guessed);
- referenced `Awm2SampleMap` sample ID;
- evidence grade and source note.

A zone is not a waveform. It only points from a documented voice selector/key/velocity rectangle to a sample record whose PCM address/format/loop metadata is managed separately.

## Resolution

`prepareLayerNote()` accepts a `LayerNoteRequest` from `routePerformanceNoteOn()`, selects the zone that matches bank/program/output-note/input-velocity and validates the referenced sample against the SWP00 wave-bus map. If valid, it emits an `Awm2VoicePlaybackPlan` containing the sample register writes plus note/root-key offset and Performance mix controls.

`applySwp00SampleRegisterWrites()` applies only the validated sample-stream block from a prepared plan. It checks the 24-bit address, target channel and every register/value pair against the plan's canonical source fields before performing any writes. It is atomic with respect to validation and does not issue Key On.

### SWP00 pitch conversion

MAME's SWP00 streaming block stores pitch as a 16-bit word with a signed 4-bit exponent and 12-bit mantissa. The step used by the renderer is:

`step = ((word & 0x0FFF) << (8 + sign_extend(word >> 12))) >> 4`

The new `decodeSwp00PitchStep()`, `encodeSwp00PitchStep()` and `transposeSwp00PitchWord()` functions implement this formula and convert a calibrated root pitch by the note-relative semitone offset and fine tuning in cents. The prepared plan retains both the calibrated root word and the resulting word. It also carries the exact original 0x29-byte Performance layer payload, unchanged, so all layer control fields (including AEG/FEG/PitchEG/filter/LFO bytes) survive into the prepared voice record even before their SWP00 conversion curves are known. `applySwp00PitchRegisterWrite()` writes the channel-specific 0x34/0x35 pair only after validating that the word still matches its root/offset metadata; it does not issue Key On. `applySwp00PlaybackRegisters()` validates both the eight sample-block writes and the two pitch writes before applying any of the ten writes, avoiding a partially configured sample/pitch state.

This solves the generic SWP00 register math, not the CS1x-specific root pitch data. Every real AWM2 zone still needs its actual root pitch value recovered from the ROM/sample directory or measured from the firmware/keyboard behavior. The unit tests use the documented unity-step test value 0x0800 only as a synthetic fixture; no actual preset zone is populated.

### Remaining Performance conversion

The exact CS1x velocity-sensitivity curve and mapping of AEG/FEG/filter/LFO into SWP00-native values remain separate reverse-engineering tasks.

Overlapping key+velocity rectangles for the same bank/program are rejected because this first resolver expects a single winning zone, not crossfaded velocity layers. Future evidence may justify a dedicated crossfade model.

## No guessed voice/sample data

The repository initially contains no CS1x wave dumps or recovered AWM2 multisample split directory. Therefore no preset zones are prepopulated. Tests use a synthetic sample, synthetic zone and an explicitly hypothetical bus map. Production zones must be added only after the physical Wave ROM and sample directory are recovered.

## Tests

The test covers zone selector/range validation, duplicate/overlapping zones, matching and non-matching Performance layer requests, sample reference checks, evidence gating, root-key offset, mix-parameter passthrough, raw 0x29-byte layer-payload preservation, sample/pitch encoding and atomic ten-register playback setup.


## Explicit SWP00 per-voice control profile

A zone may carry an optional Awm2VoiceControlBlock containing the 16 raw SWP00 channel-register values 0x20..0x2F in ascending order. This is separate from the Yamaha Performance offsets: the Data List AEG/FEG/PitchEG/LFO values are not copied into these registers or converted by a guessed curve. A profile requires its own evidence grade and non-empty provenance note. Hypothesis-only control profiles are rejected unless explicitly enabled. The normal Key On profile cannot have bit 7 set in register 0x28 (Decay Speed), because SWP00 interprets it as the release trigger.

The complete dispatcher requires this profile before starting a voice. If a zone lacks one, the layer result reports MissingVoiceControlProfile and no Key On is sent. The sample/pitch-only helper remains available for low-level tests and staged bring-up, but it is not considered a complete voice start.


## Multi-element boundary

Each `Awm2VoiceZone` and prepared `Awm2VoicePlaybackPlan` now carries a zero-based `elementIndex`. Zones may overlap in key/velocity only when they belong to different elements; overlapping regions within the same element remain invalid. This permits the catalogue to represent simultaneous elements without confusing them with key/velocity splits.

The legacy `prepareLayerNote()` API remains single-element and returns `MultipleMatchingElements` rather than silently selecting the first element. The grouped `prepareLayerNotes()` API prepares every matching element into a distinct SWP00 channel plan. The Performance dispatcher, XG Multi Part dispatcher and XG Drum Setup path can start those plans as one held-note group. Multi Part Poly / Same-Note Multi and Drum Setup keys allocate one idle SWP00 channel per matching element and apply Element Reserve to the physical channel count. Note Off, sustain, Hold 1, pitch bend and held-control updates traverse every element lease; Drum Setup also retains its per-key Receive Note Off, Key Assign, Alternate Group and Level/Pan/FX overrides. Multi-element Mono / Same-Note Single is explicitly rejected for now because its priority takeover and fallback restoration must keep matching elements synchronized. Runtime Bundle V3 adds a zero-based `elementIndex`; V2 remains backward-compatible and implies element 0. This is functional infrastructure only: it does not supply factory Wave IDs, sample splits or measured control profiles.

The Yamaha CS1x Data List EL counts provide an expected element count for the 128 XG Normal Bank 0 programs (76 voices with EL=1, 52 with EL=2). They do not identify sample IDs or the per-element key/velocity zones. See `docs/CS1X_FACTORY_AWM2_MAP_STATUS.md`.
