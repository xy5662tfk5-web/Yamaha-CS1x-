# MU50 v1.05 H8 lookup-table audit

**Scope:** the user-supplied MU50 v1.05 host ROM xr174c0.ic7, validated as 512 KiB with CRC32 902520A4 and SHA-1 9ca892920598f9fdf08544dac4c0e54e7d46ee3c. The audit is a cross-model reference for SWP00 host programming. It does not establish CS1x firmware behavior or a CS1x factory voice map.

## Recovered pitch lookup

The H8 helper at 0x04CE1C uses a 16-bit divisor of 0x04B0 (1200) and reads a 16-bit big-endian lookup word from 0x00100 + 2 × index. The index domain is 0..1200, so the table contains 1,201 words / 2,402 bytes.

After normalizing each 16-bit ROM word into H8 address order, the table has:

| Property | Verified value |
|---|---:|
| Start | 0x00100 |
| End, exclusive | 0x00A62 |
| Entries | 1,201 × uint16 big-endian |
| Minimum | 0x0400 |
| Maximum | 0x0800 |
| Unique values | 999 |
| Shape | Monotonically non-increasing |
| SHA-256 of table bytes | 827a7952c5ae7f22cdcd0c6e2c8ee6be13ad1ca68014796f257d8d1a4a60cac8 |

The host-side normalization recovered from 0x04CE1C is:

1. Divide the absolute signed 16-bit input by 1200 to obtain quotient q and remainder r.
2. For non-negative input, use exponent q + 1 and table index 1200 - r.
3. For negative input, use exponent -q and table index r.
4. Read the table word as the 12-bit mantissa component.
5. While exponent is below -8, shift the mantissa right one bit and increment the exponent.
6. Cap positive exponent at +3 when (type_flags & 0xC0) equals 0xC0; otherwise cap it at +7.
7. Pack the low four bits of the exponent into the high nibble and OR in the table word.

The SWP00 renderer independently computes its pitch increment as ((word & 0x0FFF) << (8 + signed_high_nibble)) >> 4. Applying that to the same words gives 32768 at the neutral 0-unit word (0x1400), 65536 at +1200 (0x2400), 16384 at -1200 (0xF800), 34720 at +100 (0x143D), and 30928 at -100 (0x078D). This cross-check ties the host-generated exponent/mantissa word to the SWP00 pitch accumulator rather than relying on table shape alone.\n\nExamples generated from the verified MU50 ROM table:

| Input units | Type flags | Table index | Exponent | Resulting pitch word |
|---:|---:|---:|---:|---:|
| 0 | 0x00 | 1200 | +1 | 0x1400 |
| +1200 | 0x00 | 1200 | +2 | 0x2400 |
| -1200 | 0x00 | 0 | -1 | 0xF800 |
| +100 | 0x00 | 1100 | +1 | 0x143D |
| -100 | 0x00 | 100 | 0 | 0x078D |
| +4800 | 0xC0 | 1200 | +3 (capped) | 0x3400 |
| +9600 | 0x00 | 1200 | +7 (capped) | 0x7400 |
| -10800 | 0x00 | 0 | -8 (normalized) | 0x8400 |

The 1200-units-per-octave scaling is explicit in the host code. The exact semantic origin and scale of the input fields passed by 0x04CDEA still needs to be traced through their callers; the audit deliberately does not silently label these source units as MIDI cents.

The pitch word is staged at RAM 0x20B4E4 and written by 0x04CE92 to SWP00 channel registers 0x34/0x35 at relative offsets 0x680/0x681.

## LFO lookup regions

The following byte regions were audited in the same normalized ROM:

