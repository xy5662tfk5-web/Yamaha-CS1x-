# CS1x development status

Last verified: 2026-12-17

## Active implementation branch

The macOS AUv2 and Standalone implementation is maintained on `feature/cs1x-au-plugin`.

- Source commit checked: `b342180842eaf1c7e703f368d7149f9634691c97` (2026-12-14).
- GitHub Actions run: [macOS Intel Audio Unit](https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/49301055073).
- Result: passed. CMake configured an x86_64 build with macOS deployment target 12.0; core, AUv2, Cocoa editor and Standalone compiled; CTest passed; the standalone process passed its startup smoke test.
- The workflow also passed two-instance AU checks with and without an experimental runtime bundle, and validated the 128-slot factory Performance bank in two AU instances.
- This is a CI build result, not yet a report of a local Logic Pro or Monterey hardware-host session.

Available build artifacts from that successful run:
- [Intel AU component](https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/49301055073/artifacts/16759664636)
- [Intel Standalone app](https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/49301055073/artifacts/16760019404)
- [AU + LD_MegaHook installer](https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/49301055073/artifacts/16760356799)

## What is already implemented

- Portable SWP00 AWM2/MEG renderer port and its core regression tests.
- CS1x Performance, Multi, SysEx and MIDI state parsing/routing.
- Performance library selection and per-instance AU bank/Program Change state.
- Multi-element dispatch, grouped Note Off/Sustain handling and XG Element Reserve enforcement.
- A native AUv2 host/editor and a Standalone host, both sharing `Cs1xRuntimeSession`.
- Runtime bundle validation for separately supplied ROM images, wave windows, sample metadata, voice zones, pitch words and SWP00 channel profiles.
- ROM audit tools and a generic H8/300H disassembler profile prepared for a future 1-MiB CS1x IC15 image.
- The Rust H8 disassembler now has an experimental CS1x startup-register report: it follows reachable code and direct in-ROM calls and reports static absolute references to P8DDR, P8DR and ABWCR, including mode-resolved full addresses and immediate values. It requires a measured Mode 3/4; indirect pointer accesses are explicitly outside scope. The new Rust build/test workflow is queued, so this feature is not yet marked CI-verified.
- A dedicated `tools/audit_cs1x_main_rom.py` checks the exact 1-MiB IC15 size, hashes the untouched image, derives H8 mode from measured IC11 MD0/MD1/MD2 strap levels, reports CS0-CS3 physical package pins, P8DDR reset value/address and CS1-CS3 enable bits, exports the evidence-gated IC15/SRAM/SWP00 CPU map candidate including the 64-KiB SRAM window, and records ABWCR area-width hypotheses. Its expanded 16-test suite passed in [ROM-audit workflow run 49597724145](https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/49597724145), including mode-correct full P8DDR/ABWCR effective-address mapping.

## Latest IC21/Wave ROM research checkpoint (2026-12-17)

- Re-scanned the available user-library CS1x/MU50/QS300 runtime archives for 512-KiB members. Size matches were classified by their actual role: MU50 BIOS alternatives, QS300 SubCPU firmware, or explicitly named Wave2 placeholder/legacy-padding files. No genuine IC21 candidate was found.
- Cross-checked the CS2x service-manual architecture and excluded it as a Wave2 donor: CS2x uses SWP30B and a 64-Mbit WAVE device, not the CS1x SWP00 + IC20/IC21 arrangement.
- The evidence-gated map remains empty; the contiguous 0x000000/0x400000 layout remains hypothesis-only.
- Detailed archive inventory and the next evidence gate are recorded in [CS1x Wave ROM 2 dossier](CS1X_WAVE2_MSM534021B_DOSSIER.md).

## Latest SWP00 Wave1 probe-path work (2026-12-17)

- Added two separately gated CS1x H8/Area-2 host-window profiles in `Swp00HostBus`: 8-bit Area 2 (candidate stride 1) and 16-bit Area 2 upper byte lane (candidate stride 2). The previous `Cs1xMainCpuHypothesis` identifier remains an alias for the stride-1 case for source compatibility.
- The distinction follows the H8/3002 Hardware Manual §6.3.3/Table 6-4: an 8-bit area uses D15–D8 for each byte address; a 16-bit area makes D15–D8 valid on even byte addresses and D7–D0 on odd byte addresses. The CS1x DM sheet places the 8-bit SWP00 host interface on the upper lane and shows HWR/RD. Thus ABW2=1/8-bit Area 2 is the stronger hypothesis; actual straps and running ABWCR are still unmeasured.
- Expanded `cs1x_swp00_host_bus_test` to exercise the full emulated read-port path through both candidate stride profiles: channel-31 address register programming and readback, raw status read without writing the undocumented access latch, Wave1 start/end reads, and the out-of-range transition at 0x400000.
- Added `docs/CS1X_WAVE1_PROBE_GOLDEN_VECTORS.json` with 13 sparse reference bytes from the 4-MiB XR709A00 content candidate (CRC32 4261C0BC; SHA-256 9756a9371d3c057b6fd7e1d6716c5e31fac9515356d056ab1ce651306a53ace9). This is a golden reference for a future physical read probe, not a physical CS1x capture.
- Added `tools/verify_cs1x_wave1_probe_capture.py` and its nine-test suite. It validates SWP00 register offsets, host base/stride calculations, sampled Wave1 bytes and the raw status field. It deliberately never marks hardware authenticity, physical decode, full IC20 or IC21 as verified.
- ROM-audit test workflow passed after adding the verifier in [run 50093441376](https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/50093441376). The C++ host-bus integration test is included in CMake/CTest; its full core CI run is pending at the latest source commit.
- No AU/Standalone sound-engine behavior or GUI was changed by this diagnostic work.

