# CS1x research — H8 host firmware disassembler

This command-line tool disassembles the MU50 v1.05 H8 program ROM as a
cross-model reference for the CS1x's SWP00 host/control path. It does not
disassemble CS1x firmware and does not claim that MU50 host code is identical
to the CS1x H8/3002 code.

## Input policy

The tool accepts only the 512-KiB xr174c0.ic7 image with the known MU50 v1.05
fingerprint (CRC32 902520A4, SHA-1
9ca892920598f9fdf08544dac4c0e54e7d46ee3c). It byte-swaps each 16-bit ROM word
before decoding, matching the H8 word order used by MAME's ROM_LOAD16_WORD_SWAP
and the MUTable v1.05 firmware reader. It does not write, patch or redistribute
the supplied firmware bytes.

The H8/3003 does not support H8/300 normal mode. MAME models it as an H8/300H
core, and the MU50 driver maps SWP00 at 0x400000..0x4007FF, which requires
the 16-MiB address mode. The disassembler therefore uses H8_300H / Advanced.
The external bus width mode is deliberately not inferred by the disassembler:
it does not change H8 instruction decoding.

## Build on Intel macOS or Linux

Rust stable is required. From the repository root:

    cargo test --manifest-path tools/cs1x-h8-disasm/Cargo.toml
    cargo build --release --manifest-path tools/cs1x-h8-disasm/Cargo.toml

The release binary is:

    tools/cs1x-h8-disasm/target/release/cs1x-h8-firmware-disasm

## Run

Extract xr174c0.ic7 from your legally obtained MU50 archive, then run:

    tools/cs1x-h8-disasm/target/release/cs1x-h8-firmware-disasm \
      --firmware /path/to/xr174c0.ic7 \
      --output mu50-v105-reset.asm

By default it reads the 24-bit reset vector at image offset zero and performs
a conservative control-flow walk from that entry. The output includes the
instruction bytes, Renesas-style assembly and resolved direct branch/call
references where supported by the decoder.

To inspect a specific region manually:

    tools/cs1x-h8-disasm/target/release/cs1x-h8-firmware-disasm \
      --firmware /path/to/xr174c0.ic7 \
      --range 0x8C7A:0x9200 \
      --output mu50-v105-region.asm

The range mode is a linear decode and may run through embedded data. The
output marks unrecognized words and valid-length instructions whose semantic
formatting is not implemented. Prefer the default control-flow walk for code
boundaries.

## Fidelity boundary

This is static disassembly, not a dynamic execution trace. It resolves direct
control-flow edges; it does not know runtime register values, DMA transfers,
indirect call targets or the contents of memory-mapped SWP00 registers. A string
or an absolute address constant near 0x400000 is not by itself proof that a
specific voice parameter is written. Use the disassembly to locate candidate
host routines, then validate the full call/data flow before converting any
Performance parameter into a DumpVerified SWP00 profile.

The MU50 and CS1x use different host CPU models/program ROMs. Any register
conversion found here is a comparison lead only until confirmed against CS1x
firmware or a controlled real-device capture.

## Expand the direct-call graph

To create a local static call graph and search for subroutines that reference the SWP00 memory window:

    python3 tools/h8_callgraph.py \
      --disassembler tools/cs1x-h8-disasm/target/release/cs1x-h8-firmware-disasm \
      --firmware /path/to/xr174c0.ic7 \
      --entry 0x8C7A \
      --assembly mu50-v105-callgraph.asm \
      --summary mu50-v105-callgraph.json

The script follows only direct in-ROM calls reported by the decoder. Computed calls, unresolved branches and runtime register values remain unresolved. Large assembly and JSON outputs are local analysis files and must not be committed with ROM contents.


## CS1x IC15 H8/3002 main ROM (generic profile)

The Yamaha CS1x service manual identifies IC15 as the 8-Mbit (1-MiB) main program ROM and the host CPU as H8/3002. The repository does not currently contain a verified IC15 firmware dump. When a dump from the user's own instrument is available, the generic H8/300H profile can inspect it without pretending it is MU50 firmware:

    tools/cs1x-h8-disasm/target/release/cs1x-h8-firmware-disasm \
      --firmware /path/to/CS1x_IC15.bin \
      --generic-h8-3002 \
      --expected-size 0x100000 \
      --word-order swap \
      --output cs1x-ic15-main.asm

The generic profile checks the image length, even word alignment and 24-bit H8/300H decoder limit, and records its actual CRC32/SHA-1 in the disassembly header. The explicit `--generic-h8-3002` name identifies the CS1x host CPU; `--generic-h8-300h` remains a backwards-compatible alias for older scripts. It intentionally does not enforce a ROM fingerprint that has not yet been established. If the reset vector looks invalid, try `--word-order raw`; an explicit `--entry ADDRESS` or `--range START:END` can also be used for controlled experiments. Both word-order variants should be kept and compared before interpreting code.

This is a decoder preparation step only: it has not been run against a physical CS1x IC15 image yet, and H8/300H advanced-mode decoding must still be confirmed against that dump.
