# S-YXG50 SXGWAVE4 byte decoder — comparative reference

## Finding (2026-12-15)

A public reverse-engineering post on TAT/MIDI 技术 publishes a byte-level transform for the encoded S-YXG50 `SXGWAVE4.TBL` waveform file:

- initial byte key: `0x5D`;
- key toggles between `0x5D` and `0xA2` after every byte;
- byte index is reduced to 16 bits (`i & 0xFFFF`);
- the 16-bit intermediate is `((index ^ key ^ input_byte) << 4) & 0xFFFF`;
- output byte is `((intermediate | (intermediate >> 8)) ^ 0x5C) & 0xFF`.

This is the exact arithmetic represented by the published C-like snippet, expressed with explicit unsigned operations. The implementation is in `tools/decode_syxg50_wave.py`; tests pin three byte vectors, 16-bit index wrap, and source immutability.

## Important implementation caveat

The forum snippet declares the key as C `char`. On platforms where `char` is signed, `0xA2` promotes to a negative integer before XOR and left shift; that can make the expression implementation-dependent or undefined in C/C++. The Python implementation deliberately models the apparent bytewise intent with an unsigned 8-bit key. Before porting this to production C++, compare output against the original DLL's extracted resource or a known-good decoded table.

The forum snippet also describes its return value as a success flag, but the shown code returns the low byte of the final intermediate. Treat that return-value description as inconsistent; this utility returns the decoded bytes and reports hashes instead.

## Evidence and limits

- Primary published reverse-engineering lead: https://tat.midishow.com/t/topic/44439 (section “SXGWAVE4.TBL 解析”, code lines 204–221 in the page rendering).
- The post describes the waveform data as unsigned 8-bit mono at 22,050 Hz. That sample format and the transform belong to S-YXG50's TBL resource, not automatically to CS1x physical AWM2 ROM.
- The post's 16-byte `dataSeg16` descriptor includes base key, pre-loop offset, loop length, 24-bit sample anchor, input/output sample-rate fields and key range. This is useful comparison material for the existing MU50/S-YXG50 table extractors; it is not a CS1x descriptor definition.
- No actual `SXGWAVE4.TBL` file or original Yamaha DLL resource was available in this repository during this pass. The test vectors verify deterministic arithmetic only; they do not prove the transform against a genuine file.
- Do not apply this decoder to IC20 XR709A00 or IC21 XS291A00. Those are separate physical mask ROM devices on the CS1x SWP00 bus.

## Next validation gate

1. Run the utility against a lawfully obtained original encoded `SXGWAVE4.TBL`.
2. Compare the output byte-for-byte and by CRC32/SHA-1/SHA-256 with the already extracted decoded resource or a known-good decoded copy.
3. Check whether the reported CRC32 `10F63E24` in the existing S-YXG50 extraction notes refers to the encoded input or decoded output; do not assign that fingerprint until its stage is confirmed.
4. Only after that check, use the descriptor layout to cross-reference MU50 Wave IDs and sample ranges. Keep all resulting IDs tagged `S-YXG50/MU50 comparative`, never `CS1x verified`.

## Local test

```sh
python3 -m unittest discover -s tools -p 'test_decode_syxg50_wave.py' -v
python3 tools/decode_syxg50_wave.py SXGWAVE4.TBL SXGWAVE4.decoded.TBL
```
