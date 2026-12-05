# CS1x reference capture and audio comparison

## Purpose

This procedure defines repeatable captures for comparing the software renderer with a physical Yamaha CS1x. The comparison must use a recording made from a real instrument, not a YouTube mix, factory demo track, synthetic test waveform, or another Yamaha model. It separates the SWP00 sample/voice behaviour from Performance routing, effects and the analog output path.

No real-CS1x audio capture is currently committed to this repository. The procedure and comparator prepare the test; they do not constitute a completed hardware comparison.

## Capture format and signal path

For the primary reference:

1. Connect the CS1x OUTPUT L/MONO and OUTPUT R line outputs to two interface line inputs. Do not capture the headphone output for the primary test.
2. Use a clean interface path: disable input DSP, automatic gain, noise reduction, normalization, limiting and software monitoring effects. Record the interface input gain and any pad setting.
3. Capture stereo, uncompressed integer PCM WAV at 44,100 Hz / 24 bit. This matches the current SWP00 core sample rate and preserves headroom for the analog output.
4. Do not normalize the reference or emulator file. Record the interface gain and CS1x master volume so level differences remain measurable.
5. Save the MIDI event sequence used for the take and the CS1x mode, Bank MSB/LSB, Program Change, Performance name/slot, receive channel, controller state and effect settings beside the WAV.
6. Record the CS1x unit's board revision and fitted IC20/IC21 markings when available. This ties sound captures to the same hardware revision used for any ROM dumps.

For a dry engine comparison, use a single XG Multi Part, keep one note active at a time, set chorus/reverb/variation sends to zero, and disable insertion/global effects in the instrument's effect configuration where that mode permits it. The MIDI generator sends CC91/CC93/CC94 = 0; this zeroes the Part send levels but does not itself disable an insertion Variation effect or reset the global effect types/parameters. Record the exact effect configuration. Capture a second effects-on pass separately; do not mix dry and wet results into one baseline.

## Required test set

Use the same MIDI file/event list for the physical CS1x and software renderer. Keep the sequence and event timing unchanged.

| Capture | What it verifies | Minimum metadata |
|---|---|---|
| Single-note sustain | Attack, steady-state spectrum, looping and pitch | Bank, program, note, velocity, hold duration |
| Note-off / release | Release trigger, release time and tail | Same selector; note-off frame |
| Velocity sweep | Velocity layers and amplitude response | Fixed note; velocities 1, 32, 64, 96, 127 |
| Key sweep | Key zones, multisample switches and root pitch | Fixed velocity; notes spanning the keyboard |
| Multi-element voice | Layered elements and element-specific splits | Selector, element count where documented, notes and velocities |
| Performance mode | CS1x layer routing, detune, note/velocity splits | Performance SysEx snapshot and MIDI sequence |
| Effects-on pass | Reverb, chorus, variation and mix routing | Exact effect types, parameters and send values |

Start with a one-Part XG Multi test to reduce ambiguity. Do not infer AWM2 element count or sample IDs from a preset name or the Data List's Performance Layers column.

## Files and naming

Keep the files outside the Git repository unless they are cleared for redistribution. A local capture directory can use:

    captures/
      cs1x-unit/
        metadata.json
        dry/
          bank000_program001_note060_vel100.wav
          bank000_program001_note060_vel100.mid
        effects/
          bank000_program001_note060_vel100.wav
          bank000_program001_note060_vel100.mid
      emulator/
        matching-dry.wav
        matching-effects.wav
      reports/
        dry-comparison.json
        effects-comparison.json

Metadata should include the CS1x serial/board revision if known, chip markings, sample rate/bit depth, audio-interface model, input gain/pad, master volume, MIDI file hash, patch selectors, controller/effect state, and any timing adjustment applied. Do not publish copyrighted ROM bytes or board firmware as part of the capture package.

## Capture the actual Current Performance from the CS1x

Yamaha's Data List documents a native CS1x bulk-dump request for Current Performance. Send the following single SysEx message to the CS1x MIDI IN:

```text
F0 43 2n 4B 60 00 00 F7
```

`n` is the low-nibble MIDI Device Number configured in the CS1x. Generate the exact request file with:

```sh
python3 tools/make_cs1x_current_performance_request.py captures/request-current-performance.syx --device-number 0
```

