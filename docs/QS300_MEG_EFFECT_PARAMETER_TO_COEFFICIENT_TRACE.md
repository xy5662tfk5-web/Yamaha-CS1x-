# QS300 effect parameter → SWP00 MEG trace (static H8/3002)

**Source identity:** supplied QS300 SubCPU ROM `xq056e0.ic09`, 512 KiB, CRC32 `FF0ED0F9`, SHA-1 `be80b5e7c701db708e435c2c825d562cf20a284e`. The bytes below are from the generic H8/3002 disassembler in word-swapped mode, matching MAME's `ROM_LOAD16_WORD_SWAP`.

This is a QS300 host-firmware path. It is not the CS1x IC15 firmware and is not evidence that the QS300 effect type codes map one-to-one to CS1x/XG effect names.

## 1. High-level dispatch into the parameter handlers

The part/effect update path begins at `0x02886A`. It reads the current effect-state pointer from RAM `0x60FDB2`, selects a part parameter record from the base `0x60C5AE` using a `0x120`-byte stride, and calls `0x028DAC`. That helper compares part-record bytes at offsets `0x69` and `0x6B` with the current global working values at `0x600364` and `0x600367`; it copies changed bytes and returns a non-zero change marker when either value changes. On a changed state, the caller enters the slot-B update path at `0x02895A`; when unchanged, it enters the smoothing continuation at `0x02895E` using the current target in `0x600371`.

The two effect-slot dispatchers use selector bytes stored in that part/state record:

| State record | Selector byte | Shared parameter workspace |
|---|---:|---:|
| Effect slot A | `ER5 + 0x2A` | `0x6002A4` |
| Effect slot B | `ER5 + 0x12` | `0x6002A4` |

The depth target helper at `0x0289F4` calculates a target from record bytes `ER5+0x46..0x4A` and global working bytes `0x600364..0x600368`, then stores the target at `0x600371`. The dispatchers at `0x0288C0` and `0x02895A` move the current value in `0x600370` one step toward that target on each update. The current smoothed byte is then used as the input value for the selected effect handler.

At `0x0288FE` and `0x028998`, selector byte `0x45` ('E') branches to `0x028AEE`. At `0x028916` and `0x0289B0`, selector byte `0x46` ('F') branches to `0x028B34`. The ASCII interpretation is only a readable rendering of the raw selector bytes; no Yamaha algorithm name is inferred.

Both handlers:
1. read workspace byte `0x6002A5`;
2. add it to the current smoothed value at `0x600370` using `0x028D12`, which clamps the signed sum to 0..127;
3. call `0x01F56E` with the ROM table pointer `0x72F71`;
4. then prepare and commit algorithm-specific MEG constant groups.

## 2. The 128-word scalar lookup table

`0x01F56E` indexes the 128-word big-endian table at ROM `0x6E6D4`. The caller's 7-bit value selects one entry, which is written to QS300 coefficient RAM at:

```text
RAM address = 0x600064 + 2 * 0x77
SWP00 constant register = 0x200 + 2 * 0x77 = 0x2EE
```

The ROM byte at `0x72F71` is `0x77`, selecting that coefficient-RAM index. The full 128 values are extracted by `tools/extract_qs300_meg_effect_parameter_maps.py`. The table is monotonic and spans `0x0000` through `0x0376`; it is not a simple linear 0..127 scale.

Selected entries:

| Input | LUT word | Input | LUT word |
|---:|---:|---:|---:|
| 0 | 0x0000 | 64 | 0x01C0 |
| 1 | 0x0008 | 80 | 0x01E8 |
| 15 | 0x0078 | 96 | 0x0264 |
| 16 | 0x00C0 | 112 | 0x02E8 |
| 32 | 0x0140 | 127 | 0x0376 |

## 3. Type E (selector 0x45): four four-word coefficient groups

Handler `0x028AEE` calls `0x01FD02` with four four-byte ROM tables:

| Group | ROM address | MEG constant indices |
|---|---:|---|
| 1 | 0x72F97 | 0x72, 0x71, 0x6F, 0x73 |
| 2 | 0x72F9B | 0x7C, 0x7B, 0x7A, 0x7D |
| 3 | 0x72F9F | 0x8B, 0x8A, 0x89, 0x8C |
| 4 | 0x72FA3 | 0x90, 0x8F, 0x8E, 0x91 |

For each group, `0x01FD02` writes four calculated words into coefficient RAM and then invokes `0x0277A6` to commit those four indices to SWP00. The first three groups use the generic branch. The fourth group has a dedicated branch because the routine compares its pointer against `0x72FA3`.

Static arithmetic recovered from `0x01FD02`:

- Generic branch: derive `v = ((base & 0x007F) >> 1) | (base & 0x0380)` from coefficient RAM `base = RAM[0x77]`; use `v` for the first two group slots; write `0x0100` and `0x03C0` to slots three and four.
- Special group 4: slot one receives the unmodified base; slot two receives a bounded value formed from the upper `0x0380` region plus the lower `0x007F` bits; slots three and four receive `0x0100` and `0x03C0`.

The last special branch's destination writes are gated by `0x028DE0` while RAM flag `0x600349` is non-zero.

