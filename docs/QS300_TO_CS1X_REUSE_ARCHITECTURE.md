# How QS300 data and architecture will be reused in the CS1x project

## Executive decision

Use QS300 as a **reference implementation and data source for the shared SWP00/AWM2 layer**, not as the CS1x machine model. Reuse the hardware-independent pieces; isolate every QS300 host/voice/effect assumption behind an explicit QS300 profile. Keep the CS1x host CPU, Performance model, voice selection and board memory map separate.

This lets the project make real progress on voice/sample resolution and SWP00 register programming without waiting for a physical IC15/IC21 dump. It does not claim that QS300 firmware is the CS1x firmware.

## The architecture to build

```text
                    MODEL-SPECIFIC HOST SIDE
       ┌───────────────────────┐   ┌────────────────────────┐
       │ QS300 reference host  │   │ CS1x target host       │
       │ 2 × H8/3002           │   │ H8/3002 + MKS2         │
       │ QS300 voice SysEx     │   │ CS1x Performance/Multi │
       │ QS300 bus + mailbox   │   │ CS1x bus/Performance   │
       └───────────┬───────────┘   └───────────┬────────────┘
                   │                           │
                   └──────────────┬────────────┘
                                  ▼
                     NEUTRAL AWM2 REPRESENTATION
                 Voice → Element → Wave Number/ID
                      → key/velocity zone
                       → sample descriptor
                                  │
                                  ▼
                       COMMON SWP00 ENGINE
               sample stream / pitch / AEG / FEG / LFO
                      32 channels / Key On / release
                       MEG effects / stereo output
                                  │
                                  ▼
                      MODEL-SPECIFIC WAVE BUS
             QS300 4-MiB image / CS1x IC20 + IC21 map
```

The neutral AWM2 representation is the key boundary. A host model selects elements and calculates control values; the common SWP00 engine receives already-resolved sample addresses, pitch, envelope/filter/mixer values and Key On/Off commands.

## What QS300 gives us now

### 1. A real Wave Number directory, confirmed against MU50

QS300 SubCPU image `xq056e0.ic09` contains:
- descriptor array at normalized offset `0x3F748`;
- Wave Number pointer table at `0x43E98`;
- 1,141 sample descriptors of 16 bytes;
- 246 Wave Number groups and 247 pointers including the terminal value.

The QS300 H8 lookup routine at `0x005C82` calculates the 14-bit Wave Number from an element's two bytes, looks up its descriptor group and walks the descriptor key ranges. Those QS300 arrays compare byte-for-byte with the MU50 v1.05 descriptor and Wave ID tables at different offsets. This is now a confirmed numeric Wave Number ↔ Wave ID directory match for these two firmware images.

QS300 and MU50 also use the same 4-MiB Wave ROM bytes. This gives a reliable route for building a reference AWM2 sample directory and testing SWP00 sample reads.

### 2. Voice format and element-selection fixtures

The supplied `qs300Voices.zip` contains 1,088 valid QS300 SysEx voice records. The format has:
- 61-byte Voice Common block;
- four 80-byte element blocks;
- element enable bits;
- per-element Wave Number;
- key/velocity splits;
- Note Shift and Detune;
- filter, pitch and amplitude-envelope parameter bytes.

The first parser milestone is a separate QS300 voice importer. It will produce a model-neutral voice object; it will not reinterpret a QS300 voice dump as a CS1x Performance dump.

### 3. Host-to-SWP00 programming patterns

The QS300 SubCPU ROM provides direct code examples for:
- 32-channel initialization;
- two-byte per-channel register addressing;
- byte and high/low word writes;
- four global Key On mask registers, each covering eight channels;
- separate AWM2 voice control and MEG DSP register windows.

The QS300 host register window is `0x200000–0x2007FF` in the QS300 SubCPU address space. The CS1x candidate window is `0x400000–0x4007FF` in the CS1x main CPU address space. Share the register-level SWP00 adapter, but do not copy the CPU address map or the QS300 dual-CPU mailbox.

