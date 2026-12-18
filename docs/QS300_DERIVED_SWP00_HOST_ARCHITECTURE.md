# QS300-Derived SWP00 Host Architecture for the CS1x

## Goal

Use the Yamaha QS300 as a concrete architectural reference so the CS1x project can advance without waiting for every CS1x ROM dump. The target remains a CS1x, not a QS300 clone.

The reusable part is the separation between:
1. host CPU address space and peripheral register window;
2. SWP00 AWM2 voice/sample engine;
3. waveform ROM address space;
4. voice/Performance data and MIDI event routing;
5. host audio callback.

The existing repository already contains a portable source-level SWP00 port, a 32-voice dispatcher, sample/voice maps, a MIDI block renderer, a host-independent audio bridge and AU/Standalone wrappers. The immediate gap is the machine-specific host bus and a complete sample/voice asset set.

## What MAME's QS300 driver actually establishes

The current MAME `src/mame/yamaha/ymqs300.cpp` maps:

- main H8/3002 ROM: `0x000000–0x1fffff`;
- main CPU RAM: `0x200000–0x207fff`;
- main/sub CPU mailbox latch: `0x420000` on main side;
- LCD controller: `0x440000–0x440001`;
- sub H8/3002 ROM: `0x000000–0x07ffff`;
- SWP00 device register window: `0x200000–0x2007ff` in the **subCPU** address space;
- subCPU mailbox latch: `0x400000`;
- subCPU RAM: `0x600000–0x61ffff`.

The QS300 driver has two H8/3002 CPUs. It registers the machine with `MACHINE_NOT_WORKING`; therefore this map is a useful MAME implementation reference, not a fully verified electrical trace or proof of a complete working QS300 emulation.

Source: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymqs300.cpp

## CS1x differences that must remain explicit

The CS1x service manual shows one H8/3002 main CPU, a separate MKS2 keyboard controller and one SWP00. It documents the SWP00 host-side signals:
- CA0–CA10: 11-bit CPU register address;
- CD0–CD7: 8-bit CPU data interface;
- CSN, HWR and RD control;
- separate MA0–MA23 / MD0–MD7 waveform-memory interface.

The CS1x service-manual diagram connects SWP00 chip-select to H8 CS2. The project's current address candidate is `0x400000–0x4007ff`, but the exact decoder/area mapping is not signed off. It must remain a hypothesis until the H8 mode, decoder outputs and board nets are traced.

Sources:
- https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf
- https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymqs300.cpp

## Code added in this step

New files:
- `include/cs1x/swp00_host_bus.hpp`
- `src/swp00_host_bus.cpp`
- `tests/swp00_host_bus_test.cpp`

The `Swp00HostBus` adapter maps a host CPU address to the SWP00's 11-bit register offset. It exposes two explicit profiles:

| Profile | Window | Evidence | Default |
|---|---|---|---|
| `Qs300SubCpuMame` | `0x200000–0x2007ff` | MAME driver map | Enabled |
| `Cs1xMainCpuHypothesis` | `0x400000–0x4007ff` | CS1x board-map hypothesis | Refused unless caller opts in |

The adapter deliberately does not emulate an H8 CPU, QS300 mailbox, LCD or keyboard controller. It is the narrow peripheral-bus boundary needed before a machine-specific CPU/bus model can be connected. It also does not assume the CS1x address candidate is proven.

The test checks:
- first/last register and out-of-window decoding for the QS300 map;
- refusal of the CS1x hypothesis by default;
- explicit opt-in for the CS1x candidate;
- forwarding of a register write to the SWP00 device.

## Next implementation stages

1. **Compile and run the new host-bus test** in the portable CMake workflow.
2. Add a machine profile containing CPU role, ROM regions, RAM, mailbox and peripheral windows. Keep QS300 and CS1x profiles separate; do not copy QS300's second CPU/mailbox topology into CS1x.
3. Add a QS300 reference harness around the existing SWP00 core. Use the supplied QS300 ROM pair only as a separately labelled Wave ROM candidate; do not silently claim it is a direct CS1x IC20 dump.
4. Extract and validate QS300 voice descriptors from the supplied 1,088-voice database. Use them as QS300-format fixtures; do not reinterpret their parameter offsets as CS1x Performance data.
5. Replace the AU/Standalone sine audition fallback only after a valid sample map, voice zone and register profile are loaded. Until then, the fallback is explicitly a test tone, not CS1x sound.

## Current honest status

This change creates a real, testable bus-adapter layer, but it does **not** yet make the plugin sound like a QS300 or CS1x. The SWP00 engine is present; a trustworthy voice/sample address directory and compatible control descriptors are still needed to make it produce recognizable factory programs.
