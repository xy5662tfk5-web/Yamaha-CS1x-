Yamaha CS1x AU + LD_MegaHook P044 update
============================================

Install
-------
1. Keep CS1x.component, CS1x_Factory_Preset_Bank.bank, CS1x_Factory_Preset_Bank.reference.csv, LD_MegaHook.SYX, 044_LD_MegaHook.voice-reference.csv and this installer in the same folder.
2. Double-click Install-CS1x-AU-LD_MegaHook.command.
3. Restart Logic Pro.
4. In Logic Pro > Settings > Plug-in Manager, select "XYTF: Yamaha CS1x AU Lab",
   then choose Reset & Rescan Selection.

The installer backs up an existing CS1x.component before replacing it.
It does not require sudo.

Installed locations
-------------------
AU:
  ~/Library/Audio/Plug-Ins/Components/CS1x.component

Factory Preset Bank:
  ~/Library/Application Support/Yamaha CS1x/Performances/00_CS1x_Factory_Preset_Bank.bank
User Performance:
  ~/Library/Application Support/Yamaha CS1x/Performances/04_LD_MegaHook.SYX

The AU scans the User Performance directory when each instance initializes. The factory bank contains 128 verified slots; all 896 packets pass checksum validation and all 128 names/active-layer counts match Yamaha's official CS1x Data List. The raw `.bank` file is loaded directly by the runtime without conversion.

The uploaded SysEx is preserved as a checksum-valid seven-packet CS1x P044
Performance and appears as "LD_MegaHook / MegaHook (P044)" in the AU preset
browser. It can be selected and its Common, Effect, Control and four Layer
parameter blocks are loaded into the Performance engine.

Important sound limitation
--------------------------
The four active layers in this SysEx reference voice selectors 63:4, 63:5,
63:6 and 63:7, all at program 44 (one-based CS1x program numbering).
The current MU50 Wave1 reference Runtime does not contain
matching AWM2 voice/sample zones for these selectors. The AU therefore marks
this entry "AWM2 MAP MISSING". Selecting it changes the active Performance
parameters, but it will remain silent until verified sample addresses,
voice zones and SWP00 channel control maps for those voices are added.
No samples or mappings are fabricated by this update.

This package does not replace or modify your RuntimeBundle or Wave ROM files. The AU also expects a valid RuntimeBundle at:\n\n  ~/Library/Application Support/Yamaha CS1x/RuntimeBundle/runtime.ini\n\nThe installer leaves any existing RuntimeBundle untouched. If that folder is absent, the AU cannot activate its Performance engine until a RuntimeBundle is installed.


Verified voice identities
-------------------------
Yamaha CS1x Data List page 12 identifies PGM 44 across the four User Performance
voice banks as MegaHk A, MegaHk B, MegaHk C and MegaHk D:

  Layer 1  Bank 63:4  Program 44  MegaHk A
  Layer 2  Bank 63:5  Program 44  MegaHk B
  Layer 3  Bank 63:6  Program 44  MegaHk C
  Layer 4  Bank 63:7  Program 44  MegaHk D

The accompanying 044_LD_MegaHook.voice-reference.csv preserves this vendor
voice-name/selector reference. It is metadata, not a substitute for the
missing AWM2 sample/voice map or main IC15 ROM.


Factory Preset bank verification
---------------------------------
The bundled factory bank contains 128 Performances (40,576 bytes when expanded).
All 896 SysEx packets have valid Yamaha checksums; all 128 Performance names
and active-layer counts match the Yamaha CS1x Data List Preset Performance List.
Uncompressed SHA-256:
ebbe08e7ad5efac5bead4e9179e033cfd3df7502eecb352c031c8f00b0b96600.

The bank is selectable, but factory AWM2 sample zones and SWP00 control profiles
are not yet complete. Unmapped entries are marked AWM2 MAP MISSING and cannot
produce authentic audio until the correct voice/sample maps are recovered.
The bank payload is recovered from the CS1x Editor 1.2 Preset.bank source and
verified against Yamaha's official Preset list. The separately named
CSPreset.MID Tool Disk file itself has not yet been recovered.
