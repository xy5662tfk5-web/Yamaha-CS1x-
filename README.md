# Yamaha CS1x Emulator

An independent research and development project for a software instrument inspired by, and aiming for behavioral compatibility with, the Yamaha CS1x.

**Current status: portable SWP00 sound core ported; CS1x instrument integration is still in progress.** No Yamaha firmware or waveform ROM images are included. The project deliberately does not replace missing ROM content with unrelated samples or claim that placeholder DSP is authentic AWM2. The CS1x uses the SWP00 family shared with the MU50, but its physical Wave ROM organization differs; the MU50 ROM image is treated only as a comparison candidate.

## Goals

- Reconstruct the CS1x's documented Performance, Voice, MIDI and SysEx behavior.
- Identify and validate the correct ROM images from legitimate board dumps.
- Build a sample-based audio engine around verified CS1x data and measured behavior.
- Investigate the Yamaha sound hardware and reuse compatible, license-compliant research where appropriate.
- Deliver macOS Intel (x86_64, Monterey 12.7.6 target) builds for AU, VST3 and Standalone, with Logic Pro compatibility.

## Important terminology

AWM2 is Yamaha's sample-based synthesis technology, not a single universally identical chip implementation. The CS1x Service Manual identifies its sound ASIC as SWP00; the remaining physical-board check is to confirm that a target unit matches the documented board revision and fitted parts. This does not make another Yamaha instrument's firmware or ROM interchangeable.

The June 1996 CS1x Service Manual confirms that the CS1x uses the same `TC170C120SF-003 / XQ036A00 SWP00` ASIC emulated by MAME for the MU50. MAME's SWP00 device is therefore the primary sound-core reference. The complete MU50 machine is not a drop-in CS1x driver: the CPU, Main ROM, Wave ROM organization and front-panel/control logic differ, and SWP00 output fidelity still needs comparison against a real CS1x. See [the SWP00 compatibility note](docs/CS1X_SWP00_HARDWARE.md), the [full hardware/firmware requirements inventory](docs/CS1X_FULL_HARDWARE_REQUIREMENTS.md), the [MU10 H8/3002 + SWP00 comparison](docs/MU10_HOST_REFERENCE.md), and the [Performance/Multi/Arpeggiator requirements](docs/CS1X_MULTI_ARPEGGIATOR_EFFECT_REQUIREMENTS.md). The XG Multi parser now stores both documented per-part blocks (08 pp 00, 0x29 bytes; 08 pp 30, 0x3F bytes), validates XG Parameter Change/Bulk Dump data and resets both blocks on XG System On. A Multi Part Note On router emits requests after receive-channel/Omni/off, note-message switch, key/velocity window and Note Shift checks; drum modes remain isolated from the melodic voice path. Those requests now feed the shared 32-channel SWP00 allocator when a matching AWM2 sample zone, calibrated root pitch and explicit 16-register control profile exist. The melodic path still does not implement Drum Setup, original voice-priority/stealing, multi-element voice expansion or per-Part tone/mixer/effect register translation. XG Multi Velocity Sensitivity is applied before velocity-zone selection, and Element Reserve is enforced across the modeled 32-channel pool; single-zone velocity-to-amplitude response remains open. The service manual also identifies a keyboard-side HD63B05V0D73P processor on the MKS2 board; its internal 4 KiB mask ROM is needed only if we choose to boot the original keyboard-scanner firmware, not for host-MIDI plugin operation.

## Repository layout

```text
include/cs1x/     Public C++ interfaces
src/              SysEx, Performance, voice-map, physical ROM inventory and SWP00 DSP core
tests/            Smoke tests
roms/             Local ROM dump location; binaries are ignored by Git
tools/            ROM hash/size audit utility
docs/             Hardware, ROM, DSP and research notes
```

## Build the current scaffold

