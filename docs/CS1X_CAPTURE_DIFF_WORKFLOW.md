# CS1x controlled Performance capture and byte-diff workflow

## Goal

Compare two raw CS1x Performance SysEx snapshots after changing exactly one control on the original instrument. The tool reports every changed data-byte offset and separately names only the selector fields already supported by packet evidence.

It does not capture MIDI/audio, infer undocumented parameter names, alter the input dumps, or send commands to the instrument.

## Capture procedure

1. Select one known Performance on the CS1x (preferably a copy of a User Performance).
2. Save a baseline Current Performance SysEx dump and preserve the original file unchanged.
3. Record the knob/parameter position, MIDI note and velocity sequence, effect state, audio sample rate and recording gain.
4. Change exactly one control. Do not change Scene, layer selection, program, or effects at the same time unless that is the experiment.
5. Save a second dump using the same method and repeat the same MIDI/audio sequence.
6. Compare the two dumps; keep both originals, the JSON report and the WAV captures together.

## Commands

For two individual Performance snapshots:

```sh
python3 tools/compare_cs1x_performance_dumps.py \
  --before ./captures/before.syx \
  --after ./captures/after.syx \
  --json-out ./captures/before-after.diff.json
```

For slot 12 in two complete 128-slot banks:

```sh
python3 tools/compare_cs1x_performance_dumps.py \
  --before ./captures/bank-before.bank \
  --after ./captures/bank-after.bank \
  --slot 12 \
  --json-out ./captures/slot-12.diff.json
```

Supported seven-packet data-count layouts:

- Bank record: `2E, 15, 09, 29, 29, 29, 29` (317 bytes).
- Edit-buffer snapshot: `2E, 17, 09, 29, 29, 29, 29` (319 bytes).

Every packet must pass Yamaha manufacturer/model header, packet length, F0/F7 framing and 7-bit checksum checks. Malformed or unknown layouts are rejected rather than silently normalized.

## Reading the JSON

- Input hashes, Performance names, packet counts and address bytes are recorded under `before` and `after`.
- `changed_payload_byte_count`, `packet_summaries` and `changed_bytes` identify exact changed bytes and raw record offsets.
- `layer_selector_changes` names bank MSB/LSB, Program Change and Receive Note enable changes.

Only the Performance name, layer selectors and framing/checksums are interpreted. Every other byte is reported anonymously. A change at `layer-1 payload +0x1F` must not be called Attack, Cutoff or LFO depth without independent evidence.

## Pair the byte diff with audio evidence

For both captures, render or record the same note/velocity sequence. The eventual comparison should include aligned waveform, peak/RMS level, mean/DC offset, pitch/tuning, attack/release timing, loop continuity and sustained spectrum.

Do not compare unrelated presets or recordings with different velocities, gain, effect settings or note duration. A changed SysEx byte plus a repeatable audio difference across controlled notes is stronger evidence than either observation alone.

## Data integrity

The utility never writes to the original dumps. Its JSON includes source SHA-256 hashes. Preserve the untouched hardware reads; place byte-swapped, reframed or otherwise transformed copies in separate files with an explicit manifest.
