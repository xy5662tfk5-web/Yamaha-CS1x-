# Local ROM images

Place only dumps you are legally authorized to possess/use in this directory.
Binary images are ignored by Git by default. Do not commit or publish Yamaha ROM contents.

For the CS1x waveform chips, keep two separate files (do not concatenate them):
- Wave ROM 1: `MX23C3210MC-12`, exactly 4,194,304 bytes (4 MiB)
- Wave ROM 2: `MSM534021B`, exactly 524,288 bytes (512 KiB)

The C++ `Cs1xWaveRomSet` inventory reads the two files independently and rejects any
size mismatch. It does not yet map their address spaces onto SWP00. For each image,
record the exact chip marking, board revision, dump method, byte size, CRC32, SHA-1
and SHA-256 in `../docs/ROM_MANIFEST.md`. A matching filename is not proof
of identity. Preserve original raw dumps; perform byte swapping/deinterleaving on copies.
