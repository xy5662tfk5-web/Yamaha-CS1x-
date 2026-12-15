# S-YXG50 SXGWAVE4 byte decoder — comparative reference

## Finding (2026-12-15)

Two public reverse-engineering snippets publish the same key/XOR/shift/output transform but disagree about the rolling byte-index width:

**TAT article variant (16-bit index):**
- initial byte key: 0x5D;
- key toggles between 0x5D and 0xA2 after every byte;
- index is reduced to 16 bits (i & 0xFFFF);
- intermediate: ((index ^ key ^ input_byte) << 4) & 0xFFFF;
- output: ((intermediate | (intermediate >> 8)) ^ 0x5C) & 0xFF.

**Gist/decompiled-code variant (8-bit index candidate):**
- key starts at 0x5D and is complemented after every byte;
- middleValue is declared char, initialized to zero, and incremented after every byte;
- the apparent machine-level interpretation is an 8-bit rolling byte index that wraps after 255;
- the remaining XOR, shift, byte-fold and 0x5C operation is the same.

Sources:
- TAT article: https://tat.midishow.com/t/topic/44439 (decodeSxgWaveTblData, section SXGWAVE4.TBL).
- Separate decompiled-code Gist: https://gist.github.com/senseab/545ef2745a2c8cfbfd60540dd48ca343.

The utility tools/decode_syxg50_wave.py requires an explicit --index-bits 8 or --index-bits 16. It never chooses a variant automatically. The Python tests distinguish the variants after byte 255.

## Important implementation caveats

The Gist declares middleValue and key as C char. If plain char is signed, integer promotion after values exceed 0x7F can sign-extend; signed-char increment overflow is also not a portable C operation. The Python 8-bit option models byte-register wrap (unsigned 8-bit arithmetic), not every possible C compiler's interpretation of the decompiled pseudocode. The original machine code or output comparison must decide whether the index is byte-wide and how it is extended before XOR.

The TAT article's rewritten code explicitly uses uint16_t(i & 0xFFFF), so it represents a different 16-bit candidate. The conflict is unresolved until compared with an original Yamaha DLL resource or known-good decoded SXGWAVE file.

Both snippets use C char for the alternating key. On platforms where char is signed, 0xA2 promotes to a negative integer before XOR and left shift; that can make the expression implementation-dependent or undefined in C/C++. The Python implementation deliberately models the apparent bytewise intent with an unsigned 8-bit key.

The TAT article describes the function's return value as a success flag, but its shown code returns the low byte of the final intermediate. Treat that return-value description as inconsistent.

## Evidence and limits

- The TAT post describes the waveform data as unsigned 8-bit mono at 22,050 Hz. That sample format and transform belong to S-YXG50's TBL resource, not automatically to CS1x physical AWM2 ROM.
- The post's 16-byte dataSeg16 descriptor includes base key, pre-loop offset, loop length, 24-bit sample anchor, input/output sample-rate fields and key range. The later Gist parser proposes a different 24-bit field layout; see docs/MU50_SXGWAVE4_DESCRIPTOR_CROSSWALK.md.
- No actual SXGWAVE4.TBL file or original Yamaha DLL resource was available in this repository during this pass. Test vectors verify deterministic arithmetic only; they do not prove either variant against a genuine file.
- Do not apply this decoder to IC20 XR709A00 or IC21 XS291A00. Those are separate physical mask ROM devices on the CS1x SWP00 bus.

## Next validation gate

1. Run both variants against the same lawfully obtained encoded SXGWAVE4.TBL.
2. Compare both outputs byte-for-byte and by CRC32/SHA-1/SHA-256 with the extracted decoded DLL resource or a known-good decoded copy.
3. Check whether CRC32 10F63E24 from earlier extraction notes refers to the encoded input or decoded output; do not assign that fingerprint until its stage is confirmed.
4. Only after validation, cross-reference Wave IDs/sample ranges. Keep all IDs tagged S-YXG50/MU50 comparative, never CS1x verified.

## Local test

```sh
python3 -m unittest discover -s tools -p 'test_decode_syxg50_wave.py' -v
python3 tools/decode_syxg50_wave.py SXGWAVE4.TBL SXGWAVE4.decoded.8bit.TBL --index-bits 8
python3 tools/decode_syxg50_wave.py SXGWAVE4.TBL SXGWAVE4.decoded.16bit.TBL --index-bits 16
```
