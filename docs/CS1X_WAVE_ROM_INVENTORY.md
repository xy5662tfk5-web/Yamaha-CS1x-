# CS1x physical Wave ROM inventory

## Service-manual identities

The June 1996 Yamaha CS1x Service Manual lists two separate waveform ROM devices:

| Logical chip | Yamaha part no. | Part marking | Capacity | Bytes |
|---|---|---|---:|---:|
| Wave ROM 1 | XR709A00 | MX23C3210MC-12 | 32 Mbit | 4,194,304 (4 MiB) |
| Wave ROM 2 | XS291A00 | MSM534021B | 4 Mbit | 524,288 (512 KiB) |
| Total | — | 36 Mbit | 4,718,592 (4.5 MiB) |

The Main ROM is separate and is not part of this Wave ROM set.

## Code

`Cs1xWaveRomSet` holds Wave ROM 1 and Wave ROM 2 as independent physical images. It:

- validates exact expected byte capacity before accepting an image;
- reports physical part marking, expected/actual byte size and CRC32;
- provides per-chip byte reads with independent address bounds;
- rejects truncated, oversized and empty images;
- preserves any previously loaded chip if a replacement image is invalid.

## Important boundary

The CS1x Service Manual pin table confirms that the SWP00 exposes a 24-bit Wave Memory Address Bus (MA0–MA23) and an 8-bit Wave Memory Data Bus (MD0–MD7). The code now records these interface widths. This is a physical-ROM inventory and bounded byte-access layer, **not yet the SWP00 chip-select/address map**. It deliberately does not concatenate Wave ROM 1 and Wave ROM 2, choose a chip-select boundary, reorder bytes, or infer how the H8/SWP00 address lines reach the chips. Those transformations must be recovered from the detailed DM-board schematic, verified dumps and/or CPU firmware traces.

The MSM534021B datasheet specifies a 524,288-word × 8-bit mask ROM, consistent with the service-manual 4-Mbit (512-KiB) Wave ROM 2 capacity. This confirms the chip organization, not the waveform content.

CRC32 is a file-integrity identifier, not proof that a dump is genuine or correctly wired. No original Yamaha ROM content is included in the tests; the tests generate synthetic patterns only to verify sizes and independent address spaces.

## SWP00 address-map and sample-map layer

The repository now contains `Swp00WaveBusMap` and `Awm2SampleMap`. Neither installs a guessed CS1x chip-select mapping. Each physical window must be entered with explicit evidence, and the sample-map validator refuses a sample whose encoded byte span is not covered by eligible bus windows.

## Next reverse-engineering step

Once verified ROM dumps are available, record CRC32/SHA-1/SHA-256 for each physical chip. Compare the CS1x 4 MiB Wave ROM 1 against the MAME MU10 xr709a0.ic11 image (the exact Yamaha part-number match XR709A00, CRC32 4261c0bc, SHA-1 5286b933976f9e3a9ca82523b8d591b616cf9479). The MU50 two-chip region is a secondary cross-check. Only after a physical CS1x dump matches should this candidate be treated as a verified Wave ROM 1 image; then recover the additional 512 KiB Wave ROM 2 placement and the AWM2 sample directory. Only after that should the two byte spaces be mapped into the SWP00's 24-bit read interface.
