# SWP00 Performance voice dispatcher

Swp00VoiceDispatcher is the bridge between the four-layer Performance router, explicit AWM2 zone/sample maps and SWP00's 32 streaming channels.

## Note On

`noteOn(performance, midiChannel, note, velocity)`:

1. Calls `routePerformanceNoteOnInto()` and collects the enabled Performance layers whose key/velocity windows accept the incoming note.
2. Probes the AWM2 zone map for every layer. A layer may select one zone for each matching `elementIndex` (0–3); key/velocity splits are resolved independently within each element.
3. Counts the selected elements and reserves that many envelope-inactive SWP00 channels. No active voice is stolen.
4. Builds an independent playback plan for each element, including its sample stream, calibrated 0x34/0x35 pitch pair and explicit evidence-tagged 16-byte SWP00 control profile for registers 0x20..0x2F.
5. Validates the complete selected element set before the first Key On, then starts each element on its own SWP00 channel.
6. Stores every element channel/zone lease under one held MIDI-note group, while the per-layer result exposes `elementCount`, `elementChannels[]` and `elementZoneIds[]`. The legacy `channel` and `voiceZoneId` fields refer to element 0 / the first selected element.

An unmapped layer is reported without preventing another mapped layer from starting. A voice that selects two simultaneous elements therefore consumes two physical SWP00 channels; four enabled Performance layers may consume more than four channels in total. The pool remains bounded by the 32 physical SWP00 channels. A failed element plan or missing control profile prevents that layer from being treated as fully started; diagnostic status reports any partial hardware start failure.

## Note Off

noteOff(midiChannel, note, releaseSpeedByLayer) matches the oldest held Performance note group for that MIDI channel and key (FIFO for repeated equal notes); noteOffMultiPart() does the same within XG Multi groups. The unified panel mode renderer uses noteOffEitherModeInto(), which finds the oldest matching held key across both engines before selecting the matching release path. Thus duplicate pitches held across a Performance/Multi mode switch still release in original press order. It checks each group's channel envelope and issues the SWP00 release sequence only for channels still active. The MIDI-held group is removed; SWP00 retains the channel until its release envelope becomes inactive, at which point a later Note On can reuse it. Before reusing a released channel, the dispatcher restores the channel's pre-release Decay Speed and Decay Level bytes; SWP00's Key On path interprets a lingering Decay Speed bit 7 as immediate release. If a one-shot envelope becomes inactive before its physical MIDI Note Off, channel reassignment detaches that stale lease from the older held-note group. Its eventual Note Off then cannot release a newer sound on the same channel.

releaseSpeedByLayer contains four 7-bit SWP00 release-speed bytes indexed by Performance layer 0..3. The dispatcher does not convert the raw CS1x AEG Release parameter into this byte. That conversion is not yet evidenced; the host must supply it or leave note release disabled until the mapping is recovered.

## Limits

- Performance allocation remains first inactive SWP00 channel, ascending 0..31. Multi allocation is reserve-aware: before assigning an idle channel to Part P, the dispatcher counts active owned Multi elements (including Release tails) and preserves enough idle channels for every other Part to reach its XG Element Reserve. A reserve-blocked allocation is reported distinctly from a genuinely full 32-channel pool. No active voice is stolen. Original voice-priority/stealing is not claimed.
- Each Performance layer may start several simultaneous AWM2 elements. For a given note/velocity, at most one zone may match within each element; non-overlapping key/velocity splits within an element are supported. Every selected element uses its own SWP00 channel and playback plan, but all elements from one MIDI key event share one held-note group and one Note Off/Sustain lifecycle.
- Velocity sensitivity and CS1x-to-SWP00 AEG/FEG/PitchEG/filter/LFO/mixer conversion are still not inferred from layer bytes. Control registers must be supplied as explicit per-zone profiles with evidence; the current synthetic test profile is not Yamaha preset data.
- When an inactive channel is reused, stale leases in older still-held MIDI note groups are removed. A pre-release Decay Speed/Level pair is also restored before Key On so the old release-trigger bit cannot cause an immediate-release retrigger. This prevents a late Note Off for an ended one-shot from releasing a newer voice on the reused channel.
- Calls that inspect/write SWP00 state must be serialized against render() and other register access. No sample-accurate audio-thread scheduler is implemented.
- Tests use invented PCM/sample addresses, a synthetic Performance and an explicitly hypothetical SWP00 control profile. They validate event/register plumbing and a full synthetic PCM-to-stereo render through the dispatcher, not original CS1x waveform or preset sound.

See AWM2_VOICE_ZONE_MAP.md and SWP00_KEYON_RELEASE.md.


## MIDI Note On zero velocity and All Notes Off

`dispatchMidiNoteOn()` implements the MIDI 1.0 convention that a Note On
message with velocity zero is a Note Off. Non-zero velocity messages enter the
normal Performance-to-SWP00 Note On path; zero-velocity messages enter the same
FIFO-held-note Note Off path, preserving the original MIDI input channel and
key association.

`allNotesOff(channel, releaseSpeedByLayer)` soft-releases all held note groups
on one MIDI input channel, including repeated equal notes. It uses the same
per-layer SWP00 release-speed bytes as individual Note Off and leaves channels
occupied until the envelopes finish. This implements All Notes Off / CC 123
semantics; it is not the immediate All Sounds Off / CC 120 operation.


## Sustain pedal (MIDI CC64)

