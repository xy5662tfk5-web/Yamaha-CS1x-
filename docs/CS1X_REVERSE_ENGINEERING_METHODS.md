# Reverse-engineering method notes: lessons from the JP-8000 DSP case study

Last updated: 2026-12-11

## Why this reference is useful

The Habr article “С танцпола под микроскоп: как энтузиасты воссоздали в коде культовый синтезатор из 90-х” describes the reverse-engineering work by Giulio Zausa and The Usual Suspects on Roland JP-8000 / JP-8080 and the proprietary DSP later emulated by the JE8086 project.

The article is not a CS1x hardware reference and its DSP architecture, firmware, instruction set, register map, and SuperSaw algorithm must not be transplanted into this project. Its value is methodological: it demonstrates how a team moved from incomplete documentation and opaque binary data to testable models, using cross-checks between static analysis, black-box experiments, hardware observations, and audio output.

Source: https://habr.com/ru/companies/bastion/articles/1116596/

## Lessons worth reusing

### 1. Keep the host CPU and sound processor as separate research targets

The JP-8000 investigation first separated the host microcontroller's responsibilities from the proprietary sound DSP. Reproducing host boot/control behavior made it possible to observe how programs were loaded into the sound processor, but it did not by itself explain the DSP.

For CS1x this separation is especially important:

- **Host/control side:** H8/3002 and IC15 Main ROM (1 MiB), Performance/voice selection, parameter handling, and communication with the sound ASIC.
- **Audio side:** SWP00 sample playback and its wave bus to the physical IC20/IC21 waveform ROMs.
- **Musical data:** Performance layers, PRE voice selectors, element maps, sample descriptors, tuning and voice-control settings.

A MU50 H8/3003 image is a cross-model reference only. Likewise, a confirmed SWP00 family relationship does not make the MU50 host firmware, voice tables, or physical wave-bus layout interchangeable with CS1x data.

### 2. Use controlled black-box experiments when a field has no reliable label

The JP-8000 team used a related product's diagnostic mode and a hardware test fixture to submit controlled operations and observe the results. Changing one parameter at a time exposed relationships between input values, instruction fields, memory operations, and returned data.

CS1x adaptation:

1. Choose one known Performance and preserve its original seven-packet SysEx dump.
2. Capture a baseline audio output using fixed notes, velocities, duration, sample rate, gain and effect state.
3. Change exactly one documented control (for example a single CS1x knob or one layer parameter), then capture the new SysEx state and audio again.
4. Diff the raw parameter bytes first. Record exact changed offsets; do not immediately assign semantic meanings to neighboring bytes.
5. Compare the audio difference and repeat at several notes/velocities to separate global controls from key- or velocity-dependent behavior.

The native Current Performance dump request and parser are already implemented in this repository; see `tools/make_cs1x_current_performance_request.py` and [IC15 Main ROM discovery](CS1X_IC15_MAIN_ROM_DISCOVERY.md). Instrument-side captures should remain unmodified, hashed originals. Derived or normalized copies belong in a separate folder and must record the exact transformation.

### 3. Correlate binary evidence with bus and register observations

In the article, the investigators did not rely on guessed instruction names alone. They compared candidate operations with logic-analyzer activity on memory control lines and used observable read/write behavior to refine the model.

For CS1x, the equivalent evidence chain is:

`Performance SysEx selector` → `host voice/element descriptor` → `Wave ID/sample descriptor` → `IC20/IC21 address window` → `SWP00 channel registers` → `audio output`.

A candidate mapping becomes stronger when independent links agree: the selected PRE bank/program is present in a real Performance dump; its descriptor points inside a physically identified ROM window; the format and loop fields are accepted by the SWP00 model; and a repeatable audio capture matches the expected note/velocity behavior.

Do not infer a chip-select window from a plausible-looking sample address alone. A logic-analyzer capture or board schematic can establish address and chip-enable behavior; a ROM hash only establishes image identity against a reference.

Electrical probing is optional research, not a prerequisite for a MIDI-driven plugin. Any live board probing should use documented test points and suitable isolation/protection; do not improvise connections to unknown pins on a powered board.

### 4. Build differential tests between hardware and the emulator

The article describes running identical instruction tests on the physical DSP and the emulator, then using randomized/fuzzed inputs to find edge cases. The final audio comparison exposed problems that instruction-level tests alone had not caught, including a DC offset caused by a memory-management bug in the emulator.

CS1x adaptation:

- Keep deterministic test vectors for MIDI note-on/off, sustain, bank/program selection, key/velocity boundaries, sample formats, loop wraps and pitch transposition.
- Where the original instrument can be captured, run the same vector on the CS1x and on the emulator.
- Compare both internal evidence (SysEx bytes, resolved voice/element/sample IDs, register writes) and external evidence (aligned audio, peak/RMS level, DC offset, waveform difference and loop continuity).
- Keep hardware capture, emulator render and analysis report as separate files with hashes and the exact test conditions.
- Fuzz parsers and offline descriptor validators with malformed data; do not send randomized commands to a physical instrument.

