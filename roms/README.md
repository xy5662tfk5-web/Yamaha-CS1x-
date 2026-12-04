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

## MU10 firmware-table reference

The MU10 AWM2 table parser accepts the local MAME `mu10.zip` directly and reads only the unique 512-KiB `xs289a0.ic07` System ROM member. It does not extract or write ROM bytes. The Wave ROM member `xr709a0.ic11` is not used as firmware input.

```sh
python3 tools/mu10_reference_parser.py /path/to/mu10.zip \
  --json-report ./mu10-awm2-reference.json
```

The tool records hashes and checks them against the MAME reference fingerprint; no ROM data is added to Git.

### MU10 descriptor-to-Wave-ROM sample-span check

Use one local MAME archive for both inputs; each member is read in memory and neither is extracted:

```sh
python3 tools/mu10_reference_parser.py /path/to/mu10.zip \
  --wave-rom1 /path/to/mu10.zip \
  --json-report ./mu10-awm2-reference.json
```

The optional check calculates per-candidate byte-span hashes against `xr709a0.ic11`. The report contains metadata and hashes only, never copied ROM data.

## Wave ROM 1 reference comparison

CS1x Wave ROM 1 is Yamaha part XR709A00. MAME's MU10 ROM set catalogues a 4 MiB image named `xr709a0.ic11` with CRC32 `4261c0bc` and SHA-1 `5286b933976f9e3a9ca82523b8d591b616cf9479`. The MU10 Service Manual independently identifies IC11 as the same XR709A00 / MX23C3210MC-12 WAVE ROM. The archive is a strong reference candidate, not yet a verified physical CS1x dump.

The comparison utility accepts either the extracted raw `xr709a0.ic11` file or the complete `mu10.zip` archive. For a ZIP, it reads the unique `xr709a0.ic11` member directly without extracting it:

    python3 tools/compare_cs1x_wave1_reference.py --wave1 /path/to/CS1x_Wave1.bin --reference /path/to/mu10.zip --wave2 /path/to/CS1x_Wave2.bin

To search Wave ROM 2 as a possible exact subimage of the MU10 4 MiB reference without a Wave ROM 1 dump:

    python3 tools/compare_cs1x_wave1_reference.py --wave2 /path/to/CS1x_Wave2.bin --reference /path/to/mu10.zip

The MU10 archive also contains `xs289a0.ic07`, a 512 KiB system ROM. It is **not** CS1x Wave ROM 2 and must not be substituted for IC21 (`XS291A00 / MSM534021B`).

The tool does not download or redistribute ROM data. It reports hashes, exact byte identity and difference ranges; it never modifies the original images. See [the full Wave ROM reference note](../docs/CS1X_WAVE1_MU10_REFERENCE.md) for source details and the CS2x comparison lead.

## Machine-readable audit report

The physical ROM audit can also write a JSON report containing the measured
file size, CRC32, SHA-1 and SHA-256, the selected chip profile, and any
reference comparison result. The JSON report stores only the input filename,
not the ROM contents. It refuses to overwrite the source image.

For Wave ROM 1:

    python3 tools/rom_audit.py ./wave1.bin --cs1x-chip wave1 \
      --compare-mu10-wave1-candidate --json-report ./wave1-audit.json

For Wave ROM 2:

    python3 tools/rom_audit.py ./wave2.bin --cs1x-chip wave2 \
      --json-report ./wave2-audit.json

A passing size check is not proof of chip identity or CS1x board provenance.
Keep board revision, IC reference, chip marking, dump tool/read mode and
transformation history in a separate provenance record.

The runtime bundle V2 manifest also requires the CRC32 printed by this tool
for each physical ROM:

    wave_rom_1_crc32=0x<CRC32 from Wave ROM 1 audit>
    wave_rom_2_crc32=0x<CRC32 from Wave ROM 2 audit>

The loader compares those values with the bytes it actually reads. This catches
an accidental ROM swap or changed file between audit and launch. CRC32 is an
integrity fingerprint for this purpose, not a cryptographic authenticity proof.

