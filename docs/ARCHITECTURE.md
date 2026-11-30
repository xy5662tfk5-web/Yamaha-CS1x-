# Proposed architecture

The architecture is intentionally provisional until the CS1x sound-chip identity is confirmed.

    MIDI / SysEx / Performance model
                  |
           Part & voice manager
                  |
           CS1x voice parameters
                  |
       Verified waveform/address map
                  |
       Hardware-compatible sample engine
                  |
      Pitch / envelope / filter / LFO path
                  |
         Effects and stereo mixer
                  |
           Host audio callback

## Layer boundaries

- `midi`: MIDI parsing, channel state, bank/program selection, controllers and SysEx.
- `performance`: Performance/Scene model, documented layer structure, key/velocity splits.
- `rom`: safe binary loading, hashes, address maps and sample metadata.
- `dsp`: sample decoder, interpolation, pitch, envelopes, filter, modulation and effects.
- `plugin`: JUCE or another host adapter for AU/VST3/Standalone; keep host code out of the DSP core.

## DSP requirements

Do not assume a generic AWM2 implementation is equivalent to the CS1x. Register behavior, sample encoding, interpolation, envelope curves, filter coefficients and effect routing must be tied to confirmed hardware evidence. MAME SWP00 code may be reused only after compatibility is demonstrated and its BSD-3-Clause license notices are retained.
