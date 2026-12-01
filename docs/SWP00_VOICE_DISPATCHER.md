# SWP00 Performance voice dispatcher

Swp00VoiceDispatcher is the bridge between the four-layer Performance router, explicit AWM2 zone/sample maps and SWP00's 32 streaming channels.

## Note On

noteOn(performance, midiChannel, note, velocity):

1. Calls routePerformanceNoteOn() and obtains the enabled Performance layers that pass key/velocity windows.
2. Scans SWP00's internal envelope state for the first channel whose envelope is inactive.
3. Resolves the layer's bank/program/key/velocity in Awm2VoiceMap and validates its sample record against the wave-bus map.
4. Programs the eight sample registers and calibrated 0x34/0x35 pitch pair.
5. Issues the grouped one-bit Key On command and records the channel against the originating MIDI input channel/note.

Every matching layer gets a distinct free SWP00 channel. An unmapped layer is reported but does not prevent another mapped layer from starting. If all 32 channels are active, the dispatcher reports NoIdleVoice; it never steals an active voice. The result includes per-layer status/channel diagnostics.

## Note Off

noteOff(midiChannel, note, releaseSpeedByLayer) matches the oldest held note group for that MIDI channel and key (FIFO for repeated equal notes). It checks each group's channel envelope and issues the SWP00 release sequence only for channels still active. The MIDI-held group is removed; SWP00 retains the channel until its release envelope becomes inactive, at which point a later Note On can reuse it. Before reusing a released channel, the dispatcher restores the channel's pre-release Decay Speed and Decay Level bytes; SWP00's Key On path interprets a lingering Decay Speed bit 7 as immediate release. If a one-shot envelope becomes inactive before its physical MIDI Note Off, channel reassignment detaches that stale lease from the older held-note group. Its eventual Note Off then cannot release a newer sound on the same channel.

releaseSpeedByLayer contains four 7-bit SWP00 release-speed bytes indexed by Performance layer 0..3. The dispatcher does not convert the raw CS1x AEG Release parameter into this byte. That conversion is not yet evidenced; the host must supply it or leave note release disabled until the mapping is recovered.

## Limits

- Allocation policy is first inactive SWP00 channel, ascending 0..31. No voice stealing, priority, mono legato, sustain pedal or arpeggiator scheduling is claimed.
- One matching voice zone is selected for each Performance layer. Additional velocity/key splits are represented by non-overlapping Awm2VoiceZone records.
- Velocity sensitivity, AEG/FEG/PitchEG, filter, LFO and per-voice mixer conversion are still not programmed from CS1x layer bytes.
- When an inactive channel is reused, stale leases in older still-held MIDI note groups are removed. A pre-release Decay Speed/Level pair is also restored before Key On so the old release-trigger bit cannot cause an immediate-release retrigger. This prevents a late Note Off for an ended one-shot from releasing a newer voice on the reused channel.
- Calls that inspect/write SWP00 state must be serialized against render() and other register access. No sample-accurate audio-thread scheduler is implemented.
- Tests use invented PCM/sample addresses and synthetic Performance layers. They validate event/register plumbing only, not original CS1x waveform or preset sound.

See AWM2_VOICE_ZONE_MAP.md and SWP00_KEYON_RELEASE.md.