`setSustainPedal(channel, value)` follows the MIDI 1.0 CC64 threshold:
values 64..127 engage sustain, and values 0..63 release it. A Note Off received
while the pedal is down marks the oldest still-key-down matching note group as
pending release and stores that event's per-layer SWP00 release speeds. It does
not release the SWP00 envelopes yet.

On pedal-up, every pending group on that MIDI input channel is released using
its own saved release-speed array. Repeated identical notes therefore remain
paired FIFO, and each Performance layer keeps the release setting associated
with its own Note Off. This is host-side MIDI behavior; it is not claimed as a
reconstruction of the CS1x's internal sustain-pedal CPU routine.


## Sample-frame MIDI event queue

`Swp00MidiEventQueue` is a fixed-capacity (256 events), allocation-free
ordering stage for absolute audio-frame events. It validates MIDI channel,
note, controller and per-layer release-speed ranges, sorts by absolute frame,
and preserves insertion order for events at the same frame.

The timeline queue now uses a circular head index: `popNextEventInBlock()` advances the head in O(1) instead of shifting up to 255 remaining records on every consumed event. Ordered insertion remains bounded by the fixed 256-event capacity and keeps absolute-frame order plus stable same-frame insertion order.

The host asks for events in the half-open block interval
`[blockStart, blockStart + blockFrames)`. Each popped event carries its exact
`sampleOffset`; events at the block end remain queued for offset zero in the
next block. Late events are not dropped: they are clamped to offset zero and
marked `late`. The host can render from its current cursor to the event offset,
dispatch the event, then continue rendering the remainder of the block.

The queue itself does not render audio or dispatch SWP00 events. It is not
internally synchronized and must be accessed serially by the host. For the
prepared dispatcher path, call `prepareRealtimeCapacity()` before rendering.
It builds reusable held-note slots and bounded per-note result storage;
Performance routing fills a fixed four-entry array; playback-plan IDs,
per-note diagnostics and AWM2/sample validation errors use bounded strings.
The dispatcher preserves legacy `std::string*` APIs for setup/diagnostic
callers but uses fixed error sinks on its event path.


## MIDI event block processor

`renderSwp00MidiBlock()` connects the frame-based queue to the SWP00 renderer.
It renders from the current cursor up to the next event's sample offset,
dispatches Note On/Off, CC64 Sustain or CC123 All Notes Off, then resumes the
remaining frames. Multiple events at the same offset are applied in stable
enqueue order with no audio rendered between them.

A block [0,32) with Note On at frame 8 and Note Off at frame 24 therefore
renders 8 silent frames, 16 frames with the voice keyed, then 8 frames after
Note Off/Release. The integration test checks that timing and confirms the
SWP00 envelope is in Release after the second event.

This block processor has a prepared, allocation-bounded event path,
but is not yet certified as a production real-time-safe AU/VST callback.
Call `prepareRealtimeCapacity()` before rendering. Note On/Off use caller-owned
fixed result objects and prepared HeldNote slots; Sustain-up and All Notes Off
use summary-only results rather than building per-note diagnostic vectors.
Automated heap-counter tests verify zero allocations for prepared Performance
and XG Multi sample-frame blocks, including SPSC ingress-to-timeline transfer.

The verified tests also cover live Performance Pitch Bend; Multi Part CC7/CC10,
Pitch Bend and Channel/Key Aftertouch on held voices; XG Part Hold1 CC64 and
Sostenuto CC66 down/up release; Drum Setup Note On/Off; timestamped panel
Attack edits and Master Output Volume changes; bounded invalid SWP00/AWM2
error paths; and exact-match/missing-profile MEG image application.

A separate direct `Swp00::render()` heap audit keeps an AWM2 voice active and
renders four consecutive 32-frame blocks with MEG Variation control modes
`0x00`, `0x40`, `0x80` and `0xc0`. All four PCM/effects branches complete
with zero calls to `operator new`. The SWP00 core renderer uses fixed
per-voice state and fixed `std::array` Reverb/Chorus/Variation delay memories;
waveform ROM vector storage is installed before rendering and read through
the fixed ROM-cache pointer. A separate MEG profile test checks bounded
no-match diagnostics and exact-match writes to the 64 offset and 192 constant
register bytes without heap allocation. Its register image is a synthetic
unit-test fixture only; no production MEG coefficient profile is installed
from that fixture or claimed to match the CS1x hardware.

The SPSC ingress and audio timeline queues are fixed-capacity and
allocation-free; audio-side transfer uses peek/commit so timeline backpressure
does not discard producer events. End-to-end Performance and Multi SPSC render
tests transfer, dispatch and render two producer events in a prepared 32-frame
block with zero heap allocations. The four-element XG Multi SPSC regression also runs Note On, Part Sustain-down, Note Off and Sustain-up through the sample-frame callback, requires non-silent output, verifies the held group is fully released, and measures zero heap allocations during the render. These are synthetic voice fixtures, not original CS1x preset data. Panel-aware SPSC tests also cover applying
Master Output Volume after PCM rendering with zero allocations.

The current branch CI passes 19/19 CTest on Linux and Intel macOS 12. These
tests cover the specified prepared success and bounded-error paths, not every
possible callback branch. Unaudited areas include certain effect/system-control
APIs that retain `std::string*` diagnostic interfaces, rare register/core
failure cases, external SWP00 access serialization, host callback scheduling
and deadline behaviour. Production callback safety still requires a complete
integration audit under the actual AU/VST host and device workload.


## XG Multi Part Pitch Bend and Aftertouch

