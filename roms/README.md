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

## Wave ROM 1 reference comparison

CS1x Wave ROM 1 is Yamaha part XR709A00. The candidate file in the Library is byte-identical to the two MAME MU50 Wave ROM members concatenated in order (`xq057c0.ic18` + `xq058c0.ic19`) and to the 4 MiB MAME MU10 `xr709a0.ic11` image: CRC32 `4261C0BC`, SHA-1 `5286b933976f9e3a9ca82523b8d591b616cf9479`, SHA-256 `9756a9371d3c057b6fd7e1d6716c5e31fac9515356d056ab1ce651306a53ace9`. This is a high-confidence IC20 content candidate, not a physical CS1x IC20 readback. Use the comparison utility after creating your own local dump:

    python3 tools/compare_cs1x_wave1_reference.py --wave1 /path/to/CS1x_Wave1.bin --reference /path/to/MU10_xr709a0.ic11 --wave2 /path/to/CS1x_Wave2.bin

To search Wave ROM 2 as a possible exact subimage of the MU10 reference without a Wave ROM 1 dump:

    python3 tools/compare_cs1x_wave1_reference.py --wave2 /path/to/CS1x_Wave2.bin --reference /path/to/MU10_xr709a0.ic11

The tool does not download or redistribute ROM data. It reports hashes and byte-difference ranges; it never modifies the original images.

## Wave ROM 2 (IC21) profile check

The audit also checks the content profile of a 512-KiB Wave ROM 2 image. It reports byte distribution, distinct values, Shannon entropy and common fill bytes. A file consisting entirely of 0xFF or 0x00 is marked as a suspected placeholder; size validity alone must not be treated as evidence of a real ROM read. A non-uniform image is not automatically verified—retain the chip marking, board revision, read method and independent hashes.

The OKI MSM534021B is described by the available datasheet record as 524,288 × 8 bits, single 5.0-V supply and TTL-compatible. This confirms its logical width and capacity, but not the IC21 package pinout or CS1x board address wiring. See [CS1X_WAVE2_MSM534021B_DOSSIER.md](../docs/CS1X_WAVE2_MSM534021B_DOSSIER.md).
## C++ ROM inventory warning

The C++ `Cs1xWaveRomSet::audit()` now reports distinct byte values, zero/FF counts and a uniform-fill placeholder warning for each loaded physical ROM. This warning does not prevent loading, because raw images may still need diagnosis; it prevents a size-correct all-FF file from looking like an ordinary ROM inventory entry.