| Region | Length | Min–max | Unique values | Shape | SHA-256 |
|---|---:|---:|---:|---|---|
| 0x22674 | 128 bytes | 0–248 | 34 | non-decreasing | 3cb492105e0e86678f13f2a328f071aad1908c9ed9104cd46913011f26ada38e |
| 0x226F4 | 128 bytes | 0–248 | 31 | non-decreasing | aab9ee360c56d15bb8b76900e319600fa3a4a4ae6c3585cc0a062e0c10c35be0 |
| 0x22774 | 128 bytes | 0–248 | 56 | non-decreasing | 4d12d8365bbd9916418733302da0cfd0b7323b26d2d9042df9de3d018953ec53 |
| 0x227F4..0x22899 | 166 bytes | 0–63 | 28 | non-decreasing | 407ca6415e5c5fbc6ccc538d9fd6e1d19922a01cde5e5b80a35d56922661979a |
| 0x2289A..0x228D9 | 64 bytes | 0–56 | 33 | non-decreasing | d4d6b52af83b52ac3cdc0e9e75386450a5ed2a414436a577e97f2c2429eaab57 |

Call-site evidence:

- 0x04C3D2 references 0x22674 and 0x226F4 in alternate LFO paths and 0x22774 in its later clamp/map path. Their 128-byte extents follow the next fixed lookup base; the caller-domain maximum indexes are not yet independently proven.
- The same function indexes 0x227F4 using a combined part parameter and voice-record byte +109, then indexes 0x2289A after explicitly masking the intermediate value with 0x3F. The latter is therefore an exact 64-entry lookup. The 166-byte 0x227F4 region is bounded by the next fixed reference; the maximum combined input index still needs a caller/data-range proof.
- 0x04C304 reads through displacement 0x22664 plus ER3. ER3 is built from another pointer and key-dependent offsets. Because the effective address is pointer-dependent, 0x22664 is not treated as a fixed ROM table in this audit.

The table values are metadata-only in the repository. The script can write CSV values locally for a developer with the matching firmware image; those files are not checked in.

## Filter key-scaling helper

Helper 0x04B898 sign-extends voice byte +79, subtracts 0x40, and scales the resulting signed delta by 0x24. For non-negative delta it multiplies by (0x80 - voice byte +73); for negative delta it multiplies by voice byte +73 and restores the negative sign. The signed product is divided by 0x0200 and returned as an 8-bit correction.

Function 0x04B78A subtracts that correction from a key-dependent filter amount. It limits the computed amount to a five-bit range, shifts it into bits 7..3, and merges it into RAM word 0x20B4CE while preserving the previous low three bits. The commit routine writes that word to SWP00 LPF registers 0x20/0x21.

This is a recovered MU50 host path, not a direct mapping from CS1x Performance SysEx offsets to LPF register bytes.

## Reproduction

The repository includes tools/audit_mu50_h8_tables.py and seven unit tests. With the matching user-supplied ROM:

    python3 tools/audit_mu50_h8_tables.py --firmware /path/to/xr174c0.ic7 --json-out /tmp/mu50-h8-table-audit.json

For local numeric exports only:

    python3 tools/audit_mu50_h8_tables.py --firmware /path/to/xr174c0.ic7 --csv-dir /tmp/mu50-h8-tables

The tool checks the exact ROM size, CRC32 and SHA-1 before reading tables. It applies the 16-bit adjacent-byte swap required for H8-addressed reads. The optional CSV outputs contain firmware-derived values and should remain local; neither the firmware nor these CSV files are included in this repository.

## Evidence boundary and next work

These tables explain specific parts of MU50 v1.05's host-side SWP00 setup. They are not a substitute for the missing CS1x H8/3002 Main ROM image. Before reusing any conversion in the CS1x runtime:

1. trace the callers that populate the structures passed to 0x04B78A, 0x04C3D2 and 0x04CDEA;
2. map those structure fields to the MU50 MIDI/XG/voice-program sources;
3. obtain a CS1x firmware dump or capture SWP00 register writes on a real CS1x;
4. compare the CS1x conversion with this cross-model MU50 reference.

No CS1x DumpVerified voice-control profile is created from this work.