The Multi dispatcher exposes dispatchMultiPartPitchBend(), dispatchMultiPartChannelAftertouch() and dispatchMultiPartKeyAftertouch(). Each message updates the 16-Part state subject to receive channel/Omni and the dedicated XG receive switch. Pitch-producing depth fields are the base Part Bend Pitch Control (offset 23), Channel Aftertouch Pitch Control (extended offset 4D) and Key Aftertouch Pitch Control (extended offset 53). The 14-bit Bend range is centered at 8192; the depth fields are centered at raw 0x40.

Each held Multi voice lease retains the canonical base SWP00 pitch word (after sample-root transposition, fine tune and Detune). A live update recomputes the final word from that base and writes the channel's pitch pair at SWP00 0x34/0x35. This avoids cumulative rounding when the wheel moves repeatedly. New notes include the current Part pitch state before Key On. After an XG SysEx change to the receive switches or pitch-depth fields, call refreshMultiPartPitch() for the affected MIDI channel so already-held voices are recalculated immediately. Disabled receive switches suppress that modulation source rather than leaving stale pitch bend active.

## Frame-scheduled XG Multi MIDI events

Swp00MidiEventQueue additionally carries 14-bit Pitch Bend (valueLsb + value/MSB), Channel Aftertouch and Key Aftertouch events. renderSwp00MultiPartMidiBlock() consumes Note On/Off, Sustain, CC123, Bend and both Aftertouch types in timestamp order, rendering each audio segment up to the event's sample offset before applying it. Multi Note Off/All Notes Off use a 16-entry per-Part release-speed array. The original Performance block renderer deliberately rejects the Multi-only Bend/Aftertouch events; use the Multi renderer for XG Multi mode.

The prepared Multi block path has zero-heap-allocation tests for mapped
Note On/Off blocks and SPSC ingress → audio timeline → 16-Part render. The
shared dispatcher also has zero-heap tests for prepared Multi Part and Drum
Setup Note On/Off, Sustain-up, XG Part Hold1 CC64, Sostenuto CC66,
Multi All Notes Off, live Volume/Pan/Pitch Bend/Aftertouch updates, and invalid bounded-diagnostic cases. Calls remain
serialized against SWP00 register/render access. Channel/Key Aftertouch Pitch
Control is implemented here; their filter/amp/LFO destinations are not yet
translated to SWP00 controls. Exact firmware scheduling and real CS1x output
still require hardware captures/reference audio.

The Multi block event path also accepts timestamped CC0/CC32 Bank Select, Program Change, supported Part CCs and XG Hold1/CC64. Every Multi voice lease retains its Part index, Receive Hold1 flag, Hold1-down state, pending-release flag and captured release speed. On Note Off, the dispatcher releases Parts whose Hold1 is disabled or up, and keeps only the Part leases whose Hold1 is engaged. Pedal-up flushes eligible pending leases independently; a Part that still has Hold1 down remains pending. The Multi renderer maps its SustainPedal event to this XG Part-specific CC64 handler. The original Performance renderer still maps SustainPedal to the channel-global `setSustainPedal()` handler.

`dispatchMultiPartControlChange()` applies timestamped CC64 with both the global Receive Control Change and dedicated Receive Hold1 switches. `refreshMultiPartHold1()` must be called after an XG SysEx edit to Receive Hold1 so already-pending notes are reconciled immediately. When channel-global Sustain and Part Hold1 are both active, channel pedal-up releases only leases not still protected by Part Hold1.

## XG Multi Part Sostenuto

Multi Part CC66 is routed through each Part's Receive Control Change and Receive Sostenuto switch (extended offset 3E). On the down transition, the dispatcher marks only currently key-held voice leases for receiving Parts as sostenutoCaptured. A voice started after CC66 is already down remains uncaptured. On Note Off, a Multi lease is deferred if it is protected by Part Hold1 or by the Sostenuto capture bit. CC66-up clears captured bits and flushes pending leases that are not still protected by Hold1 or the channel-level Sustain adapter. refreshMultiPartHold1() also reconciles Receive Sostenuto after an XG SysEx edit; disabling the receive switch clears stale captures. The Multi sample-frame renderer dispatches CC66 at the queued frame through the same per-Part control handler.


## XG Multi Part Element Reserve

Multi Part Element Reserve is read from the raw Part record at offset 00 (0..32). `MultiModeState` rejects a Parameter Change or base Bulk Dump that would make the aggregate reservation exceed 32. The defaults total 30 elements: 2 for Parts 1-9 and 11-16, and 0 for Part 10.

The dispatcher tracks the owner of every one of the 32 SWP00 channels independently of MIDI key state. A channel remains owned while its envelope is in Release; only after the envelope becomes inactive is its owner cleared. Before a Multi Part gets the first idle channel, the allocator counts active elements per owner and leaves `max(0, reserve[i] - active[i])` idle channels for every other Part. When idle channels remain but are protected by another Part's reservation, the layer result is `NoVoiceDueToElementReserve`; when no idle channels remain it is `NoIdleVoice`. This policy performs no voice stealing and does not affect the existing Performance allocator.

