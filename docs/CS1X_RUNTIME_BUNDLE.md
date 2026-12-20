# CS1x runtime bundle format

Cs1xRuntimeSession loads a user-supplied, explicitly mapped set of CS1x assets into the portable SWP00 core. No binary ROM, default bus window, sample address, AWM2 zone, root-pitch word, SWP00 voice-register profile or release curve is generated or shipped by the repository.

The loader is deliberately evidence-gated. A normal runtime load rejects hypothesis entries; only the isolated unit test opts into them. The loader validates the complete package into temporary objects before installing the 16 MiB SWP00 logical bus image into the live core.

## Directory layout

A runtime bundle is a directory containing:

    CS1x-runtime/
      runtime.ini
      wave1.bin
      # wave2.bin is optional when IC21 is explicitly NO_DUMP
      performance.syx
      wave_windows.psv
      samples.psv
      voices.psv

wave1.bin and wave2.bin are independent physical images. Wave ROM 1 is required (4,194,304 bytes, XR709A00). Wave ROM 2 is optional only when runtime.ini explicitly says NO_DUMP; if a real IC21 image is supplied, it must be exactly 524,288 bytes (XS291A00) and must have its own CRC32. The loader never concatenates the physical images. It compares every supplied CRC32 with the loaded bytes. Copy the values printed by `tools/rom_audit.py` into `runtime.ini`. These fingerprints bind the bundle to the audited files and catch accidental swaps/corruption; CRC32 is not a cryptographic authenticity proof and does not establish physical CS1x provenance.

## runtime.ini

    format=CS1X_RUNTIME_BUNDLE_V3
    wave_rom_1=wave1.bin
    wave_rom_1_crc32=0x<CRC32 from rom_audit.py>
    wave_rom_2=wave2.bin
    wave_rom_2_crc32=0x<CRC32 from rom_audit.py>
    performance=performance.syx
    wave_windows=wave_windows.psv
    samples=samples.psv
    voices=voices.psv
    release_by_layer=0x35,0x35,0x35,0x35
    release_by_part=0x35,0x35,0x35,0x35,0x35,0x35,0x35,0x35,0x35,0x35,0x35,0x35,0x35,0x35,0x35,0x35

The two release arrays are mandatory caller-supplied data, not recommended defaults. Replace the example values only with values recovered from a verified firmware trace, register capture or independently calibrated profile. All file paths must be relative to the bundle directory; absolute paths, .. components and symlinks resolving outside the directory are rejected.

performance.syx must contain exactly one complete, checksum-valid CS1x Performance: seven correctly addressed packets accepted by the existing SysEx parser and Performance decoder. It is the initial Performance state for the session.

## wave_windows.psv

UTF-8 text, one record per line; comments start with #. Exactly six pipe-separated fields:

    chip|busBase|chipOffset|length|evidence|sourceNote

- chip: wave1 or wave2.
- busBase: base address on the SWP00 24-bit bus (decimal or 0x hexadecimal).
- chipOffset: physical offset within the selected mask ROM.
- length: byte length.
- evidence: schematic_verified, dump_verified or hypothesis.
- sourceNote: non-empty provenance note; it cannot contain the pipe delimiter.

The map rejects overlapping windows, windows outside either physical chip, and windows outside the 24-bit bus. The loader does not assume that Wave ROM 2 follows Wave ROM 1 at any particular address. A linear window can represent only a linear wiring region; do not use it if the board swaps or aliases address lines without first extending the map model.

## samples.psv

Exactly eleven pipe-separated fields:

    id|name|dataAddress|encodedByteLength|loopAnchorAddress|preLoopSamples|loopSamples|format|formatControl|evidence|sourceNote

Formats are pcm16, pcm12, pcm8 or compressed8. The complete encoded span, including interpolation guard data, must be covered by an evidence-eligible bus map. The record's format-control high bits must agree with the selected format; the lower control bits are retained verbatim. Sample IDs must be unique and non-empty.

## voices.psv

V2 uses exactly 32 pipe-separated fields. V3 adds a final mandatory `elementIndex` field (33 fields total), numbered 0–3. V2 records remain backward-compatible and imply element index 0.

