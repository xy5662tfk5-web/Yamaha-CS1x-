# MU50 H8/3003 firmware disassembly as a SWP00 host reference

The repository now includes a small static disassembler for the user-supplied
MU50 v1.05 program ROM. This opens a path to inspect the CPU-side code that
programs the SWP00 tone generator, without claiming that MU50 firmware is CS1x
firmware.

## Facts that establish the decoding target

- The known input is MU50 v1.05 xr174c0.ic7, 512 KiB, CRC32 902520A4,
  SHA-1 9ca892920598f9fdf08544dac4c0e54e7d46ee3c.
- MAME declares the MU50 host as H8/3003 (H83003) and maps its external SWP00
  register device at 0x400000..0x4007FF.
- H8/3003 hardware documentation states that the core does not support the
  H8/300 normal mode and has 1-MiB or 16-MiB external address modes. Because the
  MU50 driver exposes SWP00 at 0x400000, the 16-MiB mode is required.
- The H8/300H instruction-set decoder is therefore selected in Advanced mode:
  24-bit program addresses and 16-MiB address space.
- The first four normalized ROM bytes are 00 00 8C 7A; the reset-vector target
  is the lower 24 bits, 0x008C7A.
- The tool swaps bytes within each 16-bit firmware word before decoding, as
  documented by MAME's word-swapped ROM declaration and MUTable's firmware
  reader.

## Build and use

See the CLI README at tools/cs1x-h8-disasm/README.md. The tool validates the
exact v1.05 fingerprint, follows recognized control flow from the reset vector,
and writes a plain-text assembly listing. A selected linear range is available
for manual investigation when a conservative CFG walk encounters an
unresolved instruction.

## How this advances the sound-engine work

The MAME SWP00 model exposes the host's sound registers in the
0x400000..0x4007FF device range. We can now identify candidate H8 routines
and call chains that configure the sample stream, pitch, AEG/FEG/LFO, sends,
pan, MEG and key-on operations. The next reverse-engineering pass should:

1. Identify routines that access the SWP00 address window or the H8 host bus
   controller's external-device mapping.
2. Separate generic MIDI/part processing from the low-level per-voice setup
   routines.
3. Trace bank/program/element selection into sample start, loop, format and
   pitch register fields.
4. Trace Performance filter, LFO, pitch and amplitude parameters into the
   channel control registers and determine the scaling curves.
5. Record each result with ROM version, code address, caller/callee evidence,
   input fields and resulting register bytes. Keep unknown paths explicitly
   unresolved.

The tool itself is static. It does not emulate CPU execution or report observed
runtime writes. Direct branch/call references are useful leads, but indirect
calls, data tables and memory writes through calculated pointers still require
manual tracing or a later instrumented CPU run. A guessed address reference
must never be promoted to a verified conversion.

## CPU-model boundary

The MU50 host is H8/3003; CS1x hardware documentation identifies an H8/3002
host. They are closely related H8/300H family processors, but this does not
prove identical firmware, memory mapping, interrupt setup, bus width or
software behavior. The MU50 findings are cross-model reference evidence only.