Requires CMake 3.20+ and a C++17 compiler.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build --output-on-failure
```

On an Intel Mac, use an x86_64 terminal/toolchain. The portable SWP00 core renders 44.1 kHz stereo float audio when supplied waveform bytes and valid SWP00 register programming. A separate physical Wave ROM inventory now accepts CS1x Wave ROM 1 (4 MiB) and Wave ROM 2 (512 KiB), validates each chip's exact size and keeps their address spaces independent. The repository now decodes documented CS1x Performance/Common/Layer parameters, normalizes layer program numbers correctly (raw SysEx 0..127 to Data List 1..128), resolves PRE00–PRE12 and XG/SFX bank families, with populated PRE01–PRE11 and XG Normal voice names and routes MIDI note-ons through the four layer key/velocity windows. It does not yet translate those high-level controls into the exact SWP00 voice/sample addresses and native register curves, recover the physical-to-SWP00 bus/address mapping, or contain verified CS1x Wave ROM dumps; it is therefore not yet a usable CS1x instrument and does not yet build an AU/VST3/Standalone plugin. See [the portable SWP00 migration note](docs/PORTABLE_SWP00_CORE.md).

## Inspect a ROM dump

Place a dump you are authorized to use under `roms/` (ROM binaries are excluded from Git), then run:

```bash
python3 tools/rom_audit.py roms/your_dump.bin
```

The tool reports file size, CRC32, SHA-1 and SHA-256. A matching hash proves identity only against a known reference hash; a filename or chip label alone does not establish authenticity.

## ROM policy

Do not commit Yamaha firmware, Wave ROM contents, service-manual scans, or other copyrighted dumps unless you have the necessary rights. Keep private/local ROM files under `roms/`; `.gitignore` excludes binary images by default. Record hashes and provenance in `docs/ROM_MANIFEST.md` without uploading the image itself.

## Research references

- MAME SWP00 sound device: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp
- MAME SWP00 interface: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.h
- MAME Yamaha MU10 driver and ROM declarations: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu10.cpp
- MAME Yamaha MU50 driver and ROM declarations: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu50.cpp
- Yamaha CS1x documentation should be treated as the primary source for CS1x-specific facts; add exact revision/page references to `docs/REFERENCES.md` as they are verified.

See `docs/RESEARCH_STATUS.md` before making assumptions about compatibility.

## Licensing

Original project files are offered under the MIT License. Third-party code and documentation remain under their own licenses. The portable SWP00 voice/DSP source is adapted from MAME and is covered by the BSD-3-Clause notice in THIRD_PARTY_NOTICES.md and third_party/licenses/BSD-3-Clause-MAME.txt. Other repository files are governed by their own license/provenance notices.


## TD01 tutorial disk and SysEx importer

The Yamaha Europe TD01-CS1xYE tutorial floppy (June 1996) adds six unique temporary/edit-buffer Performance snapshots: Ap-DEMO1, Ap-DEMO2, Ap-DEMO3, Dist Kik, Synchord and SweepRun. Each is a 319-byte, seven-packet CS1x SysEx snapshot with valid checksums. The TUTORPFM.MID 128-slot transfer matches the earlier TutorialPFM.syx bank record-for-record.

The C++ core now contains a Yamaha CS1x SysEx splitter, checksum validator, seven-packet Performance parser, 128-slot bank parser and cs1x_inspect CLI. It supports 317-byte bank records and 319-byte individual/edit-buffer records, preserves variable packet order, and can reconstruct a complete bank including preamble and trailer. See docs/TD01_TUTORIAL_DISK.md and docs/CS1X_SYSEX_FORMAT.md.

Build and test:

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
    cmake --build build --parallel
    ctest --test-dir build --output-on-failure

Inspect files:

    build/cs1x_inspect path/to/performance.syx
    build/cs1x_inspect path/to/bank.syx

This now includes a Data List-based Performance decoder and a four-layer note router; `cs1x_inspect` prints the grouped raw layer controls and the complete 41-byte layer payload in hex for reverse-engineering. The router produces validated intermediate layer/voice requests; it is not yet an exact SWP00 register programmer or audible CS1x preset player. Firmware and waveform ROM are not included.

## Wave ROM 1 comparison reference

The CS1x service parts list identifies Wave ROM 1 as Yamaha XR709A00 / MX23C3210MC-12 (32 Mbit, 4 MiB). The same Yamaha part number is listed in the QY700 service manual. MAME's MU10 driver contains a 4 MiB reference image (xr709a0.ic11, CRC32 4261c0bc, SHA-1 5286b933976f9e3a9ca82523b8d591b616cf9479). This is the primary comparison candidate for CS1x Wave ROM 1; a physical CS1x dump still needs to be hashed or compared byte-for-byte before calling it identical.

Run the local comparison tool with legally obtained images:

    python3 tools/compare_cs1x_wave1_reference.py --wave1 /path/to/CS1x_Wave1.bin --reference /path/to/MU10_xr709a0.ic11 --wave2 /path/to/CS1x_Wave2.bin

To inspect only the 512 KiB chip against the 4 MiB reference, omit `--wave1`; the tool will search for an exact byte-for-byte subimage at any offset.

See [the MU10 reference note](docs/CS1X_WAVE1_MU10_REFERENCE.md). ROM images are not included in this repository.

## Sample-map and SWP00 integration layer

The core now includes an explicit, evidence-aware `Swp00WaveBusMap` and an `Awm2SampleMap`. The bus map has no hard-coded CS1x chip-select windows; each window must be backed by a schematic or dump reference. A validated sample record can be converted into SWP00's eight streaming-block register writes using `encodeSwp00SampleRegisterWrites()`. See [SWP00 Wave Bus and AWM2 Sample Map](docs/SWP00_WAVE_BUS_AND_AWM2_SAMPLE_MAP.md).

## Performance layer to AWM2 voice-zone preparation

The code now has an `Awm2VoiceMap` that resolves a routed Performance layer by bank MSB/LSB, normalized program number, output key and input velocity into an explicit multisample zone. Each zone points to an `Awm2SampleMap` record and prepares SWP00 sample-register writes plus root-key/semitone and mix metadata. No real CS1x zones are preloaded because the AWM2 sample directory and physical Wave ROM dump are not yet recovered. Pitch register scaling is implemented for calibrated root-pitch words. XG Multi Velocity Sensitivity now shapes velocity before zone lookup; exact hardware rounding and velocity-to-amplitude conversion remain open, as do Performance envelope/filter/LFO conversions. See [AWM2 Voice Zone Map](docs/AWM2_VOICE_ZONE_MAP.md).


The AWM2 sample-map validator models SWP00's streaming block: start is the count of samples before the loop anchor, the sample address points at position zero, and a neighbouring sample is required for linear interpolation. Guard bytes and pre-loop coverage are checked before any register write plan is produced. `applySwp00SampleRegisterWrites()` checks the playback plan's canonical sample address/start/loop/format fields and all eight register writes. The combined `applySwp00PlaybackRegisters()` validates all eight sample writes plus the two calibrated pitch writes before applying the full sample/pitch setup; neither helper triggers Key On.


## SWP00 pitch-word conversion

The core now decodes/encodes the SWP00 16-bit exponent/mantissa pitch format and transposes a calibrated root pitch by semitones and cents. A voice zone must explicitly supply its root pitch word; this generic conversion does not invent CS1x root-pitch data. See [AWM2 Voice Zone Map](docs/AWM2_VOICE_ZONE_MAP.md).


The repository includes a [TD01 layer-parameter distribution snapshot](docs/TD01_LAYER_PARAMETER_DISTRIBUTION.md). CI also runs `tools/summarize_cs1x_layer_payloads.py` against the raw `cs1x_inspect` reports and uploads JSON/Markdown frequency tables with the extracted Performance fixtures.


Core renderer / layer-summarizer baseline CI: [46568433664](https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/46568433664) — 8 CTest tests, 15 Python tests (11 ROM comparison + 4 layer summarizer), 262 Performance decode operations, and 1,048 raw layer-payload rows summarized into the inspection artifact.

Latest full Performance collection + voice-map CI: [46623702186](https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/46623702186) — 995 files scanned, 894 checksum-valid originals, 74 checksum-unverified semantic decodes, 27 structural rejects, 11 strict alternate-framing recoveries, 44 recovered layer rows, 3 exact duplicates and 4 new Bank/Program selectors. Bank 40 / Program 53 resolves to `ChoirStr` in `Jarre`.

Voice bank catalog: [docs/CS1X_VOICE_BANK_MAP.md](docs/CS1X_VOICE_BANK_MAP.md) — all 128 XG Bank 0 names and 90 populated alternative-bank entries, including 28 Bank 40 voices. Blank Data List cells remain unnamed.

## Full Performance collection audit

The extracted editor library contains 995 .syx / .sx candidates. The source-quality audit reports 894 checksum-valid original files (878 individual Performances plus 16 banks), 74 checksum-unverified but structurally decoded Performances, and 27 initial rejects: 12 alternate 0x64/0x2F packet-marker candidates, 12 CRLF-derived candidates, 2 slot-address mismatches, and 1 common-block-only file. Eleven alternate-framing derivatives pass all seven checksums and the strict C++ parser; they remain separate from the 894 originals. The twelfth alternate-framing candidate (crybass) remains unverified. A follow-up exact-reference pass recovers 9 of the 12 CRLF-derived candidates by 11 payload-only 0x0D-to-0x0A substitutions; each recovered stream passes all seven checksums and exactly matches a checksum-valid same-name reference SHA-256. Churchor, Hammond and Hammond2 remain unresolved. All derived files remain separate from original-source counts. See docs/PERFORMANCE_COLLECTION_AUDIT.md and docs/CRLF_PERFORMANCE_RECOVERY.md.


## XG Multi Part state and MIDI routing

Each Multi Part stores the separate Data List 1-5 base record and Data List 1-6 extended record. The XG SysEx parser accepts the 41-byte block at address `08 pp 00` and the 63-byte block at `08 pp 30`, preserving the documented address gap rather than inventing padding. `MultiModeState` also applies incoming CC0/CC32 Bank Select and Program Change to matching Parts subject to their XG receive switches; the selected Bank/Program is then used by the next note's voice-zone lookup. Standard CC1/5/7/10/11/64/65/66/67 is accepted through both the general Receive Control Change switch and each controller-family switch. Volume/Pan update the documented Part values; modulation, expression, hold, portamento and pedal values are retained in live per-Part state and copied to each note request. `routeNoteOn()` produces fixed-capacity per-part requests and enforces channel matching, Omni/off, Receive Note Message, key and velocity limits, and Note Shift. `Swp00VoiceDispatcher::noteOnMultiPart()` sends those requests through the shared 32-voice pool, with separate per-Part Note Off, sustain and CC123 handling. Playback still requires an explicit AWM2 sample zone, calibrated root pitch and SWP00 register profile; original voice-priority/stealing, multi-element voice expansion, velocity-to-amplitude response, Drum Setup and native tone/effect DSP translation remain open. Element Reserve and the XG velocity curve before zone lookup are implemented.

The dedicated C++ Core Build and Tests workflow configures the C++17 project, builds every target and runs the complete CTest suite on each push/PR to `main`.


## Multi Part Pitch Bend / Aftertouch and MIDI event timing

Multi Part now accepts 14-bit Pitch Bend, Channel Aftertouch and per-key Aftertouch subject to XG receive-channel and receive-switch settings. Their documented pitch controls are applied by recomputing each active voice's SWP00 0x34/0x35 pitch pair from a saved canonical base word; new notes inherit held modulation, and refreshMultiPartPitch() applies SysEx receive-switch/depth edits to held voices. The sample-frame queue and renderSwp00MultiPartMidiBlock() can schedule these events between audio segments along with per-Part Note On/Off and All Notes Off. This verifies event/register plumbing with synthetic samples; it does not claim exact Yamaha firmware timing or full Aftertouch filter/amp/LFO mapping. The dispatcher remains an offline/reference path, not yet real-time safe for an AU/VST callback.

The Multi Part frame renderer also processes timestamped CC0/CC32 Bank Select, Program Change, supported generic Part CC events and per-Part Hold1/CC64 before subsequent Note On or Note Off events. Each voice lease retains its Part's Receive Hold1 switch and pedal state: a mixed multi-part chord can release one Part immediately while keeping another pending until CC64-up. Multi's SustainPedal event maps to this Part-specific XG path; Performance keeps the original channel-global Sustain handler.

XG Multi Part also implements per-Part Sostenuto/CC66. At the CC66 rising edge the dispatcher captures only the already-held voice leases belonging to Parts with Receive Sostenuto enabled; notes played after the pedal is down are not captured. Note Off waits for either captured Sostenuto or that Part's Hold1, and each pedal-up releases only leases no longer held by another source. CC66 follows the sample-frame event queue in Multi mode.


Multi Part Element Reserve (base Part offset 00) is now validated against the aggregate 32-element budget. The allocator preserves enough idle SWP00 channels for other Parts to reach their assigned reserves and keeps each channel's Part ownership through the release envelope. This is a no-steal policy: it reports a reserve-blocked layer instead of cutting another Part's active sound. The current zone model treats one AWM2 zone as one SWP00 element; multi-element original CS1x voice expansion and voice-priority/stealing are still open.


XG Multi Part Velocity Sensitivity Depth/Offset is now applied before AWM2 velocity-zone lookup. Received MIDI velocity is first checked against the Part's Velocity Limit, then transformed by the XG curve (64/64 is transparent) and the transformed value selects the AWM2 velocity layer. Both received and applied velocity are available in layer diagnostics. This does not yet prove amplitude scaling for a single broad velocity zone; the CS1x AEG/level-to-SWP00 mapping remains an open sound-fidelity task.


The latest validated Multi core includes per-Part Hold1 and Sostenuto capture, aggregate Element Reserve enforcement, and the XG Velocity Sensitivity curve before AWM2 velocity-zone selection. The current project status deliberately distinguishes parameter state from native SWP00 conversion: the dispatcher accepts only DumpVerified 128-entry XG-to-SWP00 mixer calibration curves and can apply/refresh them, but no verified CS1x curves are bundled, so no fabricated Volume/Pan/Send transfer is applied. Global XG EFFECT1 Reverb/Chorus/Variation SysEx state is parsed, but MEG coefficient programming remains open.


Multi Mode also handles the CS1x-specific Reset All Controllers (CC121) channel message. It resets live pitch bend, aftertouch, modulation, expression, Hold1, Sostenuto, Soft Pedal and Portamento Switch/source-key state, and updates active SWP00 pitch/held voices. Per the CS1x Multi Mode table, Foot Controller, Portamento Time, Volume, Pan, effect depths, Bank/Program and tuning sensitivities remain unchanged. CC121 is timestamped through the Multi MIDI block renderer and requires data value 0.


The global XG EFFECT1 address family (02 01 xx) is now represented by a raw-preserving state object. The CS1x parser validates the documented Reverb, Chorus and Variation parameter ranges, two-byte type/Variation fields, send/return/pan/routing controls and reserved address gaps. XG System On restores only published defaults; algorithm-dependent parameter defaults remain explicitly unknown. This is control-state support, not yet MEG DSP programming: exact effect parameter-to-SWP00/MEG coefficient mapping and audible effect routing still require firmware/register evidence.


## Multi Part mixer calibration boundary

The XG Part mixer register path is implemented through Swp00MultiPartMixerCalibration, with separate 128-value tables for Volume/GLO, Pan, Dry, Chorus, Reverb and Variation. A table must carry DumpVerified evidence and a source note before the dispatcher will apply it. Partial calibration is supported: uncalibrated mixer bytes retain the source AWM2 voice-control profile. CC7/CC10 can update active voices when the corresponding curves are supplied; explicit refresh applies SysEx send edits. The repository currently contains no authentic CS1x XG-to-SWP00 mixer curves; synthetic arrays exist only in tests, so no guessed transfer law is enabled by default.

Recent regression coverage verifies that sample-frame CC7/CC10 update active calibrated GLO/PAN registers at their event offsets, and that a Volume-only calibration leaves the other five mixer bytes untouched.


Global XG EFFECT1 now supports both Parameter Change and Bulk Dump. Bulk Dump is accepted only for the six Data List blocks at 02 01 00/0E, 10/06, 20/0F, 30/06, 40/21 and 70/06, with exact byte counts, 7-bit data and Yamaha checksum validation. Reverb/Chorus/Variation type pairs are decoded using the CS1x Effect Type List, including explicitly documented No Effect and THRU selections. This remains parameter/state handling; MEG coefficient programming and audible algorithm routing are still open.


## XG Effect1 / native SWP00 MEG boundary

The project now has an exact-state calibration path from global XG Effect1 to the native SWP00 MEG register image. A profile stores the raw 64 offset words, 192 constant words and MEG control byte, keyed by the complete Effect1 raw parameter bytes and presence map. Only DumpVerified provenance is accepted; a changed or partially different Effect1 state will not reuse an old image. `Swp00VoiceDispatcher::applyMultiPartSystemEffect1()` is the host entry point. The SWP00 source exposes four native MEG datapath groups selected by control bits 7:6, but these are not equivalent to the many CS1x XG Effect1 algorithms. No authentic CS1x MEG calibration image is installed yet; synthetic fixtures test byte loading only.


XG Drum Setup now has a separate two-setup state and note router. Each setup retains per-note 16-byte overrides for MIDI notes 0D..5B; Parameter Change, exact 16-byte per-note Bulk Dump, scoped setup reset and XG All Parameter Reset are supported. Drum1 and Drum2 Part modes select Setup 1 and Setup 2 respectively. The separate drum router applies channel and Receive Note Message checks, Part velocity limits/sensitivity, and explicit per-note Receive Note On/Off overrides. Unknown drum-kit defaults remain absent rather than being treated as disabled. Drum Thru remains distinct from internal Drum1/Drum2 routing. Actual kit/program sample-map lookup, drum voice allocation and native SWP00 playback are not yet implemented; drum requests are not sent through the melodic AWM2 resolver.


## XG Drum1/Drum2 playback

Multi Part Drum1/Drum2 Parts route per-note Drum Setup records through a dedicated AWM2 Drum Setup resolver and the shared SWP00 allocator. The incoming CS1x note-addressed Drum NRPN family (MSB 14..1F) now updates matching Setup/note records for Filter Cutoff/Resonance, EG Attack/Decay, Pitch Coarse/Fine, Level, Pan and Reverb/Chorus/Variation sends; NRPN 17 writes both EG Decay1 and EG Decay2 bytes. Per-key Pitch Coarse/Fine is also preserved when active SWP00 voices are retuned by Bend/RPN/Drum NRPN. For active Drum voices, Level/Pan/Reverb/Chorus/Variation NRPNs also refresh the matching SWP00 mixer registers when corresponding DumpVerified calibration curves are installed; per-key values take precedence over Part values, and absent per-key values fall back to Part state. Dry remains the Part value because Drum Setup has no per-key Dry field. The calibration path is intentionally inert without trusted curves. Note On applies explicitly-present Pitch, Level, Pan and effect-send overrides; per-key filter/EG values are stored but still need verified SWP00 control-register conversion. With Receive Note Off disabled the one-shot keeps sounding naturally and retains its SWP00/Element Reserve ownership until its envelope ends. Drum and melodic Parts on one channel/key share a held-note group, so one Note Off services both. Drum notes are limited to 0D..5B; absent note records do not create fabricated factory defaults. Factory kit mappings, Alternate Group choke and Key Assign arbitration remain open and require verified ROM/capture data.


CS1x Multi MIDI Control Change now also handles Effect1 Depth controls: CC91 updates the Part Reverb Send (Data List offset 13), CC93 updates Chorus Send (offset 12), and CC94 updates Variation Send (offset 14) only while the global Variation connection is System effect. CC91/93/94 are gated by the general Part Rcv Control Change switch and refresh active voices only through installed DumpVerified mixer curves; no guessed mixer transfer is used. The CS1x Data List assigns Foot Controller to CC16 (not generic MIDI CC4), and the Multi parser now follows that device-specific assignment.


The sample-accurate XG Multi MIDI block path now handles CS1x Channel Mode CC123 (All Notes Off), CC124 (Omni Mode Off) and CC125 (Omni Mode On) as the same per-channel note-release operation. These messages bypass the ordinary Part Rcv Control Change switch and preserve the documented Hold 1/Sostenuto behavior through the normal Multi release path. CC120 All Sound Off and CC126/127 Mono/Poly remain separate operations; they are not aliased to All Notes Off.


CS1x Multi tracks per-Part RPN/NRPN selection (CC101/100 and CC99/98) with the dedicated Rcv RPN/Rcv NRPN switches. RPN 00/00 Pitch Bend Sensitivity (0..24 semitones), RPN 00/01 14-bit Fine Tune and RPN 00/02 Coarse Tune (-24..+24 semitones) all feed the SWP00 pitch ratio. The Fine Tune value retains its 14-bit 100/8192-cent resolution; Data Entry and Increment/Decrement update already-held voices without retriggering. The documented CS1x NRPN MSB 01 entries for Vibrato Rate/Depth/Delay, Filter Cutoff/Resonance and EG Attack/Decay/Release write their matching Multi Part Data List offsets; native SWP00 voice-register conversion for those timbre controls remains open.


The XG Multi sample-accurate MIDI path now handles CS1x Channel Mode CC120 All Sound Off separately from CC123/124/125. CC120 immediately terminates the active SWP00 envelope for every Multi voice owned by the input channel; it does not synthesize Note Off, enter the Release ramp, clear the held MIDI key-group, or reset Hold1/Sostenuto/Sustain controller state. The released SWP00 channel becomes reusable immediately, and stale leases are detached before reuse so a later Note Off for the old key cannot affect a new voice. CC123/124/125 remain release-based. CC126/127 Mono/Poly mode switching is still separate and not yet implemented.


The XG Multi sample-accurate MIDI block renderer now handles CS1x Channel Mode CC126 Mono and CC127 Poly. Both first perform the same immediate SWP00 silence operation as CC120, preserving the host's held-key groups; valid Mono data 0..16 sets matching Part Mono/Poly Data List offset 05 to 00, and Poly data 00 sets it to 01. Invalid data is rejected without silencing voices or changing mode. The mode byte is now tracked per Part; the monophonic one-voice/priority allocator and exact held-note fallback behavior remain open and are not claimed as implemented.


The XG Multi SWP00 allocator now honors the Part Mono/Poly parameter (offset 05): Poly Parts continue allocating independent SWP00 channels, while a Mono Part reuses one active channel for successive keys. Each held Mono key retains its prepared AWM2/SWP00 playback plan; releasing the current top key restores the most recent still-held key on the same channel (last-note priority). Releasing a superseded lower key removes it from the fallback stack without stopping the current note. Channel Sustain and per-Part Hold1 defer fallback until the hold is actually lifted. Switching a sounding Part from Poly to Mono collapses existing Part voices to the most recent key and silences the others after the replacement note is successfully prepared. Fallback snapshots track live pitch/RPN tuning, Hold1 state and calibrated mixer values. This is a Mono voice allocator/priority implementation; it does not claim portamento glide, which remains a separate pitch-ramp task.


XG Multi Part Same Note Key On Assign (Data List offset 06) now affects real allocation. In Poly mode, Single assignment (00) reuses one SWP00 channel for repeated Note Ons of the same Part/key while leaving other pitches polyphonic; Multi assignment (01) allocates independent channels for duplicate keys. Held key groups retain priority playback snapshots so repeated Note Offs consume the correct key-down count without cutting off the current Single-assigned voice. Mono remains a separate all-pitches single-channel/last-note-priority mode. CC120 All Sound Off also invalidates suspended priority snapshots for the affected MIDI channel, preventing a lower held Mono key from restarting after immediate silence; the MIDI key groups remain until their matching Note Offs.


## Multi Part Portamento

The XG Multi Part dispatcher supports frame-based Portamento for melodic Part voices when a 128-entry `Swp00PortamentoCalibration` curve with `DumpVerified` provenance is installed. CC65 enables the Part switch, CC5 selects the calibrated duration, and CC84 can identify the source key. The new voice starts at the still-active source voice's current pitch and moves toward the destination pitch using logarithmic SWP00 pitch interpolation. The MIDI block renderer advances this glide sample-frame accurately while leaving ordinary block rendering unchanged.

Switching Portamento Off with CC65 cancels a running glide at its current pitch. CC121 cancels it and restores the voice to its canonical base pitch. Pitch Bend / Aftertouch / RPN changes retarget the glide without resetting its elapsed-frame position. If no verified calibration table is installed, the controller state is retained but voices start at their destination pitch immediately. No guessed time curve is included for production; synthetic curves are test fixtures only.


The sample-frame MIDI path dispatches CC65 through `Swp00VoiceDispatcher` so switching Portamento Off cancels the active per-voice ramp at the event's sample offset; CC121 cancels it and restores base pitch. Regression tests cover both events inside a rendered MIDI block.

## Performance Portamento

Multi Mode has an evidence-gated frame-based Portamento path. Native Performance Mode Portamento remains a separate open mapping task: the Owner's Manual says the switch is per Layer and Time is common, while the native SysEx parser currently sees only one Common Switch/Time pair and no documented per-Layer switch in the 41-byte Layer block. See `docs/CS1X_PERFORMANCE_PORTAMENTO_GAP.md`. It is not enabled by copying Multi Part parameter offsets.
## Performance Portamento research

Performance Mode Portamento still has a Yamaha documentation mismatch: the Owner's Manual says Switch is per Layer and Time is common, while the native Data List only exposes Common Switch/Time bytes `0x57/0x58` and has no named switch in the 41-byte Layer payload. The Data List separately gives CC65 a Performance-mode Reset All Controllers value of ON. We do not infer an undocumented Layer byte; use the capture/diff procedure in `docs/CS1X_PERFORMANCE_PORTAMENTO_CAPTURE.md`.

## New Yamaha MAME references (MDK.CAB)

MDK.CAB's MAME 0.289 catalogue exposed additional useful Yamaha comparison machines: MU10 (H8/3002 + SWP00), MU50 (H8/3003 + SWP00) and QS300 (two H8/3002 at 16 MHz + SWP00). The QS300 source confirms SCI0 external MIDI routing and uses the same MU50 2×2-MiB SWP00 ROM pair. MU50's MAME BIOS versions v1.02/v1.04/v1.05 are **not** CS1x OS versions. Full ROM hashes, host maps and non-transfer limits are recorded in [docs/MDK_CAB_MAME_YAMAHA_ROM_INDEX.md](docs/MDK_CAB_MAME_YAMAHA_ROM_INDEX.md).

## Wave ROM placeholder diagnostics

Both the Python Wave ROM auditor and the C++ `Cs1xWaveRomSet::audit()` flag wholly uniform images such as 512-KiB all-FF Wave ROM 2 placeholders. This is a warning only, not a dump-authenticity test. The exact IC21 MSM534021B logical organization is 524,288×8 at 5 V per its indexed datasheet record; a related OKI part's package/pinout is not transferred to IC21.