The field order is:

    id|bankMsb|bankLsb|programNumber|keyLow|keyHigh|velocityLow|velocityHigh|rootKey|fineTuneCents|rootPitchWord|sampleId|evidence|sourceNote|controlEvidence|controlSource|r0|r1|r2|r3|r4|r5|r6|r7|r8|r9|r10|r11|r12|r13|r14|r15[|elementIndex in V3]

- Program number uses the CS1x Data List 1-based convention (1–128).
- rootPitchWord must be the calibrated SWP00 pitch word for rootKey; MIDI note 60 or a generic unity value is not a substitute for a recovered record.
- sampleId must identify a sample record in samples.psv.
- In V3, elementIndex is the zero-based AWM2 element number (0..3). Multiple records may overlap in key/velocity only when elementIndex differs; same-element overlaps remain invalid. The dispatcher allocates one SWP00 channel per matching element and groups them under one MIDI Note On/Off.
- r0..r15 are the raw 8-bit SWP00 channel control bytes for registers 0x20..0x2F, not the CS1x Performance envelope bytes. They must come from a measured or otherwise verified control profile. The loader rejects the release-trigger bit in the normal Decay Speed register.
- controlEvidence and controlSource independently identify the evidence for the 16-register profile.

The selected Performance must have at least one voice zone for every unmuted layer's bank/program selector. Key and velocity splits are represented by multiple non-overlapping records for the same selector.

## Evidence policy and activation

Cs1xRuntimeSession::loadBundleDirectory(path, false, &error) is the strict verified policy: all bus windows, sample records, voice zones and control profiles must be schematic_verified or dump_verified. The explicit true policy is reserved for clearly labelled experimental/reference audition. The Standalone exposes this only through **File → Load Experimental Reference Runtime Bundle…**. The AU intentionally accepts an explicitly installed reference bundle from its standard RuntimeBundle directory by calling `loadBundleDirectory(..., true, ...)`; it marks its factory-preset names **HYPOTHESIS / CROSS-MODEL**. Do not describe or use that mode as a verified CS1x runtime.

The load sequence is:

1. Verify the bundle directory and every referenced path.
2. Check both physical ROM file sizes from filesystem metadata before allocating or reading the full images; then load the ROMs and compare each loaded image's CRC32 with the required runtime.ini fingerprint.
3. Parse one checksum-valid seven-packet Performance SysEx and decode its layer selectors.
4. Parse and validate non-overlapping, evidence-tagged physical-to-SWP00 bus windows.
5. Validate all AWM2 sample spans against those bus windows.
6. Validate every voice zone, sample reference, root-pitch word and raw 16-register profile.
7. Confirm that each active Performance layer has at least one matching voice selector.
8. Parse all four Performance and sixteen Multi release-speed bytes; no defaults are supplied.
9. Materialize the verified 16 MiB SWP00 logical address space, install it, attach the dispatcher and prepare bounded held-note capacity before audio starts.

The native AU and Standalone wrappers use the same `Cs1xRuntimeSession` renderer. The Standalone's **Load Verified Runtime Bundle…** path calls the strict policy (`allowHypothesis=false`), while its separately labelled experimental reference menu explicitly opts into `allowHypothesis=true`. The AU loads the bundle from its standard location during `Initialize()` with the experimental policy enabled so a user-installed cross-model reference package can be auditioned; its factory-preset labels include **HYPOTHESIS / CROSS-MODEL**. With no valid bundle, both hosts retain the clearly labelled Audition Tone fallback. This integration proves the host-to-core route, not factory sound fidelity: no verified physical CS1x ROM dump, production bus map, complete CS1x AWM2 catalogue or measured CS1x voice calibration is included.

## Real Wave ROM1 dry audition reference bundle

The checked-in generator `tools/build_mu50_xg_bank0_reference_bundle.py` now defaults to **DSP Preview Off**. This makes the first audition test the actual SWP00 sample-stream path rather than the post-SWP00 Hall/Chorus preview. DSP Preview can be requested explicitly with `--dsp-preview hall_chorus --dsp-preview-mix 28`.