## 4. Type F (selector 0x46): two four-word coefficient groups

Handler `0x028B34` calls `0x01F980` for group 1 (`0x72F97`) and group 2 (`0x72F9B`). It does not call groups 3 or 4 in this path.

For the normal pointer branch, `0x01F980`:
- copies the base coefficient from RAM index `0x77` to group slots one and two;
- derives slot three by arithmetic right shift of the base by four, clamps it to at most 10, then adds `0x00F5`;
- sets slot four to `0x03C0`;
- commits the four indices through `0x0277A6`.

`0x01F980` also contains a separate initialization path when its R0L argument is zero, and a special `0x72FA3` pointer path that calculates a variable second slot using other coefficient-RAM entries. Those are not called by the two normal group invocations observed in `0x028B34`.

## 5. Replaying the statically decoded coefficient arithmetic

The extractor can optionally replay only the arithmetic visible in `0x01FD02` and `0x01F980` for a known post-clamp input value:

```sh
python3 tools/extract_qs300_meg_effect_parameter_maps.py /path/to/qs300.zip \
  --parameter-value 127 \
  --json-out qs300-meg-parameter-127.json
```

For scalar LUT entry 127 in the supplied QS300 ROM, the base coefficient is `0x0376`. The resulting partial groups are:

| Handler | Group | Four 16-bit coefficient words |
|---|---|---|
| E / `0x01FD02` | 1, 2, 3 | `0x033B, 0x033B, 0x0100, 0x03C0` |
| E / `0x01FD02` | 4 (special) | `0x0376, 0x037F, 0x0100, 0x03C0` |
| F / `0x01F980` | 1, 2 | `0x0376, 0x0376, 0x00FF, 0x03C0` |

The CLI joins those words to the ROM-derived destination index list, so the output includes each SWP00 constant address. This is **not** full firmware execution: the input is supplied after the `0x028D12` clamp, and it does not emulate the per-part state machine or populate the other MEG coefficient/offset registers.

## 6. Actual SWP00 commit mechanism

The host path has a useful separation:

- `0x0277A6` reads each selected 16-bit coefficient from `0x600064 + 2 * index`;
- `0x02769E` writes the high and low bytes to consecutive SWP00 host addresses;
- `0x027676` writes each byte to the QS300 subCPU SWP00 window at `0x200000 + offset`;
- `0x028DE0` checks the runtime write-gate flag `0x600349` before storing coefficient-RAM words.

QS300's host-side SWP00 map is `0x200000..0x2007FF`; do not copy that CPU address into the CS1x single-H8 model. The chip-level register offsets remain common, but the host bus adapter is model-specific.

## 7. What this provides—and what remains missing

Now mechanically extracted:
- the 128-value scalar parameter LUT;
- the coefficient RAM index `0x77` and its SWP00 constant address `0x2EE`;
- all four coefficient index groups used by selector E;
- the first two groups used by selector F;
- the static H8 handlers, call sites, clamp, coefficient preparation, and byte-commit helper addresses.

Still not extracted:
- live QS300 RAM values and the complete final coefficient image for an actual effect preset;
- all model-specific runtime flags and the full initialization order;
- a dynamic bus-write capture from a real QS300 or validated execution trace.

Therefore this report is a verified *static parameter-to-coefficient path*, not a ready-to-install native MEG image. The existing CS1x runtime must keep its DumpVerified-only MEG profile guard. QS300 effect codes E/F must not be renamed as CS1x XG effects without a CS1x IC15 or hardware capture.

## 8. Reproduction

```sh
python3 tools/extract_qs300_meg_effect_parameter_maps.py /path/to/qs300.zip \
  --json-out qs300-meg-effect-parameter-maps.json
python3 -m unittest discover -s tools \
  -p 'test_extract_qs300_meg_effect_parameter_maps.py' -v
```


## 8. Yamaha's documented effect names versus internal H8 selector bytes

Yamaha's official [QS300 Sound Lists and MIDI Data supplement](https://data.yamaha.com/files/download/other_assets/6/320956/QS300E2.pdf) documents separate Reverb, Chorus and Variation type lists. The Variation list includes delay, early-reflection, gate/reverse-gate reverb, chorus/celeste/flanger, symphonic, rotary speaker, tremolo, auto-pan, phaser, distortion/overdrive, EQ, auto-wah and THRU. The user-facing Song/Multi manual also distinguishes the global Reverb and Chorus effects from the selectable Variation processor.

This documentation is useful for identifying valid QS300 effect-state values and future test cases. However, this trace has only established the H8 handler branches selected by raw internal bytes `0x45` and `0x46`. It has **not** proven that either byte is a Yamaha Variation Type number or which named Reverb/Chorus/Variation algorithm it selects. Keep these raw selector values unnamed until the conversion from the SysEx effect-type fields to `ER5+0x2A` / `ER5+0x12` has been traced.

The official preset list is another source of future controlled examples: e.g. `Mega Hook` uses CrossDelay, `Rave Hook` uses GateReverb, and `Romantic` uses Rev Hall 1. Those preset names do not, by themselves, identify the H8 internal E/F handlers.
