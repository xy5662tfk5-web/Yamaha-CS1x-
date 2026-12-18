# CS1x Performance, Multi, XG effects and arpeggiator requirements

Source of truth for exposed MIDI behavior: Yamaha CS1x Data List (official Yamaha PDF), supplemented by the Owner's Manual and Service Manual.

## Operating modes

### Performance mode

- 128 Preset Performances and 128 User Performances.
- A Performance contains up to four independent AWM2 layers.
- Each layer can select its own voice and has key/velocity limits, note shift, detune, pan/volume/sends and tone-control offsets.
- Two Scene memories per Performance snapshot sound-control-knob positions/assignments.
- Performance Common data, Layer data and Current Performance data use the CS1x-native SysEx model ID.
- The current project already decodes the common/layer structures and has a four-layer SWP00 dispatcher. The remaining critical work is exact conversion of decoded Performance parameters into per-voice SWP00 registers, and mapping all scene/knob assignments.

### Multi mode

The CS1x Data List defines 16 independent parts. The MIDI Parameter Change table for MULTI PART includes, per part:

- Element reserve.
- Bank Select MSB/LSB and Program Number.
- Receive channel, Mono/Poly and same-note Key-On assignment.
- Part mode (normal, drum-thru, drum 1/2).
- Note shift and detune.
- Velocity sensitivity depth/offset.
- Volume, pan, note limits and Dry/Chorus/Reverb/Variation sends.
- Vibrato rate/depth/delay.
- Filter cutoff/resonance and EG attack/decay/release.
- Mod-wheel and pitch-bend controls for pitch, filter, amp and LFO depths.

The documented Multi Part data is split into two independently sized blocks per part (nn = 00..0F):
- Address 08 nn 00: Data List 1-5, offsets 00..28, 0x29 (41) bytes.
- Address 08 nn 30: Data List 1-6, offsets 30..6E, 0x3F (63) bytes.

The extended block contains 17 MIDI receive switches (including Receive Note Message at 35), 12 scale-tuning offsets, channel/key aftertouch controls, AC1/AC2 assignments and depths, portamento, Pitch EG and velocity limits. The two blocks are not concatenated: the gap 29..2F is reserved and is not silently materialized as invented bytes.

The repository now stores both raw blocks independently, validates documented enumerations/ranges, parses XG Parameter Change for both address ranges, and accepts each corresponding XG Multi Part Bulk Dump with its own byte count and checksum. XG System On resets both blocks for all 16 parts to Data List defaults. MIDI CC0/CC32 Bank Select and Program Change now update matching Parts only when their respective Receive Bank Select/Receive Program Change switches are enabled, including Omni-channel broadcasts. A deterministic Multi Part Note On router applies receive-channel matching (including Omni/off), Receive Note Message, key and velocity windows, and Note Shift; its requests carry the current bank/program selection into the voice-zone resolver. Its per-Part note requests now feed the existing AWM2 voice-zone resolver and the same 32-channel SWP00 allocator used by Performance mode. The dispatcher retains the Part index for FIFO Note Off, per-Part caller-supplied release speeds, sustain and CC123. A note starts only when its Bank/Program/Key/Velocity maps to an explicit sample zone with calibrated root pitch and a provenance-tagged 16-register SWP00 control profile. Drum modes remain isolated for the separate Drum Setup path; original voice-priority/stealing, multi-element voice expansion, velocity-to-amplitude response and native Part tone/effect routing remain open. XG Velocity Sensitivity is applied before AWM2 zone selection, and Element Reserve is enforced across the modeled SWP00 pool. The global XG EFFECT1 parameter state is parsed separately from Multi Part state; this does not yet program audible MEG effects.

## XG and Drum Setup data

The Yamaha Data List enumerates the XG Normal Voice banks and TG300B voice tables, plus XG and TG300B drum voice tables. In Multi mode the received XG bulk data includes:

- System Data.
- Multi Effect Data.
- Multi Part Data.
- Drum Setup Data.

The native CS1x Performance bulk-dump model contains System Data, User Performance Common Data, User Performance Layer Data and Current Performance Data; Current Performance Data is ignored in Multi Mode.