The supplied dry reference package contains:
- 4,194,304 bytes of real MU50 Wave ROM1 data, ordered as `xq057c0.ic18 + xq058c0.ic19`, CRC32 `4261C0BC`, SHA-1 `5286b933976f9e3a9ca82523b8d591b616cf9479`;
- 128 XG Normal Bank 0 program slots;
- 598 referenced sample descriptors and 972 key/velocity zones;
- a complete `performance.syx`, `samples.psv`, `voices.psv` and hypothesis-only Wave1 bus window;
- a generated macOS `.command` installer that backs up an existing standard RuntimeBundle before installing this reference.

All 598 sample spans have been checked against the actual 4-MiB ROM image, and every voice-zone sample ID resolves to a sample record. This is structural validation of the ROM/sample map, not a claim that the CS1x pin-level bus placement, root-pitch calibration or 16 channel-control bytes have been measured.

The MU50 Wave ROM pair is a high-confidence content reference for the CS1x XR709A00 Wave ROM1 part candidate. It is **not** a physical readback from CS1x IC20. Wave ROM2 is now represented explicitly as `NO_DUMP`: no all-`0xFF` placeholder file is emitted or treated as a real chip. Standalone loads this only through **File → Load Experimental Reference Runtime Bundle…**; the AU may load it from the standard Application Support directory after intentional installation. Keep this folder separate from any future verified CS1x RuntimeBundle.

## What can be auditioned today

- **MU50 XG Normal Bank 0 reference:** the experimental builder can export 128 MU50 Bank 0 programs using the real 4-MiB MU50 Wave ROM1 pair and MU50 v1.05 firmware descriptors. The generated Performance bank is a transport harness, not a CS1x factory Performance bank. Bus placement and provisional SWP00 controls remain hypothesis-only. IC21 is marked `NO_DUMP` until a genuine 512-KiB readback is captured.
- **Saved Grand Piano reference package:** `MU50-Wave1-Reference-Bundle-loadfix.zip` contains one playable MU50 Grand Piano reference voice with 14 note zones/descriptors. It is not 128 original CS1x factory presets.
- **CS1x factory Performance bank:** the 128 parameter records and their PRE selectors can be listed and selected as data, but they cannot render authentic factory voices until the CS1x-specific AWM2 element/sample maps and verified SWP00 controls are supplied. Presets without a voice map are labelled **AWM2 MAP MISSING** and do not invent audio.

These are three different states and must remain visibly distinct in the AU/Standalone UI and documentation.

## Current hardware limitation

The CS1x service manual establishes the SWP00's MA0–MA23 / MD0–MD7 pin widths and lists two physical waveform ROMs plus external decode logic. It does not yet establish the complete chip-select/address wiring in a form suitable for a production wave_windows.psv. The repository therefore contains no ready-made runtime bundle and no built-in Wave ROM bus profile.


## How the native hosts locate a bundle

Both native hosts consult the same location during initialization:

1. If the environment variable CS1X_RUNTIME_BUNDLE is set, its value is used as the bundle directory.
2. Otherwise, the standard per-user directory is:
   ~/Library/Application Support/Yamaha CS1x/RuntimeBundle

For a verified CS1x package, copy only evidence-verified files into this directory. For experimental MU50 audition, copy the complete MU50 Wave1 reference bundle here deliberately, then restart Logic; the AU will accept its hypothesis-only entries and identify its presets as **HYPOTHESIS / CROSS-MODEL**. Do not mix the experimental reference files with a verified CS1x bundle. When no valid bundle exists, the current development Audition Tone remains available.

The Standalone application also provides **File → Load Verified Runtime Bundle…** (Shift-Command-O). Select the bundle directory directly; do not select individual files. Before replacing a running session it stops CoreAudio and disconnects CoreMIDI, validates the selected directory using the same production policy, and then installs the new session. A rejected bundle leaves the previous session active. The window title distinguishes “Verified Runtime” from “Audition Tone”. The AU continues to use the environment variable or standard Application Support directory because loading is configured when the Audio Unit instance is created.

