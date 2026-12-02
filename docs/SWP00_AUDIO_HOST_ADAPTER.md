# Shared SWP00 audio-host adapter

## Purpose

\`Cs1xSwp00AudioHost\` is the portable boundary between the macOS AU/Standalone output callbacks and the existing CS1x SWP00 MIDI/block-rendering core. Both wrappers can use the same event translation and stereo interleaving rather than maintaining separate host-side oscillators.

The host adapter does not contain a substitute synthesizer. It calls \`renderSwp00RealtimePanelModeBlock()\`, which consumes the fixed-capacity SPSC MIDI/UI ingress queue, transfers events to the audio-thread timeline, splits SWP00 rendering at exact event-frame offsets, and applies the active panel's output gain.

## Host API

- Construct it around long-lived \`Swp00\`, \`Swp00VoiceDispatcher\`, \`DecodedPerformance\`, \`MultiModeState\`, and \`Cs1xPanelBinding\` objects.
- Supply explicit release-speed arrays. No CS1x/XG envelope-to-SWP00 release conversion is invented by the adapter.
- Call \`prepare(heldNoteGroups, voicesPerHeldGroup)\` before starting CoreAudio. This invokes the dispatcher's setup-time capacity reservation.
- Feed MIDI 1.0 channel messages using \`enqueueMidi()\`. Supported in Performance: Note On/Off, Pitch Bend, Sustain (CC64), and All Notes Off (CC123). Multi additionally accepts Program Change, Channel/Key Aftertouch and generic Control Change, subject to the existing Multi dispatcher.
- Feed panel actions using \`enqueuePanelControl()\` / \`enqueuePanelNote()\`; these share the same audio-frame timeline.
- Call \`renderInterleaved(float*, frames)\` from the host render callback. It emits interleaved stereo float audio and splits host buffers into fixed 512-frame chunks.

Multiple non-audio producers (for example, WebKit UI and CoreMIDI) are serialized before writing to the SPSC ingress queue. MIDI events are not filtered by the mutable panel mode on the producer thread: Performance/Multi routing is resolved by the block renderer at the event's sample-frame boundary. Performance-only rejection of Multi CC/Aftertouch paths happens in the renderer. The host publishes the next block boundary before rendering so events arriving mid-block are timestamped for the following block, rather than being backdated into a block whose ingress transfer has already run. The audio consumer never acquires the producer lock.

## Evidence and audio limitations

The adapter requires a configured SWP00 wave ROM address space, an explicit non-overlapping CS1x wave-bus map, AWM2 sample records, AWM2 voice zones with calibrated root-pitch words, and per-zone SWP00 voice-control profiles before a note can start. Those objects already exist in the core, but the repository does not yet include verified CS1x ROM dumps, chip-select/address windows, complete sample/voice maps or release-speed calibration. Consequently this adapter is a tested host integration path, not a claim that factory CS1x presets now play.

The unit test deliberately constructs a synthetic PCM sample, hypothetical bus window and hypothetical voice profile. It proves that host MIDI enters the existing dispatcher, SWP00 renders through the shared adapter and the stereo output is interleaved correctly. The test fixture is not a Yamaha ROM dump and is never installed by production code.

The existing renderer has a partial real-time allocation audit. Prepared Note On/Off paths are covered by zero-allocation tests, but every controller/error branch and the entire callback call graph have not yet been certified for hard real-time use. Do not describe this milestone as final production RT certification.

## Sample-accurate host event offsets

The adapter exposes both `enqueueMidi()` for an event at the next safe block boundary and `enqueueMidiAtFrameOffset()` for a host event with a frame offset relative to that next block. AUv2 `HandleNoteOn/HandleNoteOff` callbacks provide `startFrame`; those callbacks must use the offset API so events remain sample-accurate when the host schedules multiple notes/controllers in one render block. The queue retains insertion order for events sharing the same absolute frame. Frame-offset addition is checked for 64-bit overflow and returns `FrameRangeOverflow` rather than wrapping.


## Non-blocking AU event ingress

AU `HandleNoteOn`, `HandleNoteOff` and `HandleControlChange` use `enqueueMidiAtFrameOffsetNonBlocking()`. That entry point never spins while waiting for the non-audio producer gate: if another UI/CoreMIDI producer is currently inserting an event, it returns `ProducerBusy` immediately so the AU event callback cannot stall behind a mutex-like wait. The regular `enqueueMidi()` / `enqueueMidiAtFrameOffset()` entry points retain serialized producer behavior for non-real-time clients. A busy AU insertion is surfaced to the Audio Unit host as an invalid-property error; a host retry or a later event can recover, but this contention path still needs stress testing under actual AU scheduling.


## AUv2 MIDI callback coverage

When a verified runtime bundle is active, the AU wrapper forwards Note On/Off, Control Change, Pitch Wheel, Channel Pressure, Poly Pressure, Program Change, Reset All Controllers, All Notes Off and All Sound Off into the same timestamped host adapter. For event types with an Apple `startFrame` argument, that offset is retained. For callbacks whose SDK signature has no frame offset (Program Change and channel-mode convenience callbacks), the event is queued at the next safe block boundary.

The host renderer remains the source of truth for Performance/Multi mode validation. Currently unsupported Performance-only mappings (including Aftertouch and Performance Program Change) are reported as rejected render events instead of mutating the inactive Multi state. Pitch Bend, Note On/Off, Sustain, All Notes Off and All Sound Off have active paths.


Panel controls expose both blocking `enqueuePanelControlAtFrameOffset()` and non-blocking `enqueuePanelControlAtFrameOffsetNonBlocking()`. AU parameter callbacks use the non-blocking variant to retain their in-buffer frame offset without spinning on the host producer lock; WebKit/main-thread updates can use the blocking wrapper.
