# MU10 / MU50 cross-model reference for CS1x reverse engineering

This note records structural clues from the public TaleTN/MUTable source. It is not a recovered CS1x firmware map and does not authorize copying MU10/MU50 numeric offsets into the CS1x parser.

## ROM identities

| Module | Socket / file | Function | Part / capacity | Relevance to CS1x |
|---|---|---|---|---|
| MU10 | IC11 xr709a0.ic11 | Wave ROM 1 | XR709A0 / MX23C3210MC-12, 32 Mbit (4 MiB) | Same physical part as CS1x Wave ROM 1 XR709A00 |
| MU10 | IC7 xs289a0.ic07 | Program firmware | XS289A0, 4 Mbit (512 KiB) | Not a Wave ROM; not the CS1x Wave ROM 2 XS291A00 |
| MU50 | IC18 xq057c0.ic18 | Wave ROM 1 | XQ057C0, 16 Mbit (2 MiB) | Structural/sample-format reference only |
| MU50 | IC19 xq058c0.ic19 | Wave ROM 2 | XQ058C0, 16 Mbit (2 MiB) | Not a direct CS1x Wave ROM 2 candidate |

MUTable's MU10 source lists Wave ROM 1 SHA-1 5286b933976f9e3a9ca82523b8d591b616cf9479 and candidate CRC32 4261c0bc. This is the same physical mask-ROM type as CS1x Wave ROM 1. Matching both fingerprints proves that a user file has the same bytes as that MU10 reference image; it does not prove the image was dumped from a physical CS1x. The MU10 second ROM listed in the source is its program firmware, not its Wave ROM.

MUTable's MU50 source lists two separate 16-Mbit waveform ROMs. Their 2-MiB capacities rule them out as direct candidates for CS1x Wave ROM 2.

## MU10 firmware table layout (model-specific only)

The MUTable mu10.cpp parser reads a 512-KiB MU10 program ROM and uses these offsets/counts:

| Table | Offset | Entries | Interpretation in MUTable |
|---|---:|---:|---|
| Normal Voices | +149,242 | 743 | Voice records |
| SFX voice table | +149,242 | 87 | References normal voice entries |
| Program Banks | +251,392 | 71 | Program-bank lookup |
| Bank Lists | +269,568 | 3 | Bank selection data |
| Drum Bank Map | +272,528 | 3 | 128 programs per map |
| Drum Voices | +272,914 | 353 | 30-byte drum voice records |
| Drum Kits | +283,504 | 23 | 128 note references per kit |
| Sample Descriptors | +289,392 | 1,141 | 16-byte sample metadata |
| Wave/Sample Set Map | +307,648 | 247 | 16-bit offsets to sample descriptors |

A Normal Voice record has a 10-byte header. Its element switch selects one or two 80-byte elements. Each element includes a 16-bit Wave ID, note and velocity limits, LFO data, pitch EG, filter EG, filter settings, level scaling, amplitude EG and an address offset.

A 16-byte sample descriptor includes attenuation, coarse/fine pitch, attack length, loop length, a 24-bit loop/sample address, format/loop control and note-range limits. MUTable interprets format codes for 12-bit PCM, 8-bit PCM and DPCM. These definitions can guide tests of our parser and sample record model, but numeric offsets/counts remain MU10-only.

## Use in this project

1. Keep the MU10 reference separate from CS1x production assets.
2. Compare user-supplied Wave ROM 1 dumps with both SHA-1 and CRC32.
3. If the content matches, treat the shared physical image as a strong Wave ROM 1 candidate, but still trace CS1x address and chip-select wiring.
4. Do not use MU10's xs289a0.ic07 program ROM as CS1x Wave ROM 2.
5. Use MU50/MU10 descriptor field layouts only as cross-model hypotheses until CS1x firmware or hardware traces confirm the semantics.

Sources:
- https://github.com/TaleTN/MUTable/blob/main/mu10.cpp
- https://github.com/TaleTN/MUTable/blob/main/mu50.cpp