The current SWP00 renderer is fixed at its native 44.1 kHz sample rate. The AU runtime path currently requires a float32 44.1 kHz stream format; a 48 kHz project requires a future verified rate-conversion stage before runtime activation can be considered production-ready.


## Loading a complete 128-slot Performance bank

The required `performance=` entry may point either to one seven-packet Current/User Performance SysEx file or to a complete checksum-valid 128-slot Performance bank (page `0x70`). When a complete bank is supplied, the runtime decodes all 128 entries during setup and checks each entry against the loaded AWM2 voice catalogue. A slot is selectable only when every unmuted layer has all documented voice elements represented by the runtime's sample/voice maps.

For a bank-enabled Runtime Bundle, MIDI Program Change values 0–127 request bank slots 1–128 respectively. Selection is applied at the next render-block boundary: held notes are released with the configured Performance release speeds, the decoded Performance state and panel baseline are switched, and the same SWP00 ROM/DSP session continues. No file reads or SysEx decoding happen in the audio callback. Program Change is ignored when the active panel audio engine is Multi mode. CC Bank Select remains unsupported until a multi-bank resolver is installed; to use another bank, select its file in `performance=` and restart the AU instance.

Slots whose voice selectors are not present in the loaded runtime bundle remain unavailable. This prevents the Performance selector from pretending that a named preset is playable when its AWM2 sample or control data is missing. The selected slot is the first compatible entry in the bank, preferring slot 1 when it is compatible.


## Loading the complete Performance library directory

The `performance=` entry may also point to a directory inside RuntimeBundle. Put complete checksum-valid 128-slot bank files (`.bank`, `.syx` or `.sx`) in that directory or its subdirectories. The runtime enumerates the files recursively and sorts their relative paths lexicographically; this creates stable zero-based bank indexes for the lifetime of the session. A directory containing no complete bank files is rejected. Individual seven-packet Performance files are not accepted in directory mode.

To use the library archive produced by `tools/export_cs1x_performance_library.py`:

1. Extract `CS1x-Performance-Library-Verified.zip`.
2. Copy its `banks/` folder into `~/Library/Application Support/Yamaha CS1x/RuntimeBundle/`.
3. In `runtime.ini`, set `performance=banks` instead of `performance=performance.syx`.
4. Restart the AU instance so the bank folder is validated and indexed.

The supplied archive has 12 complete banks; with the current exporter file names they sort as bank indexes 0 through 11. In Performance mode, this AU-specific archive navigation extension uses MIDI CC 0 (Bank Select MSB) with value 0..11 to request a bank index. Follow it with MIDI Program Change 0..127 to request slot 1..128. CC 0 values are archive indexes in this directory mode, not a claim about the CS1x factory MIDI Bank Select mapping. If the requested program is not compatible with the loaded AWM2 voice map, that program request is rejected and the currently selected Performance remains active. A bank with no compatible slot cannot be selected.

Both the bank and Program Change requests are applied at the next render-block boundary. The audio thread does not enumerate directories, read SysEx files or allocate memory when changing programs. Existing held notes are released using the configured Performance release speeds before the new layer routing is installed. Bank and slot state belongs to each AU instance independently.

If `performance=` points to one complete bank file rather than a directory, Program Change selects its 128 slots and CC 0 archive navigation is not available. If it points to a single seven-packet Performance file, the session behaves as before and MIDI Program Change does not change the active edit-buffer Performance.


### Bank indexes in the verified library archive

The exporter writes all complete banks flat under `banks/` with a two-digit global prefix. In the supplied December 2026 archive the custom CC0 index map is:

| CC 0 value | Runtime filename | Original bank |
|---:|---|---|
| 0 | `01_CS1x_Extra.syx` | CS1x_Extra |
| 1 | `02_PowerGenerator.syx` | PowerGenerator |
| 2 | `03_LondonCD.syx` | LondonCD |
| 3 | `04_TutorialPFM.syx` | TutorialPFM |
| 4 | `05_EquiDance.syx` | EquiDance |
| 5 | `06_UniversalCollection.syx` | UniversalCollection |
| 6 | `07_AnalogPower.syx` | AnalogPower |
| 7 | `08_Emty_Bank.syx` | Emty_Bank |
| 8 | `09_Extra.bank` | CS1x Editor Extra |
| 9 | `10_Preset.bank` | CS1x Editor Preset |
| 10 | `11_User.bank` | CS1x Editor User |
| 11 | `12_default.bank` | CS1x Editor default |