Drum Setup state is now implemented separately from the Multi Part and Effect1 state: two setups, MIDI notes 0D..5B, 16 raw per-note bytes and presence bits for received overrides. The parser handles Drum Setup Parameter Change (3n rr xx), exact 16-byte per-note Bulk Dump blocks and scoped reset address 00 00 7D n; XG All Parameter Reset/System On clears the modeled Drum Setup overrides. A dedicated routeDrumNoteOn/Off path maps Part mode Drum1/Drum2 to Setup 1/2, checks channel and Receive Note Message, Part key/velocity limits, Part velocity sensitivity and explicit per-note Rcv Note On/Off fields. Drum Thru is not treated as an internal kit voice. Actual drum kit/program selection, underlying default values, sample-map resolution, allocation and SWP00 drum playback remain open; drum events are deliberately not sent through melodic AWM2 voice zones.

## Arpeggiator

The official Data List defines these control fields:

| Parameter | Documented values |
|---|---|
| Tempo | Two-byte field; 0 selects MIDI clock; internal range is documented as 40–240 BPM, default annotation 140 BPM |
| Type | MIDI parameter table shows a 0–31 selector range and default value 09 |
| Subdivide | 0–9, from 3/8 through 1/32; default 7 (1/16) |
| Arpeggiator state | 0 off, 1 on, 2 hold; the default annotation also references split-on behavior |

The Arpeggiator Type List (Data List p. 17) explicitly names these families:

- UpOct1/2/4 and DwOct1/2/4.
- UpDwAOct1/2/4 and UpDwBOct1/2/4.
- RandmOct1/2/4.
- Techno-A/B/C/D.
- DAHouse.
- SyncopaA/B.
- Echo&Pan, TekkEcho, SweepLine, PulseLine.
- BassLineA/B/C/D.

**Selector numbering clarified:** the printed Type List numbers its 30 entries from 1 to 30, while the Performance MIDI selector is zero-based. The default selector 0x09 is identified as UpDwBOct1, which is row 10 in the printed list. Therefore raw selectors 0..29 map to printed rows 1..30. The selector field accepts 0..31, so 0x1E and 0x1F remain legal but unnamed by the published list; values above 0x1F are out of range. The project now provides a typed 30-entry catalog and preserves the two unnamed raw values without inventing names. This only resolves selector-to-label mapping; it does not reconstruct special-pattern step/velocity/gate data.

The current repository has a sample-frame MIDI queue and block renderer capable of placing generated notes at exact audio-frame offsets. It does not yet have the ArpeggiatorEngine that turns held input notes into the CS1x pattern events.

### Required arpeggiator state

A correct engine needs:

- Held-note set per Performance input channel and the note-on velocity for each held key.
- FIFO duplicate-note handling and note-off semantics.
- Arpeggiator on/off/hold state and split-point behavior.
- Tempo source selection (MIDI clock vs internal tempo).
- Subdivision-to-frame scheduling, phase continuity across audio blocks and tempo changes.
- The selected pattern's note ordering, octave range, velocity/accent sequence and special Techno/House/Bass patterns.
- Deterministic handling of Stop, sustain, All Notes Off and mode changes.

The published descriptions name the 30 patterns but do not specify every step/velocity/timing detail. Those need either a hardware capture or firmware evidence.

## Effects

The CS1x uses global Reverb, Chorus and Variation processing with per-Part sends. The official Data List places all three in the global XG EFFECT1 address family at 02 01 xx. The parser now stores this state independently from the 16 Multi Parts:

- Reverb type at 00..01; parameters 1..10 and return/pan at 02..0D; parameters 11..16 at 10..15.
- Chorus type at 20..21; parameters 1..10, return/pan and Send Chorus To Reverb at 22..2E; parameters 11..16 at 30..35.
- Variation type at 40..41; ten 14-bit parameter pairs at 42..55; return, pan, sends to Reverb/Chorus, connection mode, Part assignment and controller depths at 56..60; optional parameters 11..16 at 70..75.