Each AWM2 zone maps to one SWP00 element/channel, while a multi-element voice is represented by a grouped set of matching zones with distinct `elementIndex` values (0–3). Performance, melodic XG Multi and Drum Setup dispatch paths prepare one playback plan and channel lease per selected element, then retain the leases under one MIDI-note group for Note Off/Sustain. Synthetic tests cover four-element Performance, XG Multi and Drum Setup dispatch; four-element XG Multi additionally checks independent Pitch Bend updates, Part Hold1 deferral/release, preservation of a 28-channel reservation for another Part, and atomic refusal when only one physical channel is idle. Prepared four-element XG Multi and Drum Setup Note On/Off paths are checked for zero heap allocations. These tests prove generic allocator plumbing only, not original CS1x factory zone/sample data. For PRE selectors whose documented element count is unavailable, the loader cannot assert factory element completeness; it validates only the provided runtime metadata.


## XG Multi Part Velocity Sensitivity

The Multi dispatcher evaluates the incoming MIDI velocity against the Part's Velocity Limit Low/High before applying the Part's Velocity Sensitivity Depth/Offset. It then passes the transformed velocity as LayerNoteRequest.inputVelocity, so Awm2VoiceMap performs its velocityLow/velocityHigh zone match against the part-shaped value. Diagnostics retain both receivedVelocity and appliedVelocity plus the selected voiceZoneId.

The implemented curve is `clamp(1 + floor((received - 1) * depth / 64) + 2 * (offset - 64), 1, 127)`. Depth/Offset 64/64 is an identity curve; Depth 0 yields a fixed velocity determined by Offset. The integer floor is a deterministic host mapping based on Yamaha's response graphs; confirm the exact firmware rounding with a real CS1x capture before claiming bit-exact response. The transformed velocity is currently used for velocity-zone selection; single-zone amplitude/AEG velocity response is not yet mapped to native SWP00 writes.


## Native SWP00 mixer register semantics (measured from the portable core)

The SWP00 per-channel register pairs are:

- `0x2E` GLO (global level) and `0x2F` PAN.
- `0x2A` REV send attenuation and `0x2B` DRY attenuation.
- `0x2C` CHO send attenuation and `0x2D` VAR send attenuation.

The MAME-derived `mixer_block::step()` combines envelope, tremolo and GLO attenuation, then adds separate dry/reverb/chorus/variation attenuation paths. GLO is expanded as an 8-bit attenuation byte shifted into a 4.8 level. PAN is a packed pair of nibbles: high nibble controls left attenuation, low nibble controls right attenuation. The core expands each nibble to a 12-bit attenuation target; nibble 0 is the minimum attenuation and nibble 15 is mapped to mute. This native register behavior is covered by an audio regression using a synthetic PCM wave: PAN 0x0F is hard-left, 0xF0 hard-right, 0x44 symmetric center attenuation, and increasing GLO attenuates both outputs.

This is not yet the XG Part conversion. Yamaha documents XG Part Volume 0..127 and Pan 0..127 (left/center/right), while SWP00 accepts GLO 0..255 and packed PAN attenuation nibbles. The exact Volume/Expression-to-GLO delta and XG Pan-to-packed-nibble law must be recovered from CS1x firmware or register captures. Likewise XG Dry/Reverb/Chorus/Variation Send values are not assumed to equal SWP00 attenuation bytes; the direction/curve must be confirmed. Until then CC7/CC10 and effect-send values update the Multi Part state and future note requests but do not rewrite active SWP00 mixer registers. No linear or inverted mapping is silently substituted.