The next physical evidence needed is the IC11 MD2/MD1/MD0 strap level, the ABWCR Area-2 width after firmware initialization (or an equivalent captured bus cycle), and then the sparse Wave1 readback vector. The fillable capture template and bench steps are in [SWP00 physical-probe worksheet](CS1X_SWP00_PHYSICAL_PROBE_WORKSHEET.md) and [capture template](CS1X_SWP00_WAVE1_CAPTURE_TEMPLATE.json). Only after those known Wave1 bytes match should any capture cross from Wave1 into the still-unknown IC21 address range.

## Latest WAVE ROW signal-width reconciliation (2026-12-17)

- The SWP00 LSI pin table confirms the separate waveform-side interface: MA0–MA23 are 24-bit address outputs and MD0–MD7 are eight data inputs. These are not the H8 host D0–D15 bus.
- IC20 MX23C3210MC-12 supports BYTE=LOW (4M×8, D0–D7 active, A−1 plus A0–A20) and BYTE=HIGH (2M×16, D0–D15 active). Byte mode directly matches the SWP00's 8-bit MD width; word mode would require a documented byte-lane route/selection (which half reaches MD0–MD7, and how it is selected); a single connected byte lane is possible but must be proven. The actual IC20 pin-33 BYTE strap remains unknown.
- The DM sheet labels local WAVE ROW nets WA0–WA22 and WD0–WD15. These are deliberately not equated one-to-one with SWP00 MA0–MA23 / MD0–MD7; the differing signal counts are a constraint to resolve, not a complete mapping.
- The BOM identifies IC3 and IC22 as two SC7SU04FEL inverter instances. The IC22 symbol labels terminals 1=NC, 2=IN, 3=VSS, 5=OUT, 6=VDD, with terminal 4 unspecified. IC22's actual input/output nets are not traced, so it is not assigned a BYTE, CE/OE or decoder function.
- IC9/IC12 package pinouts are known but no decoder output has been assigned to either ROM. IC20 CE/OE component pins are known from its datasheet; IC21 CE/OE terminal labels are transcribed from the CS1x schematic symbol; neither board route is fully traced.
- Added [CS1x WAVE ROW signal reconciliation](CS1X_WAVE_ROW_SIGNAL_RECONCILIATION.md) to consolidate these evidence limits. The production WaveBusMap remains empty-by-default; IC21 remains NO_DUMP.
- A duplicate declaration of the IC20 byteModeBoardStrapVerified field was caught by CI and removed in commit 0ccf5907650f6ca5f802e834a39b21772621ea12; a redundant duplicate assertion was also removed. The corrected C++/AU/asset-audit workflows must pass before this checkpoint is called CI-verified.
- These changes affect research metadata and compile-time pinout checks only. They do not change the AU/Standalone interface or production sound rendering.

## CI verification of the WAVE ROW pinout refinement

- C++ Core Build and CTest passed **34/34** in [run 50111568832](https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/50111568832), source commit `526838f700c8fedb81abf116a0998bc14f74c922`. This includes the IC20 width-constraint test and the updated host bus tests.
- The Intel AU workflow passed in [run 50111100823](https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/50111100823), source commit `0ccf5907650f6ca5f802e834a39b21772621ea12`: core/tests/AUv2/Cocoa editor build, two simultaneous AU instance checks, actual factory-bank checks, Standalone smoke launch, and signed-bundle ZIP round-trip all passed.
- Later changes renamed the research flag from a presumed lane-reduction circuit to the more exact unresolved byte-lane-path requirement, and updated documentation only. No runtime audio behavior changed. A fresh CI run is queued for current branch head `366f0b918bcd42f9d8c6cafa974e1c3d8514f954`: [C++ Core](https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/50111739327), [Intel AU](https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/50111739328).

## IC21 package research update (2026-12-17)

- Exact MSM534021B search evidence confirms a 524,288×8 mask ROM on single 5.0-V supply with TTL-compatible I/O, but the retrieved exact-marking record does not provide a verified package drawing.
- OKI MSM534031E has a 32-pin DIP/SOP/TSOP-I data sheet and a 32-pin pin diagram matching the CS1x IC21 schematic symbol's terminal names/numbers. It is a 3.0/3.3-V companion and is not the target part. OKI's 1999 table separately lists the 5-V MSM534001E in a related 32-pin family, but that is also not the target MSM534021B marking.
- The result is a family-level lead only. It does not prove the fitted IC21 package outline, pin-1 orientation, board routing or CE/OE polarity. The runtime remains `NO_DUMP` and the package geometry unresolved.
- Detailed source/terminal comparison: [CS1x IC21 package evidence](CS1X_IC21_PACKAGE_EVIDENCE.md); dossier updated in [Wave ROM 2 dossier](CS1X_WAVE2_MSM534021B_DOSSIER.md).