### 4. MEG/effect initialization patterns

QS300 firmware has an MEG profile dispatcher and ROM tables of offset/constant register indices. The 16-bit coefficient values are loaded/calculated from QS300 runtime RAM. This tells us how the host initializes the effect DSP and gives us anchors to trace; it does not provide ready-to-use CS1x effect values.

## What gets reused directly in code

| Existing or new component | Reuse decision |
|---|---|
| `Swp00` DSP/rompler implementation | Common engine. Do not fork by host model. |
| SWP00 register names and channel layout | Common device-level definitions. |
| 32-channel allocator / Key On and release helper | Common SWP00 mechanism; allocation policy may be model-specific. |
| `Awm2SampleMap` footprint validation | Reuse after converting source descriptors to the neutral format. |
| PCM16/PCM12/PCM8/DPCM readers | Common SWP00 sample decoders. |
| Pitch word encoder/decoder | Common SWP00 math; root pitch still comes from model-specific descriptors/calibration. |
| QS300 H8/SubCPU address map and mailbox | QS300 test harness only. Never install into CS1x. |
| QS300 Voice SysEx decoder | Separate QS300 importer and regression fixtures. |
| QS300→MU50 directory tables | Reuse the shared descriptor schema and numeric selector directory. |
| QS300 AEG/FEG/LFO/pitch/mixer conversions | Keep in a QS300 profile until each routine/value is traced and tested. |
| QS300 MEG coefficient profiles | Research-only until runtime RAM coefficient assembly is understood. |
| CS1x Performance/SysEx/parser/host wrapper | Remains CS1x-specific. |

## Runtime data pipeline

The first end-to-end QS300 reference runtime should be built in this order:

1. **Load and verify ROMs.** Verify `xq056e0.ic09` by size/CRC/SHA-1 and normalize word order; verify the ordered 4-MiB Wave ROM pair separately.
2. **Extract the AWM2 directory.** Read all 246 Wave Number groups and the 1,141 × 16-byte descriptor records. Cross-check their hashes against MU50 v1.05.
3. **Parse voice dumps.** Decode Common and four element blocks. Retain raw element bytes and source address; validate checksum before accepting a record.
4. **Resolve zones.** For each enabled element, resolve its Wave Number to descriptor records; walk descriptors by key range; intersect descriptor key range with the element key range; preserve the element velocity range.
5. **Build sample records.** Decode address, attack, loop, format, root, fine tuning and exact SWP00 read footprint using the existing sample-map validator. Keep the ROM bus window as an explicit profile value.
6. **Translate voice controls.** Trace QS300 code for pitch, filter, LFO, AEG, level, pan and effect sends. Keep raw fields and generated values side by side. Do not copy MU50 conversion formulas into a QS300 profile without comparison.
7. **Render through the existing SWP00 core.** Send resolved stream registers, voice-control registers and Key On/Off commands. Capture logs for chosen QS300 reference voices.
8. **Only then create a CS1x adapter.** Keep CS1x PRE/XG bank selectors and Performance layers as input. Replace the QS300-specific voice-selection step with CS1x-specific voice/Performance resolution; use the neutral sample directory only after the CS1x relation is independently confirmed.

## First proof voices

Start with a compact named set rather than all 1,088 patches:
- Grand, Wave Number 37 (`0x25`), 14 sample descriptors, indices 179–192;
- Saw, Wave Number 95 (`0x5F`);
- Square, Wave Number 94 (`0x5E`);
- Aah, Wave Number 53 (`0x35`).

These span different waveform groups and provide a good first regression suite. After the sample mapping passes, expand to the community voice set and 128-slot banks.

## Fidelity and evidence rules