Set the instrument to **Performance Mode** before sending the request. Yamaha documents Current Performance Data as ignored in Multi Mode. The request is one base-address request at `60 00 00`; the reply is the complete current edit-buffer snapshot, represented by the existing parser as seven concatenated packets: three Common packets plus four Layer packets. The layer blocks use addresses `60 01 00` through `60 04 00`. Do not send five separate requests unless a device capture proves that the target firmware requires that alternative.

Record the CS1x MIDI OUT reply as a raw `.syx` stream, without editing or stripping packet bytes. Then inspect it with the repository's parser:

```sh
build/cs1x_inspect captures/cs1x-current-performance.syx
```

Save the raw file, a SHA-256 hash, the instrument mode, MIDI Device Number, selected Performance name/slot, board revision and capture date. The dump recovers genuine Performance/Common/Layer assignments and controls; it does **not** reveal the SWP00 Wave IDs, physical sample offsets, AWM2 sample directory or ROM contents.

## Repeatable MIDI performance sequence

Generate the same Standard MIDI File for the hardware capture and software render:

```sh
python3 tools/generate_cs1x_reference_midi.py captures/cs1x-xg-reference.mid \
  --bank-msb 0 --bank-lsb 0 --program 1 --channel 1 --tempo 120
```

The default selector is XG Bank 0 / Program 1. The sequence configures a single XG Multi Part, clears previous voices, centres pan, sets fixed Part volume/expression and sets reverb/chorus/variation sends to zero. It then plays a sustained C4, repeats C4 at velocities 1, 32, 64, 96 and 127, and sweeps notes C3, F#3, C4, F#4 and C5 at a fixed velocity. The MIDI generator is a control fixture, not a factory AWM2 map and not a sample-data source.

Set the real CS1x to XG Multi mode before sending the file. Confirm that the selected Bank/Program is valid on the unit and record that exact selector in the capture metadata. Use the same generated `.mid` file for the emulator render; do not manually replay the notes.

The sequence does not issue proprietary CS1x Performance-mode SysEx, infer Performance element counts, or guarantee that every alternative bank is implemented by every XG host. For Performance-mode captures, save the actual Current Performance bulk dump and document the target layer state separately.

Run generator tests with:

```sh
python3 -m unittest tools/test_generate_cs1x_reference_midi.py -v
```
## PCM comparison utility

tools/compare_cs1x_audio.py compares two uncompressed integer-PCM WAV files. It supports 8/16/24/32-bit PCM, mono or stereo, and requires identical sample rate and channel count. It never resamples, normalizes, denoises or automatically time-aligns the files.

Example:

    python3 tools/compare_cs1x_audio.py \
      captures/cs1x-unit/dry/reference.wav \
      captures/emulator/dry/render.wav \
      --offset-frames 0 \
      --json-report captures/reports/dry-comparison.json

--offset-frames is the emulator's start offset relative to the reference: a positive value means the emulator starts later; a negative value means the emulator starts earlier. Use an offset only when the capture start difference is known. Do not adjust the offset merely to maximize the correlation without recording that choice.

The JSON report includes, per channel and for all channels combined:

- DC offset, RMS and peak level for reference and emulator;
- emulator/reference level delta in dB;
- RMS error, relative error, maximum absolute error and error level in dBFS;
- SNR and normalized correlation;
- exact frame offset and number/duration of compared frames.

Correlation is useful for diagnosing gain, polarity, phase or timing differences; it is not a perceptual similarity score. A high correlation can coexist with a wrong sample, envelope, loop or stereo image. The metrics also include the CS1x DAC/analog output and audio-interface path unless those stages are independently characterized.

Run its regression suite with:

    python3 -m unittest tools/test_compare_cs1x_audio.py -v

## Acceptance gates

A capture is valid for comparison only when the WAV format, MIDI sequence, patch state, timing and signal path are recorded. A sound-engine claim needs repeated takes and separate dry/effects-on reports. A sample-zone or ROM identity claim needs additional ROM/directory evidence; matching one audio note does not prove that an entire ROM or AWM2 map is identical.

The repository currently has no real CS1x WAV references, no validated CS1x Wave ROM 1/2 dumps, and no production IC20/IC21 bus windows. Until those inputs are supplied, the correct output state remains the explicitly labelled Audition Tone fallback rather than a synthetic table presented as factory sound.