## Latest WAVE ROW label inventory (2026-12-18)

- The CS1x service manual's DM Circuit Diagram 1/2 (printed p.62 / PDF page 52) shows the WAVE ROW block containing IC20 (32M WAVE1), IC21 (4M WAVE2) and the nearby inverter symbol; the DM parts list identifies IC22 as one of the SC7SU04FEL inverter instances.
- The same schematic extraction exposes local signal-name groups `WA0`–`WA22` (23 address labels) and `WD0`–`WD15` (16 data labels). These names are recorded verbatim in `include/cs1x/cs1x_wave_row_net_labels.hpp` and `docs/CS1X_WAVE_ROW_SIGNAL_RECONCILIATION.md`.
- Added `cs1x_wave_row_net_labels_test` to CMake/CTest. It checks label count/uniqueness and asserts that all board endpoint, IC20 BYTE/CE/OE, IC21 CE/OE, IC22 IN/OUT and decoder-output assignments remain unverified. This prevents local label names from silently becoming an inferred netlist.
- Updated `docs/CS1X_DM_WAVE_ROM_PIN_TRACE_WORKSHEET.md` with a separate WAVE ROW local-label inventory. All destination fields remain blank until a pin-to-net trace is readable or measured.
- Reviewed six donor-board photos from a Reverb XR669 DM listing. One full-board photo shows `XR669`, `A0272`, `DM` and `YAMAHA` silkscreen, but a central metal shield covers much of the logic region. Reverse-side photos do not provide sufficiently clear continuity context for IC18/IC20/IC21/IC22. The Audio Destrukt teardown author states that high-resolution logic-board photos exist, but this pass did not retrieve the original image files. These are acquisition leads, not pin-level evidence.
- No production runtime bus map, ROM data, audio rendering, AU or Standalone code was changed.
- C++/AU CI is now running on the latest net-label inventory commit; do not call this new test CI-passed until the latest runs finish.

## Hardware-friendly diagnostic added (2026-12-18)

- Added the Yamaha service-manual T8 WAVE ROM self-test procedure to `docs/CS1X_SWP00_PHYSICAL_PROBE_WORKSHEET.md`. It is a read-only service test: boot with the `[0]`, `[-]`, `[ENTER]` test-entry sequence, select `08: WAVE ROM`, execute with ENTER, and record `OK` or `NG`.
- The worksheet explicitly distinguishes this from the separate `[7]`, `[8]`, `[9]` initialization sequence and warns not to use the initialization chord.
- An `OK` result is evidence that the instrument's own firmware could read its Wave ROM subsystem, but does not provide a chip-specific dump or separate IC20/IC21 windows. `NG` localizes the problem only to the overall WAVE ROM path, not a specific component.
- No runtime, ROM map, AU or Standalone code changed. This creates a low-risk evidence gate before any board-level probing.
- Source: CS1x Service Manual Test Program entry/T8, printed pp.28–29 / PDF pp.19–20: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=19

## QY700 cross-reference added for the shared Wave1 path (2026-12-18)

- QY700's service manual identifies SWP00 IC30 as TC170C120SF-003 and a single Wave ROM IC32 as MX23C3210MC-12 / Yamaha XR709A00. CS1x uses the same SWP00 marking at IC18 and the same Wave1 ROM component at IC20.
- QY700's SWP00 LSI pin table independently confirms the 24-bit MA0–MA23 waveform address outputs and 8-bit MD0–MD7 waveform data inputs.
- QY700's circuit sheet calls the memory `ROM-32M (8/16)`, but no actual BYTE pin strap is exposed by the retrieved text extraction. This does not prove the BYTE level on either QY700 or CS1x.
- QY700 is a one-Wave-ROM design and does not have the CS1x IC21 Wave2 part. Its DM board is XR922B0 and its H8 host/decoder routing differs. Its CE/OE nets, BYTE wiring, address decode and CPU memory window must not be copied into CS1x.
- Added `include/cs1x/cs1x_wave1_qy700_comparison.hpp`, `tests/cs1x_wave1_qy700_comparison_test.cpp`, and CTest registration. The test records shared component identity and enforces that QY700 cannot authenticate the physical CS1x IC20 dump, supply IC21 data, or enable a production CS1x map.
- Detailed comparison: [CS1x/QY700 Wave1 cross-reference](CS1X_QY700_WAVE1_CROSS_REFERENCE.md). The WAVE ROW reconciliation document now includes this independent comparator.
- No audio engine, GUI, AU or Standalone behavior was changed; only evidence metadata and a test were added. CI on the latest commit is required before the new comparator is marked passed.

## QY700 ROM package negative check (2026-12-18)