- QS300/MU50 Wave ROM identity is proven for the supplied pair.
- QS300/MU50 descriptor and pointer arrays are proven byte-identical at their model-specific ROM offsets.
- The QS300 Wave Number lookup behavior is supported by H8/3002 disassembly at `0x005C82`.
- QS300 voice SysEx records are valid source examples, but the 1,088-voice workbook is community-collected, not a complete Yamaha factory bank.
- QS300's CPU topology, host map, voice parameter conversion and effect state are not automatically CS1x behavior.
- CS1x IC21 remains missing; the CS1x IC20 reference is not a physical CS1x dump; the exact CS1x CE/OE/address wiring is not yet promoted to production.
- CS1x factory PRE AWM2 mapping still needs CS1x-specific evidence. The QS300 directory is a powerful candidate, not permission to label QS300 voice data as CS1x factory sounds.

## Immediate implementation commits

1. Keep the QS300 directory extractor and regression tests in CI.
2. Add a QS300 Voice SysEx importer for all 1,088 source rows.
3. Add a neutral AWM2 directory/zone representation, then a QS300 reference bundle generator.
4. Trace the QS300 sample-register preparation path through to SWP00 format/address/pitch/loop writes.
5. Feed the resolved sample/voice plans into the same SWP00 engine used by CS1x.
6. Use CS1x captures and board-specific firmware to replace only the model-specific adapter layer.

The design avoids two dead ends: copying the QS300 machine wholesale into CS1x, and continuing to use MU50 as the only source of voice/sample tables. QS300 is now the reference host and voice architecture; CS1x remains the product being built.


## Implementation status — first data bridge now exists

The first two QS300 data adapters are now in the repository:

- `tools/extract_qs300_awm2_tables.py`: validates the QS300 SubCPU ROM, reads the 1,141 descriptors and 247 Wave Number pointers from QS300-specific offsets, and optionally compares both arrays with MU50 v1.05.
- `tools/import_qs300_voice_catalog.py`: reads the QS300 voice workbook and checks every 392-byte SysEx frame, model ID, 381-byte block size and Yamaha checksum. It exports a metadata-only catalog with Common data and active Element selectors/splits.
- `tools/build_qs300_voice_wave_crosswalk.py`: joins every active element to its Wave Number group and intersects element key limits with descriptor key limits. It fails closed on missing Wave Number groups or elements with no descriptor overlap.

The local end-to-end pass over the supplied archives produced:
- 1,088 voice records, 0 invalid;
- 2,213 active elements;
- 164 distinct Wave Numbers;
- 0 elements with missing Wave Number groups;
- 0 elements with no descriptor/key-zone intersection;
- 12,167 element-to-descriptor overlaps.

The workbook's legacy file is .xls. The importer accepts it when `xlrd 2.x` is installed; it also accepts an .xlsx conversion through openpyxl. The tool outputs metadata only; it does not write the ROM or full SysEx frames into the repository.

The three parser/test pairs are included in both the portable Linux and Intel macOS CI jobs. This is now a repeatable data bridge, not just a proposed architecture.


## 9. Sample stream transfer is now traced through the QS300 H8

The direct SubCPU path has progressed beyond the descriptor crosswalk:

- 0x005C82 selects the note-matching 16-byte sample descriptor from the Wave Number group.
- 0x00B8BC converts the descriptor into SWP00 stream staging: attack/pre-loop samples, loop count, format control and 24-bit address.
- Element Address Offset is subtracted from the pre-loop sample count (floored at zero); it is **not** added to the physical sample address.
- 0x0097B6 commits the staging block to the full per-channel SWP00 register set: stream start/format/address/loop, pitch, AEG, filter, LFO and mixer registers.
- 0x00B94A plus 0x00991C prepare pitch. The starting note/root/fine accumulator is visible, while several final correction helpers remain to be decoded.

