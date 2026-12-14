# CS1x Performance Portamento — controlled SysEx capture procedure

## Evidence from the two Yamaha documents

### Owner's Manual behavior

The Owner's Manual states that Performance PORTA has two parameters: SWITCH and TIME. It says values can be set for each Layer; SWITCH is individually on/off for each Layer, while TIME is shared across all Layers. The documented Time range is 0–127.

Owner's Manual, printed p.26: https://thesnowfields.com/manuals/yamaha_cs1x_owners_manual.pdf

### Native Data List parameter representation

The official Yamaha Data List gives the following saved Current Performance blocks:

| Block | Address | Payload size | Portamento fields |
|---|---|---:|---|
| Current Performance Common Controller | `60 00 50` | `0x09` | Payload offset `0x07` = Portamento Switch; `0x08` = Portamento Time |
| Current Performance Layer 1–4 | `60 0L 00` | `0x29` per layer | No Portamento field is listed in Table 2-4 |
| User Performance Common Controller | `70 pp 50` | `0x09` | Same common switch/time offsets |
| User Performance Layer 1–4 | `71 pp 00` through `74 pp 00` | `0x29` per layer | No Portamento field is listed in Table 2-6 |

Data List Table 2-3 identifies the one-byte Common Controller fields at offsets `0x57` and `0x58` as Portamento Switch and Portamento Time. Table 2-4 lists every byte from offsets `0x00` through `0x28` in the Current Performance Layer payload; it does not name a Layer Portamento Switch. Table 2-6 gives the corresponding User Performance Layer structure.

Official Yamaha Data List:
https://data.yamaha.com/files/download/other_assets/9/318059/CS1xE2.pdf

Relevant sections: MIDI Data Table 2-1 (base addresses), 2-3 (Current Performance Common Controller), 2-4 (Current Performance Layer), 2-5 (User Performance Common), 2-6 (User Performance Layer).

### A second, separate clue: controller reset defaults

The MIDI Data Format's Reset All Controllers table sets Portamento Switch to **Off in Multi Mode** but **On in Performance Mode**. This is a received MIDI controller state, not the saved `0x57` Common Controller data byte. It may explain part of the real-time Performance behavior, but it does not by itself identify the saved per-Layer switch.

Data List, Reset All Controllers table, printed p.19: same official Data List PDF.

## What is proven and what is still unknown

- Proven: the user interface exposes one Portamento Switch per Layer and one shared Time value.
- Proven: the documented native Performance common controller block has one `0x57` Switch byte and one `0x58` Time byte.
- Proven: the documented 41-byte layer payload tables do not name a Portamento field.
- Proven: MIDI Reset All Controllers uses different CC65 defaults in Multi and Performance modes.
- Unknown: whether the layer switch is sent/stored in a non-documented per-layer parameter block, encoded in another message, reflected only in a live controller path, or omitted from the documented 1Perf save dump.
- Do not copy XG Multi Part addresses `nn 67/68` into Performance. Those are different parameter families.

## Exact capture experiment

Use a physical CS1x and a MIDI/SysEx recorder capable of saving raw `.syx` byte streams. Keep Device Number matched between the CS1x and the recorder.

1. Enter Performance Mode and select a User Performance which has at least two active Layers.
2. Select Layer 1. Record the current PORTA SWITCH value and the shared PORTA TIME value from the panel.
3. In Utility > MIDI > BULK DUMP, send `1Perf` (not `all`) and save the raw SysEx as `porta-layer1-before.syx`.
4. Change **only** Layer 1 PORTA SWITCH. Do not change PORTA TIME, voice assignment, key/velocity limits, effects, or any other parameter.
5. Send another `1Perf` dump and save as `porta-layer1-after.syx`.
6. Repeat the same before/after pair independently for Layer 2, Layer 3 and Layer 4. Keep the same Performance slot and all other values identical.
7. As a control experiment, restore the Layer Switch and change only the common PORTA TIME. Capture a separate pair to confirm that only the common `0x58` field changes.
8. Finally compare Current Performance edit-buffer dumps and stored User Performance dumps if available. This helps distinguish live controller state from serialized Performance memory.

The Owner's Manual says `1Perf` sends the selected Preset or User Performance. Its Utility > MIDI page also states that `all` sends all User Performance data and System data. A one-Performance dump is therefore the cleanest first experiment.

Owner's Manual, BULK DUMP instructions, printed p.42: https://thesnowfields.com/manuals/yamaha_cs1x_owners_manual.pdf

## Run the repository comparison tool

```sh
python3 tools/compare_cs1x_performance_portamento.py porta-layer1-before.syx porta-layer1-after.syx --json porta-layer1-diff.json
```

The tool:
- Splits concatenated `F0...F7` messages and validates Yamaha CS1x packet framing, byte count and checksum.
- Matches blocks by their three-byte native address.
- Calls out changes to the documented common `0x57` Switch and `0x58` Time bytes.
- Lists every changed byte in each 41-byte Layer payload with its documented Data List name.
- Detects candidate per-Layer controller blocks at addresses like `60 01 50` or `71 pp 50`, but explicitly labels them undocumented candidates.
- Refuses to infer a field meaning from one uncontrolled diff.

## Public sample-data lead

SysexDB lists several CS1x single-patch `.syx` uploads (e.g. `distdrum.syx`, `cookkit.syx`, `coldbrth.syx`, `buzz.syx`, `bubblens.syx`, `breathe.syx`, `bangin2.syx`, `909eqd.syx`). The public catalog shows headers beginning with Current Performance Common data, but the FileProvider download links redirect to login. These entries were not downloaded or decoded during this research pass; they are leads, not verified captures.

Catalog: https://www.sysexdb.com/yamaha/cs1x

## Production implementation rule

Do not enable Performance Mode Portamento from `PerformanceCommon::portamentoSwitch` for all four layers. Do not assign an undocumented Layer byte. First correlate a repeatable per-layer switch-only capture difference across all four layers, then add a named decoder field and regression fixtures sourced from the raw captures. Shared Time may be connected to the existing frame-ramp engine only after its value-to-frame mapping has dump-verified calibration provenance.