- The public QY700 ROM package documented by Analog Polyphonic contains four 512-KiB 27C040 **program** EPROM images only: IC12 sides 1/2 and IC13 sides 1/2. It does not list QY700 IC32 32-Mbit WAVE ROM, so this archive is not a Wave1 or IC21 source.
- Added this exclusion to [QY700 Wave1 cross-reference](CS1X_QY700_WAVE1_CROSS_REFERENCE.md).
- Source: https://analogpolyphonic.com/yamaha-qy700

## PRE12 note map and Wave1 name-candidate tooling (2026-12-18)

- Transcribed the complete official CS1x Data List page 14 `Drums Assign List for PRE12` into `docs/CS1X_PRE12_DRUM_ASSIGNMENTS.json`: 84 rows, MIDI notes 13–96, Capital assignment plus six PRE12 programs (MSB 63 / LSB 12 / Programs 1–6). Every cell preserves `named`, `same_as_capital`, or `no_assignment` according to the Yamaha table and gray-cell legend.
- Added `tools/build_cs1x_pre12_wave1_candidate_matrix.py`. It cross-references exact normalized PRE12 labels against `waveform_labels` in the QS300 community voice catalogue and joins matching Wave Numbers to descriptor key zones in the validated QS300/MU50 common Wave1 crosswalk.
- The tool does not map a label to IC21, does not assign sample addresses, and does not treat a non-match as IC21 evidence. Waveform labels are community workbook annotations, so exact label matches are only Wave1 listening/search candidates, not proof of identical PCM.
- Added six regression tests in `tools/test_build_cs1x_pre12_wave1_candidate_matrix.py`; the uploaded-assets inspection workflow now runs them. Workflow run [50130385377](https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/50130385377) is currently running. The test must pass before this addition is marked CI-verified.
- Expanded [PRE12 drum-kit / IC21 hypothesis](CS1X_PRE12_DRUMKIT_IC21_HYPOTHESIS.md) with the data schema and reproducible command.
- This is metadata/research tooling only. It does not alter the sound engine, WaveBusMap, AU, Standalone or GUI.
- Official source: Yamaha CS1x Data List, printed page 14, `Drums Assign List for PRE12`: https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf#page=14.

## Sound-fidelity blockers — do not conceal these

The project is not yet a complete original-sound CS1x emulator. The AU and Standalone have a clearly labelled Audition Tone fallback unless an eligible runtime bundle is installed. No production factory PRE AWM2 map is populated.

| Data required | CS1x hardware identity | Current evidence |
|---|---|---|
| IC15 Main ROM | XR725C00 / 272AV***, 1 MiB | No verified physical dump. A commercial V1.05 EPROM is only an acquisition lead until its device marking and readback are checked. |
| IC20 Wave ROM 1 | XR709A00 / MX23C3210MC-12, 4 MiB | A same-part MU50/MU10 reference candidate matches published MAME hashes; no direct CS1x IC20 readback. |
| IC21 Wave ROM 2 | XS291A00 / MSM534021B, 512 KiB | No verified dump. The CS1x schematic's 32-terminal signal map is recorded; package geometry and board nets remain open. |
| SWP00-to-ROM address/select map | MA0–MA23 / MD0–MD7 plus WAVE ROW circuitry | No production chip-select equation or bus window is promoted. |
| Factory PRE voice-to-element/sample map | PRE00–PRE03, 314 active layer-selector references in the 128-slot factory Performance bank | Selector catalogue and Performance parameters are decoded; Wave IDs, sample zones, root pitch words and factory register profiles are not recovered. |
| Real instrument audio reference | CS1x line outputs | Capture procedure and WAV comparator exist; no calibrated real-unit capture is committed. |

A 4-MiB candidate must never be presented as a verified physical IC20 dump. An all-`0xFF` IC21 placeholder must never be treated as the actual Wave ROM 2. MU50/S-YXG50 tables remain cross-model research data and are not promoted into the production CS1x PRE map.

## Latest CS1x host-bus finding (2026-12-15)

The H8/3002 hardware manual defines eight external areas. In Modes 1/2 each area is 128 KiB; in Modes 3/4 each area is 2 MiB. The DM drawing shows IC15 Main ROM selected by CS0 and IC18 SWP00 selected by CS2. Therefore Modes 3/4 are strongly favoured: their CS0 Area 0 can contain the 1-MiB IC15, and their CS2 Area 2 starts at 0x400000. If IC16/IC17 SRAM CE is driven by CS1, their likely 64-KiB byte window begins at 0x200000. These are candidate area/local-device mappings; IC15 upper-area use, SRAM CE, SWP00 mirrors and IC9 downstream decoding still need tracing.

The actual MD2–MD0 strap is not yet measured, so Mode 3 versus Mode 4 remains unresolved. The Yamaha CS1x LSI pin table now anchors the physical inputs at IC11 pins 75/76/77 (MD0/MD1/MD2) and A20–A23 at pins 2/1/100/99. The audit utility reports the pin map and all four mode codes; after measurement it accepts `--md0`, `--md1` and `--md2` to derive the mode. It rejects partial or unsupported measurements. The IC15 8-Mbit ROM organization (byte-wide vs word-wide) remains unverified; a generic 42-pin M27C800 datasheet is only a package-class comparison, not proof of IC15 identity.