The implementation validates the published parameter sizes/ranges, including two-byte type and Variation parameter fields, Pan 1..127, Variation connection 0..1, Part 0..31/off 7F and controller depths 1..127. Reserved gaps are not materialized or accepted. Only defaults explicitly printed by Yamaha are marked present: Reverb HALL1, Chorus1, Variation Delay L,C,R, published return/pan/send/connection/part/controller-depth values. Algorithm-dependent parameter defaults remain absent until an explicit XG Parameter Change or valid Bulk Dump supplies them.

Both XG Effect1 transfer modes are now supported. Parameter Change routes 02 01 xx directly to the raw-preserving global state. Bulk Dump accepts the six exact Data List blocks only: Reverb 00/0E and 10/06; Chorus 20/0F and 30/06; Variation 40/21 and 70/06. Every block validates its 14-bit Byte Count, exact packet size, 7-bit data and Yamaha checksum before any state changes. The type decoder maps the exact CS1x Type List MSB/LSB cells, including explicit No Effect and Variation system/THRU vs insertion/THRU labels; unlisted LSB cells remain unnamed.

The Data List enumerates 11 Reverb selections, 11 Chorus selections and 43 Variation selections including THRU. The SWP00 core contains the DSP/MEG path, but this parser is control-state only. The remaining step is to translate the selected algorithm and its parameter set into the exact MEG coefficient/register writes and routing; no generic guessed effect conversion is applied.

## Implementation order

1. Add a mode state machine: Performance vs Multi, active MIDI channel routing and receive filters.
2. Complete remaining Multi Part DSP fidelity: original voice-priority/stealing, multi-element voice expansion, per-Part volume/pan/sends, velocity-to-amplitude mapping, tone controls and effect routing into measured SWP00 writes.
3. Extend SysEx routing to XG System, Multi Effect and Drum Setup address families, including per-note Drum Setup parameters.
4. Implement the 30 named arpeggiator patterns with exact sample-frame scheduling; preserve the two unresolved type codes as unknown.
5. Add effect type/parameter translation into SWP00 MEG registers and sends.
6. Add Scenes, sound-control knob assignments, sustain/hold and mode-change cleanup.
7. Validate against real CS1x MIDI captures and reference audio before claiming exactness.

## Sources

- Yamaha CS1x Data List, official PDF, Performance lists, voice banks, Arpeggiator Type List, MIDI Data Format and Multi Part/Effect tables: https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf
- Yamaha CS1x Owner's Manual, Performance banks, four layers and Scene memories: https://synthfool.com/docs/Yamaha/CS_Series/Yamaha%20CS-1X%20Owners%20Manual.pdf
- Yamaha CS1x Service Manual: https://medias.audiofanzine.com/files/yamaha-cs1x-service-manual-477994.pdf


## Multi Part Pitch and Aftertouch control

The XG receive switches at offsets 30/31/34 gate Pitch Bend, Channel Aftertouch and Key Aftertouch. The pitch-related Data List controls are Part offset 23 (Bend Pitch Control), extended offset 4D (Channel Aftertouch Pitch Control) and 53 (Key Aftertouch Pitch Control). Current implementation stores 14-bit Bend and pressure values per Part/per key, applies only the documented pitch contributions to active/new SWP00 voices, and exposes refresh after SysEx depth/switch edits. Other Aftertouch destinations (filter, amplitude and LFO) are preserved as raw parameters but are not yet translated into SWP00 writes.

The sample-frame MIDI queue now schedules Pitch Bend and both Aftertouch classes in XG Multi mode through renderSwp00MultiPartMidiBlock(). It splits audio rendering at event offsets so the pitch register change occurs at the queued frame. This deterministic path is not yet real-time callback safe and still needs comparison against hardware captures.


## Sample-frame MIDI selectors and controller events

The XG Multi block renderer accepts timestamped CC0/CC32 Bank Select, Program Change, supported per-Part Control Change and per-Part Hold1/CC64 events. Note Off now evaluates each Part's Receive Hold1 switch and current pedal state independently, so only the enabled Parts defer release. The dedicated SustainPedal event in Multi mode maps to XG CC64; Performance retains its channel-global Sustain path. Channel Sustain and Part Hold1 can be combined without prematurely releasing a held Part.

