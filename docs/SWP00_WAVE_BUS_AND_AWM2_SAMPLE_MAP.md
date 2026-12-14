# SWP00 wave-bus map and AWM2 sample records

## What MAME establishes

The portable SWP00 core is based on MAME's SWP00 model. In the MAME source:
- the waveform bus is 24-bit address / 8-bit data;
- the streaming sample-address register holds a 24-bit byte address;
- the sample format register selects 16-bit PCM, packed 12-bit PCM, 8-bit PCM, or compressed 8-bit PCM;
- the `start` register is the count of samples before the loop point;
- the `loop` register is the number of samples in the loop; zero means one-shot;
- the address is byte-resolved.

Relevant source comments and code: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp (streaming block and sample-address access).

The sample-address register is the loop anchor: the stream starts at a negative sample position based on `start`, then advances to position zero. For a looping sample, position zero is the loop point and `loop` is the number of loop samples. For a one-shot, `loop=0` terminates playback when the pre-loop sample count reaches zero.

## New code

### `Swp00WaveBusMap`

The map is deliberately empty by default. A caller must add explicit windows that describe:
- physical ROM chip;
- base address visible on SWP00's 24-bit bus;
- byte offset inside that physical chip;
- window length;
- evidence level (`Hypothesis`, `SchematicVerified`, or `DumpVerified`);
- evidence/provenance note.

Windows may not overlap on the SWP00 bus and may not exceed the physical chip or 24-bit address-space bounds. Hypothesis windows are blocked by default at read time; tests can opt in explicitly. There is no built-in assumption that the extra 512 KiB chip follows Wave ROM 1 contiguously.

`materializeAddressSpace()` creates a 16 MiB, byte-addressable SWP00 view from the explicit windows, filling unmapped gaps with 0xFF. It refuses hypothesis-only windows by default and leaves the caller's previous output untouched on failure. `bindToSwp00()` moves that image into the SWP00 core without a second full-size copy. This keeps the per-sample DSP path as a direct vector lookup rather than a runtime callback. The physical ROM images remain separate in `Cs1xWaveRomSet`; materialization is only the logical bus view.

### `Awm2SampleMap`

Each sample record stores:
- the logical SWP00 data span and its encoded byte length;
- the loop-anchor address;
- pre-loop sample count and loop sample count;
- format (16/12/8-bit PCM or compressed 8-bit);
- source/evidence status and note.

The minimum encoded data size calculator follows the four SWP00 format families. Validation checks that the top two format-control bits agree with the selected format while retaining all lower bits verbatim. For packed 12-bit data, MAME decodes four samples from each six-byte group. The encoded span may include additional guard bytes needed by interpolation, so the catalogue stores the verified byte length rather than treating the minimum as an exact physical extent.

A sample record is not considered valid unless its entire encoded byte span is covered by eligible verified SWP00 bus windows. This keeps placeholder addresses out of the live playback path.

`encodeSwp00SampleRegisterWrites()` converts a validated record into the eight streaming-block writes for a selected SWP00 channel: start high/low, format control, sample address high/middle/low, and loop high/low. It refuses unverified records by default, rejects channels outside 0..31 and checks the 16-bit start/loop counter limits.

`Awm2VoicePlaybackPlan` retains the canonical sample address, start count, loop count and format-control byte alongside the prepared register writes. `applySwp00SampleRegisterWrites()` validates the channel, 24-bit sample address, expected register addresses and all eight values against those canonical fields before writing anything to the SWP00 instance. A malformed plan is rejected without partial register writes.

### SWP00 pitch pair

MAME's streaming-block code documents pitch as a 16-bit signed-exponent/12-bit-mantissa word and computes the phase step as `((word & 0x0fff) << (8 + sign_extend(word >> 12))) >> 4`. `swp00_pitch.hpp` exposes the matching decoder, nearest-step encoder and semitone/cents transposer. A voice zone may carry a calibrated root-key pitch word; the prepared plan retains the root and transposed words, and `applySwp00PitchRegisterWrite()` validates and writes the channel's 0x34/0x35 pair. The writer does not issue Key On.

`applySwp00PlaybackRegisters()` is the combined atomic setup path for the sample and pitch register groups; it deliberately stops before Key On.

The pitch conversion is generic SWP00 math. It does not discover the correct root pitch for a CS1x voice. Real zones must supply root-pitch words recovered from the AWM2 directory or measured against CS1x behavior. The test value 0x0800 is only a synthetic unity-step fixture.

## Separate MU50 reference read-footprint audit

The CS1x repository's `tools/extract_mu50_tables.py` now has a separate MU50 v1.05 reference path that mirrors MAME's nominal SWP00 sample reader for the MU50 16-byte firmware descriptors. It calculates DPCM, PCM8 and packed PCM12 byte intervals from the actual read operations, including PCM12's `sample_pos & 3` packed-word phase.

This MU50-derived audit is documented in [MU50_V105_TABLE_EXTRACTION.md](MU50_V105_TABLE_EXTRACTION.md). It was cross-checked against the saved 1,141-descriptor MU50 footprint report and the uploaded MU50 Wave ROM reference pair.

**Do not treat that result as a CS1x sample directory or physical map.** The MU50 firmware descriptor offsets are not CS1x PRE Performance metadata, and a successful 4 MiB MU50 waveform read audit does not prove how CS1x IC20 or IC21 is selected or addressed. The production `Awm2SampleMap` still requires CS1x-specific records and calibrated pitch/control data; `Swp00WaveBusMap` remains empty by default.

## Current CS1x hardware knowledge

The CS1x Service Manual pin description confirms MA0–MA23 (24 address bits) and MD0–MD7 (8 data bits) on SWP00. The DM board schematic places two Wave ROM devices on the same local sound section, but the precise chip-select / address-window connectivity has not yet been read with sufficient confidence to enter a production mapping. The new API therefore leaves the map empty until a schematic-verified or dump-verified window is supplied.

## Tests

The new CTest target uses synthetic ROM bytes and explicitly hypothetical mapping windows. It exercises:
- no implicit default mapping;
- per-chip bus windows and reads;
- 16 MiB materialization and zero-copy ownership transfer into SWP00;
- refusal to bind hypothesis-only windows by default and atomic failure behavior;
- end-to-end synthetic PCM16 playback from a physical chip image through the materialized SWP00 map, sample register encoder, key-on and stereo render.
- refusal to read hypothesis mappings unless explicitly allowed;
- overlap, chip-range, zero-size and 24-bit overflow rejection;
- one-shot and looping sample-record validation;
- byte-length checks for all SWP00 sample formats;
- duplicate record rejection and evidence-aware map coverage.

No Yamaha sample bytes or actual CS1x bus addresses are asserted by these tests. The end-to-end test demonstrates software wiring only, using an explicitly allowed hypothetical map and generated PCM bytes.
