
# SWP00 Key On and release control

This note records the next verified connection in the portable CS1x sound path.

## Key On grouping

The SWP00 does not use one per-channel Key On register. Its four Key On control registers each carry eight channel bits:

| SWP00 register | Channel group | Bit |
|---|---|---|
| 0x0B | 0-7 | 1 << (channel - 0) |
| 0x0A | 8-15 | 1 << (channel - 8) |
| 0x09 | 16-23 | 1 << (channel - 16) |
| 0x08 | 24-31 | 1 << (channel - 24) |

The implementation exposes swp00KeyOnCommand() for pure mapping and triggerSwp00VoiceKeyOn() for the actual register write.

## Release / Note Off envelope path

The MAME SWP00 envelope implementation documents a release mechanism rather than a separate per-voice Note Off command:

1. Write 0xFF to the selected channel's Decay Level register (0x29).
2. Write 0x80 | releaseSpeed to Decay Speed (0x28), where releaseSpeed is a caller-supplied 7-bit value.

The Decay Speed write with bit 7 set moves the envelope to DECAY mode. The target 0xFF is maximum attenuation. This is implemented by triggerSwp00VoiceRelease(); it deliberately does not invent a conversion from CS1x AEG parameters to releaseSpeed.

Important reuse rule: the SWP00 envelope's Key On path checks the stored Decay Speed bit 7. A channel reused after release must have its normal per-voice Decay Speed and Decay Level restored before the next Key On, with bit 7 cleared. That restore will be part of the future exact AEG parameter mapper.

## Playback integration

applySwp00PlaybackAndKeyOn() first validates and writes the prepared plan's eight sample-stream registers and its pitch pair, then writes the Key On bit. It does not yet configure AEG/FEG/PitchEG, filter, LFO, or per-voice mixer parameters. Those controls remain separate so the current sample/pitch path is not confused with a complete CS1x voice implementation.

## Evidence and limits

The channel grouping and envelope release behavior are based on the SWP00 implementation in MAME, especially its keyon_w() dispatch, keyon() handling, decay_speed_w() and envelope stepping code:

https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp

This is evidence for the emulated SWP00 register model, not a measurement against the CS1x CPU firmware. The exact firmware-selected release speed and all CS1x-specific envelope curves are still unknown.


## Envelope status and free-voice discovery

SWP00 state selector 2 is read by writing 0x40 | channel to state-address register 0x01, then reading register 0x01. It returns the envelope mode in bits 7..6 and the upper six bits of the 12-bit attenuation level in bits 5..0.

The MAME SWP00 model defines ATTACK=0, DECAY=2 and DECAY_DONE=3. Its active predicate is true unless the mode is DECAY_DONE and the 12-bit envelope level is at least 0x800. The portable helper mirrors that predicate: mode != 3 or levelCode < 0x20. findFirstInactiveSwp00Voice() scans channels 0..31 and returns the first inactive channel; if all are active it returns no value and does not steal a voice.

The state-address register is a selector, so this read changes which status item a subsequent read of 0x01 returns. The helper does not allocate voices, choose a stealing priority, or assume the Yamaha CPU's voice-priority policy. It only reports the SWP00 envelope state.
