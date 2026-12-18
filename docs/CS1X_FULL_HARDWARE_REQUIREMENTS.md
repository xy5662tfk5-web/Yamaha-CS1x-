# CS1x full hardware requirements and implementation inventory

Last research pass: 2026-12-04. Primary hardware source: the June 1996 Yamaha CS1x Service Manual, especially the block diagram (printed pp. 8–9), LSI pin descriptions (pp. 16–18), board diagrams, circuit sheets and parts list (pp. 60–63).

## Executive conclusion

A CS1x-compatible native software instrument does not need to boot the original CPUs. The project can use the existing portable SWP00 core, feed it a reconstructed CS1x Performance/Voice model and MIDI events, and emit digital stereo audio. That route avoids emulating the panel and reading the original CPU firmware.

A full hardware-machine emulation is a larger target. The service manual identifies two processors, not one:

1. Main control CPU: Hitachi HD6413002FP16 / H8/3002, 16 MHz.
2. Keyboard-scan CPU on the MKS2 keyboard board: HD63B05V0D73P, with an 8 MHz resonator shown for the keyboard block. The V0 family has internal mask ROM; the Hitachi family handbook gives 4 KiB ROM and 192 bytes RAM for V0. The main H8 CPU's RXD1 pin is explicitly labelled "Receive data (Keyboard)".

The main CPU ROM, keyboard MCU's internal program and both physical Wave ROMs are different data targets. They must not be conflated or substituted with MU50/AN1x firmware.

## 1. Confirmed hardware topology

| Function | Service-manual identity / reference | Role in the instrument | Emulation consequence |
|---|---|---|---|
| Main host CPU | IC11, HD6413002FP16, Yamaha XQ375A00; H8/3002 | Performance/Multi control, MIDI, panel, memory and SWP00 host interface | H8/3002 core needed only to boot original code; MAME already has this CPU core |
| Main program ROM | IC15, XR725C00 / 272AV***, 8 Mbit = 1 MiB | Main H8 program/firmware | No verified dump in this repository |
| Main SRAM | IC16 and IC17; block diagram labels two 256K SRAMs; parts list identifies M5M5256CFP-70LL | Battery-backed working/user data memory | Model as two RAM regions; persistent user state is optional for audio playback |
| Keyboard-scan MCU | MKS2 board, IC1, HD63B05V0D73P, Yamaha XR951A00 | Separate keyboard-side controller; likely scans the key-contact boards and serializes keyboard data to the H8 | Full machine boot needs its internal 4 KiB mask-ROM contents; a host-MIDI plugin can bypass it |
| Keyboard MCU memory | Integrated in HD63B05V0 family | Hitachi handbook: V0 family has 4 KiB ROM, 192-byte RAM, 31 I/O terminals and a synchronous serial interface; B-speed V0 family is specified up to 2 MHz | This is internal MCU ROM, not a separate socketed ROM chip; no CS1x-specific dump is present |
| Tone generator | IC18, TC170C120SF-003, Yamaha XQ036A00, SWP00 | AWM tone generator / Standard Wave Processor; 32-note sound engine | Existing project SWP00 port is the reusable core |
| Wave ROM 1 | IC20, XR709A00 / MX23C3210MC-12, 32 Mbit = 4 MiB | Main AWM2 waveform store | MAME MU10 xr709a0.ic11 is an exact part-number reference candidate; physical CS1x dump/hash comparison still required |
| Wave ROM 2 | IC21, XS291A00 / MSM534021B, 4 Mbit = 512 KiB | Additional CS1x waveform content | DM diagram labels IC21 as Wave ROM 2. PRE12 is a leading content hypothesis because Yamaha documents six extra drum-kit Material Voices (Programs 1–6, MSB 63/LSB 12), but neither the Blue Book nor Data List explicitly says those kits reside in IC21. IC21-to-PRE12 binding remains unproven; no verified image/dump |
| SWP00 working DRAM | IC28 in block diagram: DRAM 1M; parts list gives MB81C4256A-70PS and LH64256BZ-70 as 1-Mbit DRAM part options | SWP00 working memory | Runtime RAM, not a firmware/waveform dump; the fitted variant should be read from the board |
| Audio DAC | UPD63200GS-E1, shown as D/A in the output path | Converts SWP00 digital audio to analog outputs | Not required for a plugin's digital float output; optional for hardware-output modelling |
| LCD subsystem | LC board XR661B0; LC7985ND controller; custom LCD5853H and LED backlight | Display rendering and backlight | Needed only for a full panel/UI emulation |
| Panel boards | PN1/2 and PN2/2 (XR660B0), LE1/2 (XR661B0), rotary switches/encoder, LEDs | Switches, numeric keypad, mode selection, sound-control knobs and indicators | Can be represented by a plugin UI or MIDI/host automation |
| Keyboard contact boards | MK-H and MK-L, with MKS2 board | 61-key initial-touch keyboard contacts and scanning | Plugin can receive note/velocity from host MIDI; full machine needs scanner and matrix logic |
| I/O | MIDI IN/OUT/THRU, TO HOST/HOST SELECT, foot volume/controller/switch, audio INPUT, stereo OUTPUT/PHONES | External control and audio connectivity | MIDI and host automation are essential; analog input/pedals are optional feature tiers |