The Multi Part event path also implements CC66 Sostenuto with the dedicated per-Part Receive Sostenuto switch. It captures only voice leases that were already key-held when the pedal transitions down; notes started after the pedal is down are not captured. Note Off is then deferred only for the captured Part leases or Parts with Hold1 active, and pedal-up independently releases leases not still protected by another hold source.


## Element Reserve and pool protection

The XG Part Element Reserve parameter at base offset 00 is now implemented as an aggregate 32-element budget. Parameter Change and base Bulk Dump cannot increase one Part's reserve beyond 32 minus the other 15 Parts' current reservations. The Multi allocator tracks Part ownership per SWP00 channel, counts channels in their Release tail as still allocated to the originating Part, and preserves enough idle channels for all other Parts to reach their unfilled reserves before allocating another element. It never steals an active voice. The currently modeled AWM2 zone consumes one SWP00 element; original multi-element voice expansion and the Yamaha priority/stealing algorithm remain open.


## Velocity Sensitivity Depth/Offset

The Multi Part state now applies the XG Depth/Offset curve after raw Velocity Limit filtering and before AWM2 velocity-zone selection. With Depth/Offset both 64, incoming velocity is unchanged; Depth changes the slope, Offset shifts the curve, and the output is clipped to 1..127. The dispatcher reports both values and the selected velocity zone. The current mapping follows Yamaha S03/QY700 diagrams with integer floor rounding; the exact firmware rounding still needs capture validation. This is not yet the per-element AEG/amplitude curve for a single broad zone; conversion of transformed velocity into calibrated SWP00 control writes remains open.


## Channel Mode CC121 Reset All Controllers

CS1x Multi Mode implements timestamped CC121. It resets Pitch Bend, Aftertouch, Modulation, Expression, Hold1, Sostenuto, Soft Pedal, Portamento Switch and the Portamento Control source key, with active SWP00 voices returned to their base pitch and pending releases flushed after all hold states clear. The CS1x Data List's Multi Mode reset table explicitly leaves Foot Controller, Portamento Time, Volume, Pan, effect depths, tuning and RPN/NRPN values unchanged. The queue enforces the required CC121 data value of zero.


## XG EFFECT1 parser milestone

XG Parameter Change messages with model ID 4C and address 02 01 xx are routed to a global XgEffect1State rather than rejected as non-Part data. The raw 0x00..0x75 address image and a per-byte presence bitmap preserve the distinction between an explicitly supplied value and an algorithm-dependent default that Yamaha does not define in the parameter table. XG System On resets this global effect state to documented defaults. The implementation does not claim XG Effect1 Bulk Dump support or audible MEG programming yet.


## Multi Part mixer conversion

The six XG Part mixer parameters now have an optional provenance-gated calibration interface: Volume 0B→SWP00 GLO 2E, Pan 0E→PAN 2F, Dry 11→DRY 2B, Chorus 12→CHO 2C, Reverb 13→REV 2A and Variation 14→VAR 2D. Calibration is a separate 128-entry raw-register curve for each parameter and is accepted only with DumpVerified evidence and source provenance. Key On applies configured values over the AWM2 profile; CC7/CC10 update active voices; an explicit mixer refresh handles SysEx send edits. Partial curves preserve any uncalibrated profile byte. No real CS1x conversion curves are present in the repository yet; synthetic arrays are test-only and no guessed level/pan/send mapping is enabled.


## Effect1-to-MEG hardware transfer

Effect1 SysEx parsing and all six global Bulk Dump blocks are already supported. The native SWP00 MEG interface is now characterized and can load an exact calibrated image: 64 offset words, 192 constant words, and the MEG control byte. Calibration profiles are keyed by all XG Effect1 bytes and their known/present state, and are accepted only when sourced from a verified hardware/firmware dump. This prevents old coefficients from being reused after any effect parameter changes. The SWP00 engine has four internal processing families selected by MEG control bits 7:6; they are not a one-to-one mapping for all CS1x XG Effect1 algorithms. Until authentic CS1x register captures or firmware tables are recovered, no production MEG image is installed and no guessed effect conversion is performed.


## Drum Setup parser and note routing milestone

