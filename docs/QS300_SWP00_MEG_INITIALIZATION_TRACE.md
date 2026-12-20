# QS300 SWP00 MEG initialization and effect-profile trace

**Evidence:** static H8/3002 disassembly of the supplied QS300 SubCPU ROM xq056e0.ic09, cross-checked against the SWP00 register map in MAME. This is a QS300 host-firmware trace, not a CS1x runtime capture.

## 1. Key distinction: MEG constants are not AWM2 voice registers

The SWP00 exposes two distinct DSP-related register windows:

- MEG offset words: 0x180–0x1FF, addressed as 0x180 + 2 × index.
- MEG constant words: 0x200–0x37F, addressed as 0x200 + 2 × index.

The QS300 host firmware routines described below populate these MEG windows for effect processing. They are not the per-channel AWM2 voice registers 0x20–0x37, and they do not describe a sample's Wave Number, address, pitch, envelope or key range.

MAME's SWP00 register decoder documents the same split: 0x180–0x1FF goes to the MEG offset RAM and 0x200–0x37F goes to the MEG constant RAM. Source: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp

## 2. Two generic table writers

### MEG constants — routine 0x027732

The routine receives a count in R0L and a ROM table pointer in ER1. For each selected byte index it reads a 16-bit coefficient from QS300 SubCPU RAM at 0x600064 + 2 × index and writes the word to SWP00 offset 0x200 + 2 × index.

A mode/state gate at RAM address 0x600043 can suppress the operation.

**Meaning:** the ROM table specifies *which constant-register indices* should be committed. The coefficient values themselves are runtime data in RAM; they are not embedded in these index bytes. The read-only extractor therefore reports register indices but deliberately does not invent the 16-bit values.

### MEG offsets — routine 0x027908

This routine also iterates a ROM byte table. Each entry selects a destination offset-register index, written at SWP00 offset 0x180 + 2 × index. The value is assembled from QS300 runtime RAM values and an indexed adjustment table; a selector table at 0x38C48 chooses between the relevant runtime sources.

Again, the ROM table is an index list, not a complete set of final 16-bit effect coefficients.

### Global MEG control — routine 0x027F7A

This helper composes a byte from QS300 runtime state at 0x600042 and 0x60004C and writes it to SWP00 global register 0x04. The exact bits are preserved as host-firmware behavior; this note does not rename the value as a CS1x effect mode.

## 3. Effect-profile dispatcher at 0x027FF2

The dispatcher selects one of three profile branches, or a fallback branch. The statically decoded ROM tables are:

| Branch | Offset-index table | Entries | Constant-index table | Entries | Additional action |
|---|---:|---:|---:|---:|---|
| 0 | 0x72E39 | 27 | 0x72E0C | 45 | — |
| 1 | 0x72E70 | 10 | 0x72E54 | 28 | — |
| 2 | 0x72EC9 | 27 | 0x72E7A | 79 | Writes global MEG control register 0x04 |
| fallback | — | — | 0x72EE4 | 23 | — |

These are **register-index maps**. The 16-bit coefficient values and several offset terms are populated or calculated in QS300 SubCPU RAM before the helpers commit them.

A particularly useful structural result is branch 2: its 79 constant-register indices are the contiguous range 0x6D–0xBB (decimal 109–187). MAME's SWP00 source describes the variation-processing segment as living roughly in MEG program addresses 109–191. This is a strong structural match for the QS300 branch-2 table, but it does not prove that a CS1x selects the same branch or uses the same coefficient values.

## 4. MEG initialization / clear paths

- Routine 0x01A01E walks the 79-byte table at ROM offset 0x72E7A and writes zero to each corresponding constant register at 0x200 + 2 × index. This clears the same constant-index set used by the branch-2 dispatcher.
- Routines 0x0282F0 and 0x0283DE each write zero to constant offsets 0x222, 0x224, 0x226, 0x228 and 0x22A, then clear related QS300 RAM bookkeeping words. These are MEG constants, not sample-pitch or channel-voice fields.

## 5. Reproducible extraction

The repository now contains a read-only metadata extractor:

```sh
python3 tools/extract_qs300_meg_tables.py /path/to/qs300.zip \
  --json-out qs300-meg-tables.json
```

It accepts the MAME QS300 ZIP or the raw xq056e0.ic09 file, checks the size/CRC32/SHA-1, performs the documented 16-bit word swap in memory, and reports:
- the four profile branches;
- raw register-index lists and their SWP00 offsets;
- the routines that consume those tables;
- an explicit warning that runtime coefficient values are not extracted.

Unit tests cover the table counts, index bounds, register-address arithmetic and duplicate rejection. No ROM bytes or coefficient payloads are written to the repository.

## 6. What can and cannot be reused for CS1x

**Reusable at the SWP00 device level:**
- the MEG address/constant window distinction;
- the generic 16-bit register commit pattern;
- the existence of a host-controlled MEG initialization and profile-table mechanism;
- the register-index ranges that can be used as diagnostics when inspecting other SWP00 host firmware.

**Not reusable without additional evidence:**
- QS300 branch 0/1/2 selection semantics;
- QS300 effect coefficient values and offset calculations;
- QS300 RAM layout and state flags;
- QS300 effect presets as CS1x Performance effects.

The correct next comparison is to locate equivalent MEG init/commit routines in a verified CS1x IC15 dump (or capture CS1x SWP00 writes). Until then, the current CS1x experimental runtime should keep its deliberately minimal dry-path coefficient setup rather than silently load a QS300 effect profile.

## Sources

- MAME QS300 CPU maps and ROM declaration: https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymqs300.cpp
- MAME SWP00 MEG register map and processing structure: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp
- QS300 supplied SubCPU ROM identity: xq056e0.ic09, CRC32 FF0ED0F9, SHA-1 be80b5e7c701db708e435c2c825d562cf20a284e.