### Clock and bus facts

- H8/3002 main CPU: 16 MHz clock shown in the CS1x block diagram.
- SWP00: 33.8688 MHz clock shown beside IC18.
- Keyboard MKS2 block: 8 MHz resonator shown beside the keyboard-side controller. Do not treat this resonator label as a measured instruction clock; the MCU's internal clock divider/configuration must be verified.
- SWP00 external waveform interface: 24-bit memory address bus MA0–MA23 and 8-bit memory data bus MD0–MD7 (LSI pin table).
- Main H8 pins: TXD0 is MIDI OUT, RXD0 is MIDI IN, and RXD1 is explicitly marked "Receive data (Keyboard)".
- H8 address/data buses and chip-select/read/write signals are drawn between the CPU, Main ROM, SRAM and SWP00.

The service manual's parts table identifies the HD63B05V0D73P as a CPU on the MKS2-related board. The interpretation that it performs keyboard scanning is supported by the MKS2 placement in the block diagram and the H8 RXD1 "Keyboard" serial input. The exact serial framing/protocol and scan timing still need to be recovered from the circuit sheets or a firmware trace.

## 2. ROM and firmware targets

| Image / firmware target | Exact identity | Expected raw size | Current status | Priority |
|---|---|---:|---|---|
| Wave ROM 1 | XR709A00 / MX23C3210MC-12 | 4,194,304 bytes | Best lead: MU10 image xr709a0.ic11, CRC32 4261c0bc, SHA-1 5286b933976f9e3a9ca82523b8d591b616cf9479; same Yamaha part number, but a genuine CS1x dump is still needed to confirm byte identity | Critical |
| Wave ROM 2 | XS291A00 / MSM534021B | 524,288 bytes | No verified dump. PRE12's six drum-kit voices are the leading content hypothesis, but no source ties the entire 512-KiB IC21 image to them; physical mapping and raw bytes are unverified | Critical |
| Main H8 ROM | IC15 / 272AV***, 8-Mbit MAIN ROM | 1,048,576 bytes | No verified dump located | Required only for original firmware boot |
| Keyboard MKS2 MCU program | HD63B05V0D73P / XR951A00, integrated mask ROM | 4,096 bytes (V0-family capacity) | No CS1x-specific dump located; must be read from the MCU or recovered from a legitimate board-level dump | Required only for original keyboard-scanner boot |
| MU50 sample ROMs | MAME xq057c0.ic18 + xq058c0.ic19 | 2 × 2 MiB | Secondary comparison only; not a CS1x ROM set | Research/reference |
| MU10 Wave ROM 1 image | MAME xr709a0.ic11 | 4 MiB | Direct same-part-number reference candidate for CS1x Wave ROM 1; not a verified physical CS1x read | High-value lead |