References: [MAME SWP00 mixer implementation](https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp); [Yamaha S03 Data List, Multi Part Volume/Pan ranges](https://data.yamaha.com/files/download/other_assets/1/318121/S03E2.pdf); [Yamaha MU50 MIDI Data Format](https://data.yamaha.com/files/download/other_assets/2/318072/MU50E2.pdf).


## CS1x Multi Mode Reset All Controllers (CC121)

`MultiModeState::applyMidiControlChange(channel, 121, 0)` handles CC121 as a Channel Mode message and does not pass it through the ordinary Receive Control Change family switch. In Multi mode it resets Pitch Bend to center, Channel/Key Aftertouch, Modulation, Expression, Hold1, Portamento Switch, Sostenuto and Soft Pedal; it clears the Portamento Control source-key latch. Per the CS1x Data List's Multi Mode column, Foot Controller, Portamento Time, Volume, Pan, Reverb/Chorus/Variation depths, RPN/NRPN and tuning sensitivities are not reset.

`dispatchMultiPartControlChange()` applies the reset to active voices: pitch registers are recalculated from their canonical base pitch, channel-global Sustain is released, per-Part Hold1/Sostenuto state is refreshed, and pending voice leases are released if no hold source remains. The sample-frame Multi renderer routes timestamped CC121 through this dispatcher; the event queue validates the data byte is exactly zero.


## XG Multi Part mixer calibration

`Swp00MultiPartMixerCalibration` stores six independent 128-entry XG-to-SWP00 raw-byte tables: Part Volume 0B → register 2E GLO; Pan 0E → 2F PAN; Dry 11 → 2B; Chorus 12 → 2C; Reverb 13 → 2A; Variation 14 → 2D. `setCurve()` rejects Hypothesis and SchematicVerified input and requires DumpVerified provenance plus a non-empty source note. The pointer installed with `setMultiPartMixerCalibration()` is non-owning and must outlive the dispatcher or be cleared with `setMultiPartMixerCalibration(nullptr)` before the calibration object is destroyed.

On Multi Part Key On, configured curves selectively override the matching bytes in the selected voice's 0x20..0x2F SWP00 control profile before Key On. Unconfigured parameters are left byte-for-byte as supplied by the profile. `refreshMultiPartMixer()` applies configured mappings to currently active voices on a MIDI channel after XG SysEx changes. CC7 and CC10 trigger this refresh for live Volume and Pan edits. The sample-frame Multi renderer uses the same dispatcher route for timestamped CC7/CC10.

No authentic CS1x conversion curves are checked into the project. Synthetic test tables only prove that the lookup is routed to the correct native registers; they must not be used as production curves. Native SWP00 GLO/PAN/DRY/REV/CHO/VAR register semantics are known, but the XG 0..127 to native raw-byte transfer law remains unavailable until a firmware-derived table or hardware register capture is supplied.


## Evidence-gated XG Multi Part mixer calibration

The dispatcher exposes Swp00MultiPartMixerCalibration for six mappings: XG Part Volume to SWP00 GLO 0x2E, Pan to packed PAN 0x2F, Dry Level to DRY 0x2B, Chorus Send to CHO 0x2C, Reverb Send to REV 0x2A and Variation Send to VAR 0x2D. Each mapping is a complete 128-entry XG value-to-raw-register table and is accepted only with DumpVerified provenance and a non-empty source note. No generic linear/inverted fallback exists.

When a verified curve is installed, the Multi Note On path applies the mapped bytes to the selected voice's 0x20..0x2F control profile before Key On. Timestamped CC7/CC10 events refresh active Multi voices using the installed Volume/Pan curves. Call refreshMultiPartMixer() after a direct SysEx edit to Part mixer/send fields to update already sounding notes. With no calibration table installed, the helper is inert and the original zone register profile remains unchanged. No verified CS1x transfer curves are currently bundled, so this is an evidence-gated extension point, not a claim that Part Volume/Pan/sends already match the hardware.


Frame-accurate coverage now exercises calibrated CC7/CC10 after a Multi Part voice has started: the renderer splits at the queued sample offset, updates Part state, and writes the mapped GLO/PAN value to the active channel before rendering the next segment. Partial tables are supported deliberately; if only Volume is calibrated, only GLO is overridden and the other five mixer bytes retain their original profile values.


## Global XG Effect1 to SWP00 MEG

`Swp00MegEffectCalibration` maps an exact `XgEffect1State` snapshot (all raw bytes plus per-byte presence state) to a complete native `Swp00MegEffectImage`. The image contains 0x80 bytes for the MEG offset bank, 0x180 bytes for the constant bank and one MEG control byte. Only `WaveMapEvidence::DumpVerified` profiles with a provenance note can be installed. `Swp00VoiceDispatcher::applyMultiPartSystemEffect1()` applies the currently matching profile from `MultiModeState::effect1()`; it writes offset registers 0x180..0x1FF, constant registers 0x200..0x37F and selects the MEG mode at register 0x04 last. If the current Effect1 bytes or presence map have changed, the method returns false without touching the MEG registers.

The SWP00 implementation selects four native processing families using `MEG_CONTROL & 0xC0`: modulation/delay; Phaser; 3-band EQ/Amp/Distortion/Gate; and Wah/reverb. The complete coefficient image is algorithm-specific. There is currently no authentic CS1x profile in the repository; synthetic test images must not be used for sound production.


## XG Drum1/Drum2 note dispatch

`noteOnDrumSetup()` maps Drum1/Drum2 Part Mode to Drum Setup index 0/1, resolves an AWM2 Drum Setup zone by setup/bank/program/key/velocity, and allocates a shared SWP00 channel under the owning Part's Element Reserve. Explicit per-key Pitch Coarse/Fine, Level, Pan and Reverb/Chorus/Variation overrides take precedence; absent bytes leave the kit/Part profile unchanged. Per-key Receive Note On is tested before Key On.

Each Drum voice lease captures the per-key Receive Note Off switch. If it is enabled, Note Off follows the standard SWP00 envelope release; if disabled, the MIDI lease is removed without writing a release command, while the SWP00 voice owner remains assigned until the one-shot envelope becomes inactive. This prevents a continuing drum tail from being counted as a free reserved element.

When a single MIDI event addresses both melodic Parts and Drum Parts on the same channel/key, the renderer starts melodic voices first and appends the drum voice leases to that event's same held-note group. One Note Off then releases all eligible melodic/drum leases and applies the per-note Receive Note Off behavior for each drum lease.

The dispatcher now receives note-addressed Drum NRPN updates into the per-key Drum Setup state, and live Pitch Bend/Aftertouch/RPN refresh rereads each held drum note's explicit Pitch Coarse/Fine offsets instead of replacing them with the Part-only pitch. This keeps the native SWP00 pitch word correct when a sounding drum's pitch is changed by MIDI. Per-key Filter/FEG/AEG values are stored from the CS1x NRPN table but their conversion to SWP00 LPF/envelope registers remains open. The current dispatcher does not yet implement Alternate Group voice choking or Key Assign repeat/polyphony policy. Drum Setup records absent from the XG dump are not filled with guessed kit defaults; authentic factory drum bank/program/sample maps are still required for real CS1x drum fidelity.


## Channel Mode note-release messages

The legacy XG Multi sample-accurate MIDI block renderer maps CC123 (All Notes Off), CC124 (Omni Mode Off) and CC125 (Omni Mode On) to `allNotesOffMultiPart()` when their data byte is 00. The unified panel mode renderer sends the same three Channel Mode messages to both Performance and Multi state machines so notes held across a mode switch are not stranded. These messages bypass the ordinary Part Rcv Control Change switch; the common release path still preserves channel Sustain, Part Hold1 and Sostenuto deferral. Unified CC121 Reset All Controllers additionally releases Performance channel Sustain, centers Performance Pitch Bend, clears Multi Part live-controller latches and flushes eligible pending Performance/Multi held-note groups.

The CS1x Data List describes CC124 and CC125 as performing the same function as All Notes Off; it does not specify that either message rewrites a Part's stored Receive Channel parameter. Part Receive Channel remains the separate Multi Part Data List byte at offset `04` (including its channel, Omni and Off values), and the unified renderer leaves that byte unchanged. This implementation follows the documented action rather than inventing a global Omni-routing override. See the [official Yamaha CS1x Data List](https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf), MIDI Data Format (Channel Mode messages) and MIDI Data Table (Multi Part Receive Channel).

CC120 All Sound Off and CC126/127 Mono/Poly use separate immediate-termination paths. The unified panel renderer applies them to every voice owner on the MIDI channel; CC126/127 additionally update the receiving Multi Part Mono/Poly byte.


## RPN/NRPN controller path

The Multi MIDI block path routes CC6 (Data Entry MSB), CC96/97 (Data Increment/Decrement) through the Multi dispatcher so an RPN Pitch Bend Sensitivity change can immediately rewrite pitch registers for active held voices. CC100/101 select per-Part RPN; CC98/99 select per-Part NRPN. Dedicated XG Rcv RPN/Rcv NRPN Part switches gate their own message families. Null 7F/7F clears selection but leaves Part data unchanged.

RPN 00/00 maps Data Entry 0..24 semitones to Part Bend Pitch Control raw 40h..58h at offset 23. RPN 00/01 Fine Tune stores the packed 14-bit MSB:LSB value around centre 0x2000; each raw step is 100/8192 cent. RPN 00/02 Coarse Tune maps MSB 28h..58h to -24..+24 semitones. CC96/97 increment/decrement the selected parameter by one native step. These tuning values are passed into the playback plan and applied by transposeSwp00PitchWordWithRpnTuning(), which retains the 14-bit fine-resolution value in the SWP00 pitch ratio. CC6/38/96/97 trigger active held-voice pitch refresh, so tuning changes affect sounding notes without retriggering. CC121 clears selectors but preserves Fine/Coarse tuning values.

The documented CS1x NRPN MSB 01 entries write Part raw offsets for Vibrato Rate/Depth/Delay, Filter Cutoff/Resonance and EG Attack/Decay/Release. These values are state-backed but are not yet translated to native SWP00 voice-control registers; there is no claim of audible modulation/filter/envelope response until that conversion is verified. Unknown NRPN addresses are not written to arbitrary parameter offsets.


The current active-pitch path combines the zone/sample pitch base, CS1x Part Detune, RPN Coarse Tune semitones, RPN Fine Tune raw delta and live pitch bend/aftertouch before encoding the SWP00 16-bit pitch word. Fine Tune is not rounded to a whole-cent integer; the packed RPN value is retained as a raw delta around 0x2000.


## Channel Mode CC120 All Sound Off

CC120 is not sent through the normal Note Off path. The Multi-only dispatcher entry point allSoundsOffMultiPart() calls Swp00::silence_voice_immediately() for every active Multi voice owned by the requested MIDI input channel. The unified panel renderer uses the owner-agnostic allSoundsOff() entry point, which applies the same immediate termination to both Performance and Multi voice owners after a panel mode change. The SWP00 envelope is moved straight to its terminal inactive state (level 0xFFF, mode DECAY_DONE), so the render loop skips the voice immediately rather than applying a GLO attenuation ramp or the configured Release envelope.

The MIDI HeldNote group and Part/channel pedal/controller state are retained: CC120 silences sound, not the host's remembered key/controller state. Voice ownership is cleared so the SWP00 element can be reused; the next Note On removes any stale lease for that channel before writing a new profile. A later Note Off for the pre-CC120 key therefore cannot release a new voice that reused the same channel. CC120 bypasses Rcv Control Change and requires data byte 00. CC123/124/125 remain separate Release-based operations that respect Hold1/Sostenuto/Sustain.

The legacy Multi-only renderer does not alias CC126/127 to CC120; Yamaha documents them as All Sounds Off plus a Mono/Poly mode change. The unified panel renderer implements both CC126 (Mono Number 0..16) and CC127 (Poly data 00): it silences every voice owner on the MIDI channel, then updates the Mono/Poly byte on receiving Multi Parts.


## Channel Mode Mono/Poly (CC126/127)

The sample-accurate Multi renderer handles CC126 Mono with data 0..16 and CC127 Poly with data 00. Both first call allSoundsOffMultiPart() (the immediate terminal SWP00 envelope operation used by CC120), then write the receiving Parts' Multi Data List byte 05 to 00 (Mono) or 01 (Poly). These Channel Mode messages bypass the Part Rcv Control Change switch. Held MIDI key groups are retained and later Note Off consumes them without sending a release to the already-silenced voice.

This is not yet the complete Mode4 allocator. noteOnMultiPart() still uses the polyphonic voice allocator even when the Part's Mono/Poly byte is 00; monophonic single-voice enforcement and note-priority/fallback behaviour require a separate implementation and hardware/firmware confirmation.


## Note-addressed Drum NRPN receive

For a Drum1/Drum2 Part receiving the incoming MIDI channel, NRPN MSB 14..1F and NRPN LSB rr identify a per-key Drum Setup value. CC6 writes it into the Part Mode-selected Setup (Drum1=0, Drum2=1). CC96/97 increment/decrement an explicitly-present value; CC38 has no parameter byte to write. The mapping is MSB 14->Data List offset 0B (Filter Cutoff), 15->0C (Filter Resonance), 16->0D (EG Attack), 17->both 0E/0F (EG Decay1/2), 18->00 (Pitch Coarse), 19->01 (Pitch Fine), 1A->02 (Level), 1C->04 (Pan), 1D->05 (Reverb), 1E->06 (Chorus), 1F->07 (Variation). The CS1x data note rr is validated against 0D..5B; the matching Part's Rcv NRPN switch gates the data.

When a held Drum voice is retuned by Part Pitch Bend/Aftertouch/RPN or a per-key Drum Pitch NRPN, the dispatcher now combines the canonical SWP00 pitch base with Part live pitch modulation and the current explicit per-key Pitch Coarse/Fine values in Drum Setup. This is verified against the live SWP00 0x34/0x35 pitch-register pair. Filter and EG NRPN values remain Data List state until native SWP00 LPF/envelope transfer functions are verified; no audible filter/EG conversion is claimed.


## Active Drum Setup mixer refresh

When a held Drum1/Drum2 voice receives note-addressed NRPN Level, Pan, Reverb, Chorus or Variation Data Entry, the dispatcher refreshes its active SWP00 mixer registers through the installed Swp00MultiPartMixerCalibration. The mapping is strictly evidence-gated: only DumpVerified curves are accepted. Per-key Setup offsets 02/04/05/06/07 take precedence over Part Volume/Pan/Reverb/Chorus/Variation; absent per-key bytes use the owning Part. Dry SWP00 register 2B remains Part-level because the per-key Drum Setup has no Dry parameter. The refresh rereads the current held note and setup index, so Drum1/Drum2 voices cannot borrow another key's overrides. If a trusted curve is not installed for a parameter, that register is left unchanged; the code does not approximate the transfer.

The test uses synthetic 128-entry curves only to assert register address/value routing. These are not CS1x captures and are not shipped as production calibration.


## Mono Part channel reuse and last-note priority

The Multi dispatcher reads Part Mono/Poly offset 05. Poly (01) uses the regular allocator. Mono (00) reuses the active channel owned by that Part for each new key, so a monophonic Part cannot consume one SWP00 element per held key. The current key group owns the active lease; older still-held Mono keys retain prepared AWM2/SWP00 playback snapshots without a live channel lease.

On Note Off of the active Mono key, the dispatcher searches older held groups for the closest still-held snapshot for the same Part and MIDI channel. It restores that AWM2 sample address, voice-control block and pitch pair and triggers Key On on the same channel, then transfers the lease to the resumed key group. A Note Off for a superseded lower key simply removes its snapshot. Sustain and Hold1/Sostenuto deferrals run before the fallback; a held upper key therefore remains active until its hold is lifted.

If a Part switches from Poly to Mono while multiple voices are active, the next note uses the most recent Part channel and silences other Part-owned channels only after the new playback plan is ready. Failed silence keeps the old lease attached. Live RPN/Bend pitch, Hold1 and verified mixer calibration are copied into suspended snapshots so fallback resumes current controller/mixer values, not stale ones. This does not implement Portamento glide: pitch interpolation remains separate.


## Same Note Key On Assign and All Sound Off

The allocator reads Multi Part Data List offset 06. In Poly mode, 00 (Single) reuses the active Part channel for another Note On of the same MIDI key and leaves other pitches on independent channels. 01 (Multi) allocates independent SWP00 voices for duplicate keys. Each held key group retains its prepared AWM2/SWP00 snapshot, allowing deterministic Note Off counting: an older duplicate key's Note Off consumes its key group without releasing the shared Single-assigned sound; the remaining active duplicate is released by its own Note Off. Mono mode remains broader and reuses a Part channel across different pitches with last-note priority.

CC120 All Sound Off silences current channel voices immediately, then clears suspended Mono/Single priority snapshots for that input MIDI channel. Held key groups are preserved only for MIDI Note Off accounting; they cannot restart a voice that was explicitly silenced by CC120.


## Setup-time held-note storage reservation

Before starting the audio callback, the host may call
`prepareRealtimeCapacity(maxHeldNoteGroups, maxVoicesPerGroup)` on the
control/setup thread. The supported bounds are 1..2048 active held-note groups
and 1..32 voice leases/snapshots per group. The 2048-group ceiling is a
conservative storage guard, not a limit on distinct MIDI keys: repeated Note
Ons for the same channel/key are separate held groups and each consumes a
slot.

On success, the dispatcher reserves the active `heldNotes_` vector and builds
a reusable pool of `HeldNote` slots. Every slot has both `voices` and
`monoPartVoices` vector capacity prepared on the setup thread. Note On takes
a slot from this pool; Note Off returns the slot after clearing its elements,
which preserves the two vector backing buffers for reuse. The pool contains
one extra scratch slot so Drum Setup events can merge into the last active
group even when the configured active-group limit is reached. The public
`availablePreparedHeldNoteSlots()` diagnostic includes that scratch slot.
A Note On that exceeds the active group or per-group lease bound returns
`CapacityExceeded` before any Key On write. Drum notes merged into an
existing group are checked against the same per-group lease limit.

This removes per-note allocation of the internal HeldNote `voices` and
`monoPartVoices` vector buffers when the dispatcher was prepared and remains
within its configured limits. The per-note `Swp00NoteOnResult.layers` and
`Swp00NoteOffResult.layers` lists also now use `FixedCapacityVector<T, 16>`.
Sixteen is the maximum number of XG Parts that can target a single key event
(Performance has four layers); the result bound is not the 32-channel hardware
voice-pool size. The backing arrays and fixed-size diagnostic strings are
owned inline by each result object.
The dispatcher exposes caller-owned per-note result APIs:
`noteOnInto(..., result)` and `noteOffInto(..., result)` for Performance,
`noteOnMultiPartInto(..., result)` and `noteOffMultiPartInto(..., result)`
for XG Multi, and `noteOnDrumSetupInto(..., result)` for Drum Setup. The
existing by-value methods remain compatibility wrappers. A host can retain
one `Swp00NoteOnResult` per simultaneous result stream and one
`Swp00NoteOffResult`, then pass them repeatedly; fixed layer-result slots
remain alive and their string capacities can be reused.

Both Performance and Multi block renderers now keep caller-owned scratch
results for the duration of a block. Performance reuses one Note On and one
Note Off result. Multi reuses separate melodic/Drum Setup Note On results plus
one Note Off result, including velocity-zero Note On. This removes the
per-event by-value result construction from the Note On/Off paths that the
block renderers call.

The playback-plan identifier path is now bounded:
`Awm2VoicePlaybackPlan.zoneId` and per-note `voiceZoneId` use
`FixedString<96>`; `sampleId` and
`Awm2VoiceControlBlock.sourceNote` use `FixedString<255>`; per-layer
dispatch/release diagnostic `message` fields use `FixedString<112>`
(the longest current validation message is 103 bytes).
These owning inline buffers copy with the plan/VoiceLease and fixed result
slots without heap allocation. The smaller diagnostic bound keeps fixed
per-note results compact enough for stack-based test/host call frames. `Awm2VoiceMap::addZone()` rejects zone IDs above 96 bytes, sample IDs above
255 bytes and overflowed control-provenance strings; values are never
silently truncated. The source `Awm2VoiceZone` and
`Awm2SampleRecord` tables keep their full setup-time `std::string`
identifiers.

The Performance Note On dispatch path now routes through
`routePerformanceNoteOnInto()`, which fills a four-slot fixed array instead
of creating a temporary vector. The old vector-returning routing function
remains a compatibility wrapper.

The block renderers use summary-only
`allNotesOffRealtime()`/`allNotesOffMultiPartRealtime()` and
`setSustainPedalRealtime()` for CC123/CC64 event processing. These return
counts/status without building the detailed `notes` or `releasedNotes`
vectors retained by the legacy diagnostic APIs.

The complete Note On/Off path is still not certified allocation-free or
real-time safe. Legacy aggregate results such as `Swp00AllNotesOffResult`
and `Swp00SustainResult` still retain their dynamic detail vectors, and
some failure paths construct explanatory `std::string` messages. A complete
allocation audit of all callback-reachable controller/refresh paths remains
necessary before treating the renderer as production AU/VST callback-safe. Hosts that do not call
`prepareRealtimeCapacity()` retain the existing dynamically growing
held-note behavior.


## Performance-mode Pitch Bend

The Performance block renderer routes MIDI Pitch Bend through
`dispatchPerformancePitchBend()`. The 14-bit wheel value is retained per
input MIDI channel (centre 8192), and the active voice pitch registers are
rewritten at the event's sample boundary. New notes inherit the current wheel
position. The range comes from Common parameter `Bend Pitch Control` at
address `60 00 53`: valid raw values are `0x28..0x58`, with `0x40` as
zero and the documented default `0x42` as +2 semitones. The bend is composed
with the playback plan's base pitch, RPN tuning and other stored pitch
modulation rather than accumulating from the last output word.

Performance Modulation Wheel (CC1), Channel Aftertouch, and Key Aftertouch
remain unimplemented in the sound path. The CS1x Common block exposes MW pitch
LFO depth, filter LFO depth and filter cutoff control, but no production
SWP00 transfer calibration for those live destinations is installed. The
Performance block therefore continues to reject these events rather than
pretending that visual wheel movement produces a verified audible result.


## Performance Modulation Wheel: hardware register boundary

The CS1x Common controller block exposes three independent Modulation Wheel
destinations: MW Filter Control at Common offset `0x50`, MW LFO Pitch
Modulation Depth at `0x51`, and MW LFO Filter Modulation Depth at `0x52`.
The Owner's Manual describes the wheel as scaling LFO pitch depth, LFO filter
depth, and filter cutoff; the MIDI Data List gives the raw ranges and defaults.

The SWP00 side is now identified independently from its MAME device model:
per-channel register `0x23` is LAMOD (low five bits amplitude depth, upper
three bits pitch depth), `0x24` is LFO disable/shape/speed, and `0x25` is
FMOD. The filter target is configured through the LPF information registers
`0x20/0x21`. This establishes the hardware destinations, but not the
CS1x-firmware transfer functions between each 7-bit/offset Common parameter
and those SWP00 fields. In particular, the 3-bit pitch-depth field and 11-bit
filter target cannot be populated by simply copying the 7-bit CS1x values.

Performance CC1 is therefore still deliberately rejected by the sound path.
The next required evidence is a CS1x hardware register trace or a firmware
mapping that captures the effective SWP00 values at multiple Modulation Wheel
positions and Common PMOD/FMOD/CUTOFF settings. Once available, the curves
can be installed through a DumpVerified calibration rather than guessing
linear scaling. The Multi-mode CC1 path is separate and unchanged.