The latest Area 1 cross-check is a strong match: two M5M5256CFP 32Kx8 SRAMs in the H8/3002 reference circuit use the even/odd byte lanes and map to 0x200000-0x20FFFF in Modes 3/4. CS1x IC16/17 have the same capacity and separate LWR/HWR paths. The physical /CS1 pin on IC11 is pin 92, but continuity from pin 92 to both SRAM /CS pins (pin 20) is not yet confirmed; the map remains candidate-only. P8DDR is at 0xFFCD with reset value 0xF0, so /CS0 is active immediately but /CS1-/CS3 need firmware to set bits 3/2/1 respectively before those external devices are selected. IC16 is the /LWR-associated device and IC17 /HWR-associated; their DQ data-lane endpoints still need tracing.

See [CS1x H8/3002 mode and reset analysis](CS1X_H8_3002_MODE_AND_RESET_ANALYSIS.md), [CS1x CPU SRAM and H8 Area Map](CS1X_CPU_SRAM_AND_H8_AREA_MAP.md), [DM Wave ROM trace](CS1X_DM_WAVE_ROM_TRACE.md) and the corrected [MAME driver plan](MAME_CS1X_DRIVER_PLAN.md).

## Current MAME implementation findings

MAME's current H8/3002 device API exposes `set_mode_a20()` and `set_mode_a24()`; the H8H CPU default is 24-bit address width, and the CS1x MAME machine will call `set_mode_a24()` explicitly once the board's Mode 3/4 strap is confirmed. MAME SWP00 exposes a separate 0x000–0x7FF host register map and a 24-bit Wave ROM interface. The CS1x service-manual CS2 connection and H8 Area 2 mapping make 0x400000 the strong host-window base candidate. No Wave ROM address/CE map has been assigned yet.