The Wave ROM capacities total 36 Mbit = 4.5 MiB, exactly matching the service-manual CS1x specification. The Main ROM is separate and must not be counted as waveform memory.

**Reference-designator and decoder correction (2026-12-03):** the DM circuit diagram (ManualsLib page 52/61) labels Wave ROM 1 as IC20, Wave ROM 2 as IC21 and the nearby decoder as IC9. The DM component list (ManualsLib page 53/61, printed page 63) explicitly identifies IC9 as TC74HC139AF-TP1 / Yamaha XE462A00 (dual 2-to-4 demultiplexer), and IC12 as SN74HC138NSR / Yamaha XD835A00 (3-to-8 demultiplexer). This corrects the earlier draft that left IC9 as an unresolved choice between the two decoder families. The component identity is now established; the specific enable/input nets, used decoder section/output, ROM chip-select conditions and SWP00 bus base still require schematic-net tracing. The same DM component list identifies IC22 as NJM78L05UA / XJ598A00 regulator; IC22 is not a Wave ROM. Sources: https://www.manualslib.com/manual/4081037/Yamaha-Cs1x.html?page=52 and https://www.manualslib.com/manual/4081037/Yamaha-Cs1x.html?page=53.

Do not use the AN1x pks image or MU50 Main ROM as CS1x firmware. MAME's AN1x skeleton is a useful architectural analogue: it configures an H8/3002 at 16 MHz and a separate HD6305V0 keyboard/panel-side CPU, but marks that model's 4 KiB pks ROM NO_DUMP. The AN1x MCU suffix and program are not proof of CS1x firmware identity.

## 3. Other required hardware components

### SWP00 / sample engine

The service manual confirms the physical SWP00 ASIC used in the project. The current repository includes a portable SWP00 playback/DSP core, sample register writer, 24-bit wave bus abstraction, AWM2 sample and voice maps, 32-channel allocation, envelope status/release, and MIDI event/block scheduling.

Still required for CS1x fidelity:

- Physical address/chip-select map from SWP00 MA0–MA23 to IC20 and IC21.
- Verified per-chip contents and any physical byte/word/lane wiring.
- Authentic sample start/loop/root-key/format records.
- Exact layer-to-SWP00 filter, LFO, AEG/FEG/PitchEG, level, pan and send-register conversions.
- Per-performance effect algorithm/MEG parameter maps.
- Comparison captures from a real CS1x to validate pitch, envelope timing, filter curves, levels, effects and stereo output.

The current WaveBus windows and synthetic profiles are development fixtures, not the recovered CS1x ROM map. Do not enable them as authentic presets.

### Panel and keyboard

The service manual divides the physical controls among DM, PN, LE, LC, MKS2, MK-H and MK-L assemblies. It identifies decoder/buffer/shift-register/analog-multiplexer parts in the panel path, plus an LCD controller and a separate keyboard-side MCU. These are needed for machine-level boot and exact control timing. They are not prerequisites for a MIDI-driven native plugin.

### Audio output

The hardware contains a UPD63200GS-E1 D/A converter and analog output filtering/mixing. A software instrument can emit the SWP00 stereo stream directly; exact DAC and analog-stage modelling is a separate fidelity task. The external audio INPUT path is likewise optional unless the plugin is expected to reproduce the CS1x input/mixing feature.

## 4. What is needed for each implementation target

### Target A — Native macOS instrument (AUv2 + Standalone first; VST3 later)

Required:
1. Verified CS1x Wave ROM 1 and Wave ROM 2 images plus correct SWP00 bus map.
2. Sample/voice directory with provenance and correct loop/root/format data.
3. CS1x Performance/Multi parameter decoding and exact SWP00 register conversion.
4. SWP00 audio core and full MIDI event processing.
5. Effect routing/parameters and sustain/arpeggiator behavior.
6. Real-time-safe bounded event/voice data structures and deterministic audio callback; AUv2 and Standalone hosts are integrated, while VST3 remains a separate future wrapper target.