Each slot number is Program Change value + 1. This table is specific to the exported archive; changing the folder contents changes the lexicographic index assignment, so keep the numeric filename prefixes intact.

## User Performance import

The native AU and Standalone also scan the per-user directory:

    ~/Library/Application Support/Yamaha CS1x/Performances/

Place one checksum-valid User Performance file per .SYX/.SX file in this directory. Each complete seven-packet, page-0x70 SysEx is imported as a separate selectable bank entry while preserving its original slot number and decoded Common, Effect, Control and four Layer parameter blocks. This import does not require editing runtime.ini or copying files into the Runtime Bundle.

A SysEx record whose layer bank/program selectors are absent from voices.psv is still selectable so its Performance parameters can be loaded. The UI and AU preset name explicitly mark it as **AWM2 MAP MISSING**; selecting it does not invent sample addresses, voice zones or sound. It remains silent until a matching, evidence-tagged AWM2 sample/voice map is supplied.


## Optional DSP audition preview

Experimental reference bundles may include these optional `runtime.ini` keys:

```ini
dsp_preview=hall_chorus
dsp_preview_mix=28
dsp_preview_provenance=software_preview_post_swp00_not_native_meg
```

Presets are `off`, `room`, `hall`, `chorus`, and `hall_chorus`; wet mix is an integer from 0 to 60 percent. The exact provenance token is mandatory for any enabled preview. This stage processes the stereo output **after** SWP00 and is clearly separate from native MEG register programming. Bundles without these optional keys preserve the existing dry behavior. See [DSP Preview versus native SWP00 MEG](DSP_PREVIEW_VS_NATIVE_MEG.md).


## IC21 dump route and current evidence

The CS1x IC21 reverse-engineering dossier inventories all MAME SWP00 Wave ROM sets, the QS300 descriptor coverage audit, the PRE12 drum-kit content hypothesis, and the MAME-exposed SWP00 Wave-ROM read port. It documents channel-31 register offsets 0x63F / 0x67E / 0x67F for the 24-bit sample address and value port 0x03. The real access/busy handshake and CS1x host window remain to be verified on hardware.

A Wave1-only bundle is valid when `wave_rom_2=NO_DUMP` and no wave2 bus window is declared. The RuntimeSession reports IC21 as not loaded. If a WaveBusMap declares a wave2 window while IC21 is absent, bundle loading fails instead of reading a fake all-0xFF ROM.

See [CS1x IC21 reverse engineering and dump plan](CS1X_IC21_REVERSE_ENGINEERING_AND_DUMP.md), [PRE12 drum-kit / IC21 hypothesis](CS1X_PRE12_DRUMKIT_IC21_HYPOTHESIS.md), and [Wave2 MSM534021B dossier](CS1X_WAVE2_MSM534021B_DOSSIER.md).


## MAME SWP00 Wave ROM variants

The QS300 reference builder no longer requires the exact QS300 ZIP member names for the waveform region. It accepts MAME-verified content from QS300/EOS B900, MU50, MU10, DB50XG or DB60XG/XR385 ROM-set layouts, plus a raw 4-MiB MAME SWP00 region image. All accepted variants are fingerprint-checked and produce the same canonical 4-MiB `wave1.bin`. See [MAME SWP00 Wave ROM variants](MAME_SWP00_WAVE_ROM_VARIANTS.md).

QS300 remains the source of the 1,141-entry AWM2 directory and 16-byte descriptor format. The alternate model ROM archives are used only as interchangeable sources of the byte-identical sound region; their CPU firmware and host bus maps are not imported into the CS1x runtime.

The QS300 reference bundle now sets Wave ROM2 to `NO_DUMP` and creates no placeholder file. The RuntimeSession already accepts that optional state. Do not substitute an all-`0xFF` file for the missing IC21 dump.