Latest automated checks:
- CS1x IC15 ROM-audit workflow: 16 regression tests passed, including physical MD and CS package pins, Mode 3/4 inference, M5M5256CFP capacity/pinout, candidate Area 1 window, ABWCR Area 1/2 settings, P8DDR=0xF0 reset state, /CS1-/CS3 gating, and full internal-register address resolution for 1-MiB versus 16-MiB modes.
- Yamaha SWP00 pair audit: 9 tests passed in [workflow run 49602941336](https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/49602941336), including the QS300/EOS B900 xq057c0.ic10 + xq058c0.ic11 filename layout. The uploaded QS300 archive's actual pair hashes were independently calculated and match the known 4-MiB MU10/MU50 reference.
- C++ core build + CTest: passed on the latest H8 area-map update.
- H8/3002 generic disassembler profile: the existing build/tests passed previously; the new CS1x P8DDR/ABWCR register-report code is in the current source tree and its C++ Core/Rust test workflow is queued in run [49600000934](https://github.com/xy5662tfk5-web/Yamaha-CS1x-/actions/runs/49600000934).
- AU Intel and Standalone Intel jobs on the latest documentation-only commits remained queued at the last check; the earlier full AU/Standalone run 49301055073 succeeded.

## Current research documents

- [CS1x fidelity requirements](CS1X_FIDELITY_REQUIREMENTS.md) — model-specific requirements and prohibited substitutions.
- [IC15 Main ROM identity and discovery](CS1X_MAIN_ROM_IC15.md) — host firmware identity, dump search and analysis route.
- [IC15 EPROM compatibility dossier](CS1X_IC15_EPROM_COMPATIBILITY.md) — verifies the V1.05 EPROM seller lead before use.
- [DM Wave ROM trace](CS1X_DM_WAVE_ROM_TRACE.md) — schematic topology and open signal paths.
- [SWP00 Wave ROM bus trace](CS1X_WAVE_ROM_BUS_TRACE.md) — component pins versus unverified board connections.
- [IC21 MSM534021B dossier](CS1X_WAVE2_MSM534021B_DOSSIER.md) — direct target-specific facts and remaining package questions.
- [MAME CS1x driver plan](MAME_CS1X_DRIVER_PLAN.md) — separate CS1x H8/3002 + SWP00 machine plan; MU10's memory map must not be copied.
- [CS1x CPU SRAM and H8 Area Map](CS1X_CPU_SRAM_AND_H8_AREA_MAP.md) — exact IC16/IC17 M5M5256CFP pinout, CS package pins, and the candidate Area 1 window with remaining continuity checks.
- [H8 disassembler README](../tools/cs1x-h8-disasm/README.md) — measured-mode startup register report and limits for static P8DDR/ABWCR reference scanning.
- [QS300/EOS B900 cross-reference](QS300_EOS_B900_CROSS_REFERENCE.md) — hashes for all six QS300 ROMs, exact shared 4-MiB SWP00 image, and the 512-KiB subCPU H8/3002 firmware as a potential cross-model SWP00 software reference.
- [QS300 voice and sequencer data cross-reference](QS300_VOICE_AND_SEQUENCER_DATA_CROSS_REFERENCE.md) — audit of the supplied 1,088-record voice SysEx database, Vintage/Factory MIDI banks, Q3V/Q3A containers and the checksum/page-offset anomaly. These are QS300 reference data, not CS1x ROMs.
- [QS300/MU50/S-YXG50 claims audit](QS300_MU50_SYXG50_CLAIMS_AUDIT.md) — verifies the six-file QS300 MAME set, machine status, shared 4-MiB QS300/MU50/DB50XG wave ROM, MU50 maturity and S-YXG50 limitations against current sources.
- [QS300-derived SWP00 host architecture](QS300_DERIVED_SWP00_HOST_ARCHITECTURE.md) — adds a separate QS300 subCPU SWP00 register-window adapter (`0x200000–0x2007ff`) and a gated CS1x main-CPU candidate (`0x400000–0x4007ff`), with CMake test coverage.

## Next engineering gates

1. Acquire or obtain a verified raw IC15 image and record its device marking, read mode, 1-MiB size and repeat-read hashes. Then exercise the existing generic H8/300H disassembler in both byte orders and identify the reset/interrupt/vector and candidate table regions, especially writes to ABWCR at 0xFFEC and candidate values 0xFD (Mode 3) / 0x04 (Mode 4) if Area 1 is 16-bit and Area 2 8-bit.
2. Analyze the QS300 subCPU file xq056e0.ic09 as a cross-model H8/3002/SWP00 software reference, keeping its two-H8 board architecture and 0x200000 SWP00 map separate from CS1x. Then obtain independent raw reads of CS1x IC20 and IC21; record hashes and provenance before any interpretation.
3. Finish the DM-board pin-to-net trace for WA0–WA22, WD0–WD15, IC20 BYTE/CE/OE, IC21 CE/OE, IC22 inverter and the actual decoder outputs. Do not assign production bus addresses from capacity alone.
4. Recover sample descriptors, element zones, root-pitch words and register curves from CS1x-specific evidence; compare against instrument-side MIDI/audio captures.
5. Only then create a production CS1x runtime bundle and claim factory presets audible.

The working build is preserved while the original sound path remains evidence-gated. No MU10 clone or synthetic factory map is treated as the finished CS1x.


## QS300 cross-model source (2026-12-16)

The CS1x IC20 Wave ROM 1 candidate now has two independent archive sources: the MU50 pair (xq057c0.ic18 + xq058c0.ic19) and the QS300/EOS B900 pair (xq057c0.ic10 + xq058c0.ic11) have identical ordered 4-MiB hashes and match the MAME MU10 reference. This remains a same-content cross-model candidate, not a physical CS1x readback. The CS1x IC21 512-KiB Wave ROM 2 dump remains missing. The QS300 archive also includes a 512-KiB H8/3002 subCPU program that MAME maps to the SWP00 host-register window; this is a software comparison lead only, because QS300 has two H8 CPUs and a different board map.


## QS300-derived sound-engine research update (2026-12-16)

The QS300 is now being used as a concrete SWP00 host-programming reference, not as a substitute for CS1x firmware.

- [QS300 SubCPU → SWP00 static register trace](QS300_SUBCPU_SWP00_REGISTER_TRACE.md) records H8/3002 routines for 32-channel initialization, four-register Key On mask commits, and byte/word writes through the QS300 SubCPU window. That window is 0x200000–0x2007FF in QS300 only; it is not copied to the CS1x candidate 0x400000 window.
- [QS300 ↔ MU50 Wave ID crosswalk hypothesis](QS300_MU50_WAVE_ID_CROSSWALK_HYPOTHESIS.md) records the byte-identical 4-MiB QS300/MU50 Wave ROM pair and the promising numeric overlap between all 164 active QS300 Wave Numbers and MU50 Wave ID groups. The selector-number equivalence remains a hypothesis until named waveforms are checked against decoded sample material.
- [QS300 Voice and Sequencer Data Cross-Reference](QS300_VOICE_AND_SEQUENCER_DATA_CROSS_REFERENCE.md) now includes a full 1,088-record checksum/structure audit: 2,213 active elements and 164 named Wave Numbers.

**Next sound task:** validate a small named-wave set (Grand, Saw, Square and Aah) against the MU50 descriptor groups using the shared Wave ROM bytes. Only after those matches are documented should the project build a QS300 reference voice bundle from those descriptors. QS300 AEG/FEG/PitchEG-to-SWP00 conversion is still model-specific; do not promote it to CS1x factory control profiles without a CS1x firmware trace or instrument capture.


## QS300 MEG profile reference added (2026-12-16)

- [QS300 SWP00 MEG initialization trace](QS300_SWP00_MEG_INITIALIZATION_TRACE.md) records how QS300 H8/3002 loads register-index lists into the SWP00 MEG offset and constant windows. A 79-entry profile targets constant indices 0x6D–0xBB, matching the approximate variation segment described in MAME's SWP00 model.
- `tools/extract_qs300_meg_tables.py` extracts the read-only index maps from the verified QS300 SubCPU image and deliberately does not claim to recover the runtime 16-bit coefficient values, which are assembled from SubCPU RAM.
- `tools/test_extract_qs300_meg_tables.py` adds regression coverage, and the portable CI workflow now runs it on Linux and Intel macOS.

This improves the reference understanding of SWP00 effects initialization. It does not yet provide CS1x effects presets or justify loading QS300 MEG values into CS1x.


## Confirmed QS300 AWM2 directory extraction (2026-12-16)

The QS300 SubCPU lookup path and directory have now been recovered directly from the normalized xq056e0.ic09 image:

- Wave Number lookup table: 0x43E98, 247 16-bit offsets including terminal sentinel.
- Descriptor array: 0x3F748, 1,141 records × 16 bytes.
- H8/3002 routine 0x005C82 constructs the 14-bit Wave Number from the element's two bytes, reads the pointer table, adds the descriptor base, and scans descriptor key ranges.
- The full QS300 arrays compare byte-for-byte against MU50 v1.05 at normalized offsets 0x74F36 and 0x707E6 respectively. Both table SHA-256 fingerprints match exactly.
- The checked-in extractor is tools/extract_qs300_awm2_tables.py; its tests are included in both portable Linux and Intel macOS CMake workflow jobs.

This supersedes the earlier negative search that looked for MU50 table offsets in the QS300 image. The tables were present at QS300-specific addresses. See [QS300 ↔ MU50 AWM2 directory crosswalk](QS300_MU50_WAVE_ID_CROSSWALK_HYPOTHESIS.md).

## QS300 architecture reuse plan

[QS300-to-CS1x reuse architecture](QS300_TO_CS1X_REUSE_ARCHITECTURE.md) defines the implementation boundary:

- Reuse the SWP00 device core, sample decoder, sample-read-footprint validation and generic AWM2 directory schema.
- Build a separate QS300 voice importer: QS300 Voice SysEx → Elements → Wave Number → descriptor group → sample zones.
- Use the QS300 host firmware to trace model-specific sample/pitch/AEG/FEG/LFO/mixer register programming.
- Keep the QS300 dual-H8 CPU map and mailbox isolated from the CS1x's single-H8 + MKS2 board model.
- Do not reuse QS300 voice/effect conversion numbers as CS1x PRE parameters without CS1x-specific evidence.

The immediate next implementation is a QS300 Voice SysEx importer and a small reference runtime for Grand, Saw, Square and Aah, driven through the existing SWP00 core. This is a cross-model diagnostic harness, not a new CS1x factory bank.


## QS300 voice-to-AWM2 data bridge implemented (2026-12-16)

The QS300 reference pipeline now has three repeatable metadata-only tools:

1. `tools/extract_qs300_awm2_tables.py` — extracts the QS300 Wave Number pointer table and 1,141 sample descriptors from the verified SubCPU ROM, checks the MU50 v1.05 byte-identical arrays, and validates pointer structure.
2. `tools/import_qs300_voice_catalog.py` — validates QS300 Voice SysEx frames and extracts active element Wave Numbers, key/velocity splits, raw Note Shift/Detune values and the separate Address Offset field.
3. `tools/build_qs300_voice_wave_crosswalk.py` — joins each element to descriptor groups and validates key-range overlap.

Local verification against the supplied source data:
- 1,088 voice records imported; 0 checksum/structure failures.
- 2,213 active elements and 164 distinct Wave Numbers.
- 0 missing Wave Number groups.
- 0 elements without a descriptor/key-zone overlap.
- 12,167 element-to-descriptor overlap records.

The associated regression tests run in both Linux and Intel macOS core workflows. See [QS300-to-CS1x reuse architecture](QS300_TO_CS1X_REUSE_ARCHITECTURE.md) and [QS300 AWM2 directory crosswalk](QS300_MU50_WAVE_ID_CROSSWALK_HYPOTHESIS.md).

**Next sound-engine task:** turn these normalized voice/descriptor matches into a QS300 reference runtime that programs the existing SWP00 core. Trace the QS300 firmware's descriptor-to-stream-register and parameter-to-voice-register routines first; keep its register values model-specific. Once that reference path is reproducible, compare CS1x PRE/XG selectors and CS1x-specific host behavior against the neutral directory layer.


## QS300 reference RuntimeBundle generator (2026-12-16)

A new tool, `tools/build_qs300_reference_bundle.py`, now packages the QS300 directory and community voice catalogue into the existing neutral RuntimeBundle format. It does not fork the SWP00 DSP core.

Important behavior:
- Creates nine synthetic 128-slot Performance transport banks for the 1,088 voice records; the 64 unused tail slots are muted.
- Applies the QS300 element Address Offset by subtracting it from the sample descriptor's pre-loop count (floor at zero); it never adds Address Offset to the 24-bit sample byte address.
- Creates distinct sample records for each descriptor + Address Offset pair.
- Writes all voice rows as RuntimeBundle V3 with separate element indices.
- Keeps Wave ROM1 mapping, root pitch 0x0800, generic dry control profile and release values hypothesis-only. Wave ROM2 remains an unmapped placeholder.
- Adds regression tests to both Linux and Intel macOS CI jobs for transport selectors, empty tail slots, Address Offset handling and fail-closed mapping.

The generated package is intended for the existing **experimental** RuntimeBundle loader only. It is a QS300 reference audition harness through the shared SWP00 core, not an authentic QS300 board emulator and not a CS1x factory PRE bank.

See [QS300-to-CS1x reuse architecture](QS300_TO_CS1X_REUSE_ARCHITECTURE.md) for the complete data pipeline and run commands.


## QS300 experimental reference package assembled (2026-12-16)

A local-only package was generated from the supplied QS300 firmware, voice catalogue and Wave ROM archive:

- 4-MiB ordered QS300 Wave ROM pair, CRC32 4261C0BC.
- 1,141 firmware sample descriptors expanded into 1,481 descriptor + element Address Offset sample records.
- 1,088 community voice records, 2,213 active elements and 12,167 RuntimeBundle V3 zones.
- Nine 128-slot Performance transport banks; the 64 unused tail slots in bank 9 are muted.
- 16-byte sample data, actual key-zone intersections and the element Address Offset adjustment are retained.
- All 1,481 sample spans were checked against the exact SWP00 read-footprint formula for PCM16/PCM12/PCM8/DPCM and the 4-MiB Wave ROM bounds.
- 12,167 voice zones have a valid sample ID; all 1,088 bank/program selectors have zones; zero same-element key/velocity-overlap conflicts were found.
- All 1,152 synthetic seven-packet Performance records passed the CS1x transport checksum/length test.

The zip package is named `QS300-Reference-Runtime-Experimental.zip`. It is for the Standalone's **Load Experimental Reference Runtime Bundle…** path or the AU's `CS1X_RUNTIME_BUNDLE` / per-user RuntimeBundle path. The app UI has been generalized so it no longer labels QS300 reference data as MU50.

This package still carries explicit hypothesis tags for the 24-bit logical wave-bus window, root pitch baseline, 16 SWP00 control bytes and release speeds. Its 512-KiB Wave2 file is an unmapped all-FF placeholder. It is a diagnostic QS300 voice audition through the shared SWP00 core, not a verified QS300 machine emulation and not a CS1x factory PRE sound bank.

The latest CI runs for the RuntimeBundle builder, the UI wording changes and the combined branch revision are queued; do not count these latest changes as CI-passed until those runs complete.


## DSP effect audition milestone (2026-12-16)

- Added `DspPreviewProcessor`, a fixed-buffer stereo 44.1-kHz software DSP stage after the SWP00 final output. It provides Off, Room, Hall, Chorus and Hall + Chorus presets with a bounded 0–60% wet mix.
- Experimental QS300 and MU50 bundle generators now opt into Hall + Chorus at 28% wet using explicit `dsp_preview_provenance=software_preview_post_swp00_not_native_meg`.
- Standalone toolbar includes a live DSP FX selector; the AU exposes an indexed `DSP Preview Effect` parameter.
- `runtime.ini` optional keys are documented and old bundles remain unchanged/dry when no preview key is present.
- Regression test covers output tail energy, stereo difference, finite output, peak bounds and Off bypass.

**Fidelity boundary:** this is a software audition effect after the SWP00 output. It is not an SWP00 MEG image and does not establish the original CS1x/QS300 effect sound. The native MEG calibration loader remains DumpVerified-only; QS300 MEG offset/constant index maps are known, but the runtime 16-bit coefficient values still need to be recovered from the QS300 effect-parameter handlers or hardware traces.

See [DSP Preview versus native SWP00 MEG](DSP_PREVIEW_VS_NATIVE_MEG.md).


## Latest QS300/MAME Wave ROM connection work (2026-12-16)

- The RuntimeBundle builder accepts all four MAME SWP00 Wave ROM layouts: QS300/EOS B900, MU50, MU10, DB50XG and DB60XG/XR385. Pair layouts are checked chip-by-chip and combined by exact CRC32/SHA-1; MU10's single 4-MiB image is checked against the same combined fingerprint.
- QS300 remains the source of the H8 SubCPU AWM2 directory and QS300 community voice records. Alternate ROM sets are used only for the waveform bytes, not their host firmware or CPU maps.
- The current local bundle generated from the supplied `qs300.zip` and `qs300Voices.zip` includes 1,088 voices, 2,213 active elements, 1,141 descriptors, 1,481 descriptor/Address-Offset sample records, 12,167 key/velocity zones, and nine 128-slot transport banks.
- Structural validation: 8,064 SysEx packets pass framing/checksum; all 12,167 zones refer to an existing sample; all 1,481 sample spans fit in the 4-MiB image; zero unresolved references; Wave ROM2 is `NO_DUMP` with no placeholder file.
- Program/bank selection is through the AU/Standalone Performance preset UI. The Performance-mode MIDI renderer still rejects external Bank Select/Program Change; this is documented in the bundle rather than hidden.
- The generated QS300/MAME reference bundle is a separate local artifact. It is not committed to Git because it contains copyrighted ROM data supplied in this conversation.
- Remaining: run the current Intel AU/Standalone build and hear the package on the target host; validate root-pitch and the provisional 16-byte voice-control profile; then source the CS1x IC21 512-KiB dump and board-level CE/address decode. No acoustic success is claimed yet.