Not required initially:
- H8/3002 CPU emulation.
- Main 1-MiB firmware ROM.
- HD63B05 keyboard-scanner firmware.
- Original physical LCD/button/keyboard scan timings.
- UPD63200 DAC analogue characteristics.

This is enough to reproduce the instrument behavior through host MIDI without running Yamaha's original control firmware.

### Target B — Bootable CS1x machine emulation

Requires everything in Target A, plus:
1. H8/3002 CPU core configured to the CS1x's 16 MHz clock.
2. Exact 1-MiB Main ROM (272AV***).
3. CS1x memory map, reset/interrupt behavior, chip selects, wait states and H8 peripheral wiring from the DM schematic.
4. HD63B05V0D73P MKS2 MCU model and its 4-KiB internal mask-ROM contents.
5. Serial keyboard data protocol between MKS2 and H8 RXD1.
6. Panel switch/rotary/shift-register/multiplexer logic, LCD7985ND and board connections.
7. Wheel, foot-controller, sustain, host-select, MIDI and audio-input ADC behavior.

This is a significantly larger target; the MKS2 microcontroller firmware is a separate missing item that was not captured in the original "main ROM + two Wave ROMs" checklist.

## 5. Current repository coverage vs remaining work

| Subsystem | Current repository state | Next missing proof/implementation |
|---|---|---|
| SWP00 core | Portable implementation based on MAME source | Compare against physical CS1x samples and outputs |
| CS1x Wave ROM inventory | Exact 4-MiB + 512-KiB chip sizes and independent loading | Actual dumps and chip-select wiring |
| ROM hash/audit tools | CRC32/SHA-1/SHA-256 and Wave1 comparison | Run against legitimate CS1x physical reads |
| SysEx/Performance | Common/Layer decoding, voice routing, raw byte retention | More preset/Performance semantics and register conversion |
| MIDI notes | 32-voice dispatcher, FIFO note pairing, sustain, All Notes Off | Real-time-safe allocation and complete per-part/arp behavior |
| MIDI timing | Fixed-capacity 256-event queue and sample-frame block splitting | Prove callback allocation freedom and host integration |
| H8/3002 host CPU | No CS1x host CPU machine core/ROM map in the project | Only needed for Target B |
| HD63B05 MKS2 MCU | No model or ROM in the project | Only needed for Target B |
| Host wrappers | Intel macOS AUv2 and Standalone are integrated with `Cs1xRuntimeSession`; CI builds both, verifies x86_64/minimum macOS metadata, and smoke-launches Standalone | VST3 wrapper/build and host validation remain unimplemented; live Logic insertion/playing still requires user-side verification |

## 6. Physical donor/reference material found

- Service-manual board topology and IC identities: the June 1996 Yamaha CS1x Service Manual, including DM block diagram, LSI tables and IC parts list.
- Main logic board reference photo / part: XR669 main board listings and the teardown images below.
- LCD board reference: XR661 LCD board photos.
- Panel board reference: PN panel-board photos and the teardown article.

Photos are useful for identifying board assemblies and connector placement; they do not prove that a seller's board has the same revision or contains readable ROMs. A board donor should be checked for the exact IC markings before purchase or dumping.

## Sources

