# CS1x physical Wave ROM inventory

## Service-manual identities

The June 1996 Yamaha CS1x Service Manual lists two separate waveform ROM devices:

| Logical chip | Part marking | Capacity | Bytes |
|---|---|---:|---:|
| Wave ROM 1 | MX23C3210MC-12 | 32 Mbit | 4,194,304 (4 MiB) |
| Wave ROM 2 | MSM534021B | 4 Mbit | 524,288 (512 KiB) |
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

This is a physical-ROM inventory and bounded byte-access layer, **not yet the SWP00 bus map**. It deliberately does not concatenate Wave ROM 1 and Wave ROM 2, choose a chip-select boundary, reorder bytes, or infer how the H8/SWP00 address lines reach the chips. Those transformations must be recovered from the service schematic, verified dumps and/or CPU firmware traces.

CRC32 is a file-integrity identifier, not proof that a dump is genuine or correctly wired. No original Yamaha ROM content is included in the tests; the tests generate synthetic patterns only to verify sizes and independent address spaces.

## Next reverse-engineering step

Once verified ROM dumps are available, record CRC32/SHA-1/SHA-256 for each physical chip, compare the MU50 4 MiB candidate against Wave ROM 1, then recover the address translation and the actual AWM2 sample directory. Only after that should the two byte spaces be mapped into the SWP00's 24-bit read interface.