An audible note is only a smoke test. It does not prove the right sample, root pitch, velocity response, envelope, pan, or loop behavior was selected.

### 5. Validate the smallest model before trying to reproduce the complete instrument

The article's team used a simple, predictable operation as an anchor, then expanded the instruction set operation by operation. The same principle applies here: first validate a known sample window and one note, then add pitch, interpolation, loop, key/velocity selection, layers, effects and parameter modulation in separate testable stages.

For the current CS1x project, the most useful staged checks are:

1. One independently verified ROM window and one known sample format.
2. A single note at a known pitch and velocity.
3. A looped sample with a stable loop boundary and interpolation guards.
4. A known PRE selector and its real element/sample map.
5. Multi-layer Performance behavior, then effects and real-time controls.

This helps identify whether a mismatch is in the ROM map, sample decoder, pitch word, layer routing, register conversion, or output stage.

### 6. Optimize only after the model is correct and measured

The JP-8000 DSP emulator initially ran below real time. The team first reduced interpreter overhead, then introduced JIT compilation after profiling showed that instruction execution was the bottleneck. The article also describes why naïvely parallelizing tightly coupled DSPs can lose performance to synchronization costs.

For CS1x this is a lesson in sequencing, not a request to add JIT now:

- Keep the SWP00 renderer deterministic and faithful before optimizing it.
- Measure worst-case CPU use under the actual plugin buffer size, sample rate and polyphony.
- Preserve sample-accurate state transitions and loop continuity when changing the processing structure.
- Do not add worker threads to the real-time audio callback without a measured design that respects voice state and host deadlines.
- A JIT for the H8 host is not required merely to recover the PRE sample directory. Static disassembly and data-structure recovery are the current task; full original-firmware execution is a separate, optional goal.

## What is specifically different from the JP-8000 case

| JP-8000 case study | CS1x project |
|---|---|
| Proprietary multi-DSP sound processor requiring instruction-set recovery | SWP00 family has an available MAME implementation to use as a starting reference |
| Four DSPs connected in a processing chain | CS1x sound path is based on its SWP00 ASIC and AWM2 sample ROMs |
| Main mystery was DSP program execution and SuperSaw generation | Main missing information is CS1x host-side PRE voice/element/sample metadata and exact hardware mapping |
| Diagnostic mode of a related rack unit helped discover the proprietary DSP protocol | Current Performance SysEx dumps and controlled CS1x audio captures are the accessible first-line evidence |
| JIT was needed to run the emulated DSP chain in real time | JIT is not currently justified for the SWP00 sample renderer |

The article's specific oscillator count, detune constants, 88.2-kHz SuperSaw technique, DSP opcodes, memory addresses and four-chip scheduling belong to Roland JP-8000/JP-8080. They are included here only as examples of the kinds of details a reverse-engineering team can uncover, not as CS1x specifications.

## Current application to CS1x

The immediate actionable path remains:

1. Obtain a stable, authorized physical IC15 Main ROM read and preserve its raw hash.
2. Run the generic H8/300H disassembly profile in both candidate word orders; validate the reset vector and code ranges before interpreting them.
3. Search for voice/element tables and references to SWP00/ROM address ranges, keeping every proposed field tagged as a hypothesis until cross-checked.
4. Use the verified factory Preset bank to seed the PRE00–PRE03 selector test matrix; all 314 active layer selectors now resolve to the project's PRE catalogue.
5. Resolve those selectors to actual elements, Wave IDs and sample descriptors only when IC15/physical-board evidence supports the interpretation.
6. Validate the resulting runtime map against real CS1x audio captures, not just synthetic fixtures or MU50-derived reference sounds.

The missing IC15 image and physical CS1x Wave ROM reads remain external evidence requirements. This methodology makes the next steps testable; it does not manufacture the absent data.


## Practical tool: controlled Performance SysEx byte diff

The repository includes `tools/compare_cs1x_performance_dumps.py`. It compares two 317-byte bank-page records or 319-byte edit-buffer snapshots, validates every Yamaha checksum, reports exact changed payload offsets, and separately decodes only the directly verified layer selector fields (MSB, LSB, Program Change and Receive Note enable). For a full 128-slot bank, pass the one-based `--slot` number.

It deliberately leaves every undocumented byte as an anonymous offset/value pair. A result such as layer-1 payload byte +0x1F changing from 0x00 to 0x55 is evidence of a change, but not proof that the byte is Attack, Cutoff or LFO depth.

See [CS1x capture and diff workflow](CS1X_CAPTURE_DIFF_WORKFLOW.md).