- Yamaha CS1x Service Manual (June 1996), block diagram pp. 8–9, H8/3002 and HD63B05V0 LSI pin descriptions pp. 16–18, board diagrams and parts list pp. 60–63: https://medias.audiofanzine.com/files/yamaha-cs1x-service-manual-477994.pdf
- Hitachi HD6305 Series Handbook, HD6305V0 memory/I/O family details: https://bitsavers.trailing-edge.com/components/hitachi/_dataBooks/1988_U08_HD6305_Series_Handbook.pdf
- Renesas H8/3002 family documentation and product information: https://www.renesas.com/en/products/h8-3002 and https://resources.ampheo.com/static/datasheets/renesas-electronics-corporation/d13002fi16fv.pdf
- MAME Yamaha AN1x skeleton (H8/3002 + HD6305V0, separate undumped 4-KiB pks image): https://github.com/mamedev/mame/blob/master/src/mame/yamaha/yman1x.cpp
- MAME Yamaha MU50 machine driver (different H8/3003/ROM set): https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymmu50.cpp
- MAME SWP00 sound core: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp
- CS1x Wave ROM 1 direct reference note: [CS1X_WAVE1_MU10_REFERENCE.md](CS1X_WAVE1_MU10_REFERENCE.md)
- Main-board repair/teardown photos: https://audiodestrukt.wordpress.com/2012/05/19/yamaha-cs1x-teardown-and-repair/ and https://syntaur.com/keyboard.php?keyboard=Yamaha_CS1X


## Cross-model source lead for the MKS2 controller

The MKS2 keyboard-side HD63B05 has close donor candidates. The CS2x service manual lists HD63B05V0F073P with the same Yamaha custom part code XR951A00 used by the CS1x; the PSR-520 MKS board lists the exact HD63B05V0D73P Hitachi marking used in the CS1x, but with Yamaha part code XJ450A00. These are candidates for a physical donor and serial-protocol comparison, not verified interchangeable firmware. See [MKS2 cross-model scanner research](MKS2_SCANNER_CROSS_MODEL_RESEARCH.md).


## Closest host-CPU/SWP00 reference: MAME MU10

MAME's MU10 driver is more useful than MU50 for the CS1x host-control path: it uses H8/3002 and SWP00 together, and declares the exact 4-MiB XR709A00 Wave ROM 1 reference image used in the CS1x service-manual parts list. However, MU10 uses a 12-MHz CPU, a 512-KiB Main ROM, 32-KiB RAM, and MIDI on SCI1. The CS1x uses 16 MHz, a 1-MiB Main ROM, two SRAM devices, and the service manual assigns MIDI to RXD0/TXD0 while RXD1 is keyboard data. See [MAME MU10 host/SWP00 comparison](MU10_HOST_REFERENCE.md). Do not transplant the MU10 memory map or SCI port unchanged.


## Mode, arpeggiator and XG control requirements

The native sound engine also needs a mode layer above the four-layer Performance dispatcher. Yamaha's official Data List documents 16-part Multi Mode with per-part Bank/Program/receive-channel, Mono/Poly, drum mode, note-shift, detune, velocity, volume/pan, note limits, sends, vibrato, filter, EG, mod-wheel and pitch-bend controls. XG bulk data includes System, Multi Effect, Multi Part and Drum Setup blocks. Performance mode remains a separate 1–4 layer structure with two Scene memories.

The Data List documents an arpeggiator tempo, subdivision (0–9), off/on/hold state and a Type selector. The page-17 type list names 30 patterns, while the parameter table's selector description refers to 0–31; the two top codes must remain unresolved until a device capture or firmware trace. The current project has sample-frame MIDI scheduling but no dedicated MultiPartState engine or ArpeggiatorEngine yet.

See [CS1x mode, Multi and arpeggiator requirements](CS1X_MULTI_ARPEGGIATOR_EFFECT_REQUIREMENTS.md).


## Main firmware dump search note (2026-12-01)

A Gearspace thread dated 2026-09-26 specifically asks for any Yamaha CS1x IC15 8-Mbit Main ROM dump (.bin/.hex); the page showed zero replies when checked on 2026-12-01. The post mentions version 1.05 as a possible latest version, but this is unverified user wording, not a confirmed firmware revision. No verified 1-MiB CS1x Main ROM image was found in this research pass. Source: https://gearspace.com/threads/yamaha-cs1x-firmware-dump.1469082/