The current state model covers two independent Drum Setup records. Each supported MIDI note has 16 raw override bytes and a per-field presence flag; the supported CS1x range is 0D..5B. Explicit received Rcv Note On/Off zero values suppress the relevant event; an absent field is left unresolved until the underlying drum voice/kit default is known. Drum1 Part mode selects Setup index 0; Drum2 selects Setup index 1. The dedicated drum router preserves input MIDI note and both received/transformed velocity and includes the full raw override image/presence mask in the request. It currently stops at a typed request: no XG Drum Voice sample bank/program resolver or SWP00 drum playback is claimed.


## Drum Setup note playback status

The Drum1/Drum2 event path reaches the AWM2 Drum Setup voice resolver and shared SWP00 allocator. It applies explicitly-present per-key Pitch Coarse/Fine, Level, Pan, Reverb/Chorus/Variation and per-key Receive Note On/Off. Incoming note-addressed Drum NRPNs MSB 14..1F now write the documented per-key Data List records (including paired EG Decay1/Decay2 update for NRPN 17). Live pitch refresh retains per-key Pitch Coarse/Fine offsets when Part Bend/RPN or Drum Pitch NRPN changes. Active Drum Level/Pan/Reverb/Chorus/Variation NRPN changes also refresh the held voice through the installed DumpVerified mixer curves; explicit per-key fields win, otherwise the owning Part values are used. The Dry mixer register stays Part-level. No active mixer transfer is guessed when a trusted curve is absent. Receive Note Off disabled leaves a one-shot sounding and keeps the voice owned through its natural tail; a matching melodic+drum key event shares one held-note group for correct Note Off. Drum Setup note addresses are restricted to 0D..5B and absent data is not replaced with invented factory defaults. Still required: verified factory kit sample maps, Alternate Group choking, Key Assign/polyphony rules, and per-key filter/FEG/AEG to native SWP00 transfer.


## Multi RPN/NRPN progress

Per-Part RPN and NRPN selection is now handled with the separate Rcv RPN/Rcv NRPN switches. RPN 00/00 Pitch Bend Sensitivity writes Part Bend Pitch Control and updates active SWP00 pitch words without retriggering. CC96/97 increment/decrement the sensitivity by one semitone. The supported CS1x NRPN MSB 01 mappings write Vibrato Rate/Depth/Delay, Filter Cutoff/Resonance and EG Attack/Decay/Release into the matching Part Data List offsets. RPN Master Fine/Coarse Tune (00/01 and 00/02) now feed the same per-Part SWP00 pitch conversion as Pitch Bend Sensitivity. Fine Tune keeps the full 14-bit 100/8192-cent step; Coarse Tune is -24..+24 semitones, and all three RPN tuning parameters update active held voices without retriggering. The remaining state-only section is the NRPN vibrato/filter/EG-to-native-voice-control conversion; complete audible modulation/filter/envelope behavior remains a sound-engine task.



## Mono/Poly allocator progress

Multi Part Mono/Poly offset 05 now controls actual voice allocation. Poly retains independent SWP00 channel allocation. Mono reuses one Part channel, keeps a snapshot for each held key and restores the most recent still-held note on Note Off. Superseded lower-key Note Off cannot stop the top note. Sustain and Hold1 defer restoration until release, and Poly-to-Mono transition collapses existing Part voices to the newest key. Portamento pitch glide remains open; Mono priority must not be confused with a portamento implementation.


## Same Note Key On Assign progress

The Multi Part Same Note Key On Assign byte at offset 06 is now consumed by the allocator. In Poly mode, Single (00) shares one active voice channel across repeated Note Ons of the same Part/key, while other pitches remain polyphonic; Multi (01) assigns each duplicate key its own voice. Held key snapshots preserve correct Note Off accounting. Mono mode still applies across all incoming pitches and uses last-note priority. CC120 invalidates those suspended fallback snapshots so immediate All Sound Off cannot resurrect a held lower key. Portamento glide remains the next separate pitch-path task.


## Arpeggiator clock core (2026-12-18)

Added a timing-only clock module to the portable core:

- Maps all ten Subdivide selectors to their displayed note values and standard 24-PPQN MIDI Clock intervals: 36, 24, 18, 16, 12, 9, 8, 6, 4 and 3 pulses for selectors 0..9.
- Internal mode accepts the documented 40–240 BPM range and computes sample-frame timing with integer rational phase. This avoids cumulative floating-point rounding drift across audio blocks.
- External mode consumes timestamped MIDI Clock pulses. Start resets phase, Continue resumes a partial subdivision, and Stop pauses it.
- Internal block processing returns fixed-capacity absolute-frame boundaries. A boundary exactly at block end is returned for offset zero in the next block.
- Invalid selectors, tempo/sample-rate values, oversized blocks and frame-range overflow are rejected without advancing the clock.

**Evidence boundary:** this is not yet the complete ArpeggiatorEngine. It does not collect held notes, implement note ordering, Hold/Split, pattern generation, note-on/off scheduling, gate lengths, velocities or accents. It does not yet route MIDI Start/Continue/Stop into the audio renderer. The clock emits boundaries only after a complete subdivision interval; immediate first-note timing remains for the later scheduler to resolve from firmware or hardware capture.


## Arpeggiator input and Hold/Split state (2026-12-18)

Added a fixed-capacity Performance input-state module for the next pattern scheduler:

- Tracks MIDI channel, note, velocity and arrival order for up to 256 simultaneous input presses. Duplicate note-ons are kept separately; Note Off consumes the oldest matching press (FIFO).
- Captures the arpeggiated chord in Hold mode. The complete chord remains latched while keys are released; the first arpeggiated key of the next chord on that input channel replaces the previous latch. Hold state is independent per MIDI channel.
- Split mode routes keys below a caller-configured MIDI note to the arpeggiator and keys at/above it to the direct melody path. The split MIDI note is explicit input rather than a hardcoded C3 number because Yamaha octave labels are not assumed.
- Note Off retains the disposition assigned at its matching Note On, even if Split configuration changes while the key is down.
- All Notes Off clears both physical and latched notes for the selected channel; fixed-capacity overflow and invalid MIDI values are reported.

**Evidence boundary:** the Owner's Manual describes Hold as continuing the chord after the keys are released and Split as arpeggiating below C3 while playing a melody from C3 upward. The module models that input-state behavior, but does not implement the clock-to-pattern note scheduler, exact C3 MIDI-number convention, pitch-order traversal, gate/velocity patterns or audio rendering. Those remain separate integration and capture tasks.


## First connected arpeggiator pattern engine (2026-12-18)

Added `Cs1xArpeggiatorEngine`, combining the clock, held-note/split state, type catalog and existing `Swp00ScheduledMidiEvent` format:

- Supports the published UpOct1/2/4, DwOct1/2/4 and RandmOct1/2/4 selectors.
- Builds a pitch-sorted candidate list from held notes, retaining each key's velocity and insertion order. Octave variants expand upward by 12 semitones per octave; candidates above MIDI 127 are skipped rather than wrapped.
- Up and Down traverse cyclically in pitch order. Random uses a deterministic seeded generator and avoids repeating the immediately previous candidate when more than one candidate exists.
- Emits existing sample-frame `NoteOn` and `NoteOff` queue events; callers can append the batch directly to `Swp00MidiEventQueue`.
- Split-region keys pass through immediately as normal Note On/Off events. The disposition captured at Note On is retained for the matching Note Off.
- Hold-latched input notes feed the same pattern candidate builder. Releasing the last non-held arpeggiated key releases the currently sounding generated note immediately. Stop and All Notes Off also release generated notes; All Notes Off sends Note Off for outstanding direct/split notes.
- The engine is configured for one Performance input MIDI channel per instance, so multiple independent channel streams can use independent instances.
- Release-speed bytes can be supplied by the host; default values are zero until a measured Performance release mapping is available.

**Explicit approximation boundary:** the generated note currently lasts for one complete subdivision step (100% gate); input velocity is passed through unchanged. This is a deterministic baseline, not a claim about the CS1x's native gate time or velocity accents. The Type List's Up-Down A/B modes and all Techno/House/Syncopa/Echo/Sweep/Pulse/Bass phrase types remain unsupported and are rejected rather than approximated. First-note timing begins at the first completed clock boundary after Start, matching the clock core's documented boundary model; hardware timing still needs capture validation.