This aligns directly with the project's neutral C++ APIs:
- `Awm2SampleRecord` ↔ descriptor address/format/pre-loop/loop and encoded read span;
- `encodeSwp00SampleRegisterWrites()` ↔ the eight streaming-register writes from QS300's 0x00B8BC + 0x0097B6 path;
- `Awm2VoiceZone` ↔ element key/velocity range, note shift/detune, selected sample and model-tagged 16-register control block;
- `Swp00VoiceDispatcher` ↔ channel allocation, Key On and Note Off lifecycle.

A new metadata-only converter, `tools/build_qs300_sample_map.py`, emits the existing 11-column samples.psv format after checking every computed SWP00 read footprint against the actual ordered 4-MiB QS300 Wave ROM pair. It keeps the evidence tag as hypothesis for CS1x use; QS300 firmware evidence does not establish the CS1x board's physical bus mapping. Linux and Intel macOS CI now run its regression tests.

### Immediate next implementation

1. Run the converter on the supplied QS300 ROM/descriptor directory and retain the 1,141-record sample map as an audit artefact.
2. Finish tracing the QS300 voice-control writers behind 0x00B81C and 0x00B19A, prioritising pitch (0x00B94A/0x00991C), AEG, filter and mixer.
3. Add a QS300-specific voice/profile adapter that fills the existing neutral AWM2 types; do not fork the SWP00 DSP or channel dispatcher.
4. Test the compact Grand/Saw/Square/Aah reference set through the shared renderer.
5. Only then wire CS1x PRE/XG voice selectors into that neutral directory, gated on CS1x-specific wave-bus and calibration evidence.


## 10. Experimental RuntimeBundle generator added

The repository now includes `tools/build_qs300_reference_bundle.py`. It packages the validated QS300 data into the existing neutral RuntimeBundle layout, without changing or forking the SWP00 C++ audio core.

The generated package contains:
- the ordered 4-MiB QS300 Wave ROM pair as `wave1.bin`;
- the unmapped 512-KiB all-FF IC21 placeholder, clearly named and not treated as a dump;
- the QS300 descriptor-derived `samples.psv`;
- the 33-column V3 `voices.psv`;
- nine synthetic 128-slot Performance transport banks for the 1,088 supplied community voices;
- a single hypothesis-only Wave ROM bus window, so it can load only through the experimental runtime policy.

One important model-specific detail is now implemented in the generator: each voice element's Address Offset is subtracted from the descriptor's pre-loop sample count, as QS300 routine 0x00B8BC does. The physical sample byte address is not changed. Because the same Wave Number descriptor can be used with different Address Offset values, the generator creates distinct sample records keyed by descriptor + Address Offset.

The 64 unused slots in the ninth bank are generated as muted transport entries; they do not claim a missing voice map. The voice importer and sample-map tools remain metadata-only and keep original ROM/SysEx payloads out of Git.

The generator's regression tests cover:
- seven-packet / 317-byte Performance transport records;
- bank LSB and Program Change selectors;
- muted empty slots;
- 33-field V3 voice rows;
- Address Offset changing pre-loop count but not loop anchor;
- fail-closed behavior when a Wave Number group or a descriptor/key zone is missing.

Run:

```sh
python3 tools/build_qs300_awm2_tables.py /path/to/qs300.zip \
  --json-out qs300-awm2-directory.json
python3 tools/import_qs300_voice_catalog.py /path/to/qs300Voices.zip \
  --json-out qs300-voices.json
python3 tools/build_qs300_reference_bundle.py \
  qs300-voices.json qs300-awm2-directory.json /path/to/qs300.zip \
  --output ./QS300-Reference-Runtime
```

The builder and regression test are now included in both Linux and Intel macOS core workflows. CI is still queued on the latest branch revision, so do not treat the current source changes as CI-passed until the corresponding run completes.

This is an experimental reference bundle. Its common 16-register profile, 0x0800 root-pitch baseline, release-speed values and logical Wave ROM bus placement remain hypotheses; it is not a certified QS300 runtime or a CS1x factory bank.
