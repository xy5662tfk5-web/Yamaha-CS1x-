# CS1x physical Wave ROM inventory

## Service-manual identities

The June 1996 Yamaha CS1x Service Manual lists two separate waveform ROM devices:

| Logical chip | Yamaha part no. | Part marking | Capacity | Bytes |
|---|---|---|---:|---:|
| Wave ROM 1 | XR709A00 | MX23C3210MC-12 | 32 Mbit | 4,194,304 (4 MiB) |
| Wave ROM 2 | XS291A00 | MSM534021B | 4 Mbit | 524,288 (512 KiB) |
| Total | — | 36 Mbit | 4,718,592 (4.5 MiB) |

The Main ROM is separate and is not part of this Wave ROM set.

## Cross-model hardware reference: Yamaha QY700

The QY700 Service Manual identifies:
- IC30 as TC170C120SF-003 / Yamaha XQ036A00 (SWP00).
- IC32 as MX23C3210MC-12 / Yamaha XR709A00 (32M WAVE ROM).
- The block diagram places the 32M WAVE ROM and a separate DRAM on the SWP00 sound-memory path.

The QY700 is therefore a second Yamaha SWP00 board using the same 4-MiB physical Wave ROM part as CS1x Wave ROM 1. Its single-wave-ROM circuit is a useful comparison for the 4-MiB part. QY700 does not have the additional CS1x 512-KiB XS291A00 device in its published parts list, so its board wiring cannot be copied as a complete CS1x memory map.

Source: Yamaha QY700 Service Manual, DM block diagram, DM circuit diagram and parts list: https://medias.audiofanzine.com/files/qy700-service-manual-481770.pdf

## Code

`Cs1xWaveRomSet` holds Wave ROM 1 and Wave ROM 2 as independent physical images. It:

- validates exact expected byte capacity before accepting an image;
- reports physical part marking, expected/actual byte size and CRC32;
- provides per-chip byte reads with independent address bounds;
- rejects truncated, oversized and empty images;
- preserves any previously loaded chip if a replacement image is invalid.

## Important boundary

The CS1x Service Manual pin table confirms that the SWP00 exposes a 24-bit Wave Memory Address Bus (MA0–MA23) and an 8-bit Wave Memory Data Bus (MD0–MD7). The code now records these interface widths. This is a physical-ROM inventory and bounded byte-access layer, **not yet the SWP00 chip-select/address map**. It deliberately does not concatenate Wave ROM 1 and Wave ROM 2, choose a chip-select boundary, reorder bytes, or infer how the H8/SWP00 address lines reach the chips. Those transformations must be recovered from the detailed DM-board schematic, verified dumps and/or CPU firmware traces.

A searchable Datasheet Archive OCR entry for the exact MSM534021B part identifies it as a 524,288-word × 8-bit mask ROM, consistent with the service-manual 4-Mbit (512-KiB) Wave ROM 2 capacity (https://www.datasheetarchive.com/?q=msm534021b288-wordb724240). This is sufficient to confirm the nominal organization, but not the board pin wiring or waveform content.

CRC32 is a file-integrity identifier, not proof that a dump is genuine or correctly wired. No original Yamaha ROM content is included in the tests; the tests generate synthetic patterns only to verify sizes and independent address spaces.

## MU50 Wave ROM 1 reference candidate and read audit

The uploaded MU50 Wave ROM pair, concatenated in MAME order (`xq057c0.ic18` + `xq058c0.ic19`), is byte-identical to the user's 4 MiB `CS1x_WaveROM1_XR709A00_reference_candidate.bin` and MAME's MU10 `xr709a0.ic11`. Verified hashes: CRC32 `4261C0BC`, SHA-1 `5286b933976f9e3a9ca82523b8d591b616cf9479`, SHA-256 `9756a9371d3c057b6fd7e1d6716c5e31fac9515356d056ab1ce651306a53ace9`. Since CS1x IC20 uses the same Yamaha part number XR709A00 / MX23C3210MC-12, this is a high-confidence IC20 **content candidate**, not a physical readback of the CS1x chip.

The uploaded MU50 v1.05 firmware has 1,141 sample descriptors. The exact nominal SWP00 read-footprint audit for those MU50 records finds all read intervals within the 4 MiB reference image (minimum byte 0; maximum end-exclusive byte 4,192,496). Of 519 PCM12 descriptors, 73 have odd attack counts and 208 have odd loop counts; the parser handles these through MAME's phase-specific packed-word read pattern rather than simple 1.5-byte arithmetic. The revised parser and its scope are documented in [MU50_V105_TABLE_EXTRACTION.md](MU50_V105_TABLE_EXTRACTION.md).

The current reference bundle's second 512 KiB file is an all-`0xFF` placeholder, not a dump of CS1x IC21 / MSM534021B. No Wave ROM 2 content has been established by this comparison.

## QY700 same-part SWP00 comparator

The Yamaha QY700 Service Manual independently lists IC32 as Yamaha XR709A00 / MX23C3210MC-12, ROM 32M (WAVE), paired with IC30 TC170C120SF-003 SWP00. Its Wave Row is labelled `ROM-32M (8/16)`; its SWP00 pin table separately confirms the same MD0–MD7 input and MA0–MA23 output interface and package pin numbers as CS1x. This supports using QY700 as a comparative reference for the CS1x IC20 device and SWP00 interface. It does not supply the CS1x IC21 512-KiB memory, nor does the text extraction establish the actual BYTE strap, IC20 address lanes or chip-enable wiring. No QY700 bus window is installed in the CS1x production map.

Source: Yamaha QY700 Service Manual, DM sheet / parts list / SWP00 pin table: https://medias.audiofanzine.com/files/qy700-service-manual-481770.pdf#page=75 .

## IC20 byte/word mode controls

For the fitted MX23C3210MC-12 44-pin SOP, Macronix assigns pin 33 to `BYTE` and pin 31 to `D15/A-1`. `BYTE=H` selects 2M×16 word mode with D0–D15 active; `BYTE=L` selects 4M×8 byte mode with D0–D7 active and pin 31 serving as the A-1 input. These package-level facts now define the exact board-continuity checks for Wave ROM 1. The CS1x schematic/available photographs have not yet established the actual pin-33 strap or pin-31 route, so the runtime still must not assume either memory organisation.

## Wave Row signal-name discrepancy

The service-manual DM sheet's Wave Row block labels memory-side signals `WA0–WA22` and `WD0–WD15` around IC20/IC21. The IC18 SWP00 pin-assignment table, however, specifies the actual SWP00 waveform interface as `MA0–MA23` (24 outputs) and `MD0–MD7` (8 inputs). Do not conflate these names or assume that all 16 `WD` lines terminate at the eight `MD` pins. The physical connection may include byte/word selection or shared host-memory lanes; this needs line-by-line tracing on drawing 8811294 or continuity checks on the board. The production map remains empty.

## SWP00 address-map and sample-map layer

The repository now contains `Swp00WaveBusMap` and `Awm2SampleMap`. Neither installs a guessed CS1x chip-select mapping. Each physical window must be entered with explicit evidence, and the sample-map validator refuses a sample whose encoded byte span is not covered by eligible bus windows.

## SWP00 streaming-block contract (from MAME source)

The portable sample map follows the SWP00 streaming-block behavior in MAME's `src/devices/sound/swp00.cpp`:

| Register | Meaning | Width |
|---|---|---:|
| 0x0A/0x0B | Samples before loop point (`start`) | 16-bit |
| 0x30 | Format/control byte | 8-bit |
| 0x31–0x33 | Byte address of loop anchor | 24-bit |
| 0x36/0x37 | Number of samples in loop | 16-bit |

SWP00 key-on initializes the sample position to `-start`. The address is the loop anchor / sample position zero. It uses two-point linear interpolation and reads both the current sample and the adjacent next sample.

- For a normal loop (`loopSamples > 0`), the engine advances through the pre-loop segment, then loops over positions `[0, loopSamples)`. The sample record must include one adjacent guard sample beyond the last loop sample for interpolation.
- For one-shot playback (`loopSamples == 0`) with a non-empty pre-loop, the engine outputs the pre-loop samples and interpolates the last pre-loop sample toward the anchor.
- For the edge case `preLoopSamples == 0 && loopSamples == 0`, SWP00 still renders position zero once and reads position one as the interpolation neighbour. This requires two post-anchor positions even though the loop counter is zero.
- PCM16 uses two bytes per sample; PCM8 uses one byte; PCM12 packs four samples into six bytes and may read up to the adjacent 16-bit word at a group boundary; compressed 8-bit uses DPCM state and a forward byte stream.

`Awm2SampleMap::minimumEncodedSpanBytes()` now computes the complete encoded span on both sides of the anchor, including the interpolation guard. The validator checks that the physical encoded span and SWP00 24-bit address map cover those required bytes. The PCM12 calculation is deliberately conservative at packed-group boundaries. This validates bounds, not the actual CS1x ROM directory or sample-loop records.

Source: https://github.com/mamedev/mame/blob/master/src/devices/sound/swp00.cpp#L103-L133 and #L167-L303.

## DM-board trace ledger

The latest schematic-based trace is recorded in [CS1X_DM_WAVE_ROM_TRACE.md](CS1X_DM_WAVE_ROM_TRACE.md). It separates confirmed device/bus facts from unresolved BYTE, CE/OE, chip-select and address-window wiring. The SWP00 production map remains empty until those connections are verified.

## Next reverse-engineering step

Once verified ROM dumps are available, record CRC32/SHA-1/SHA-256 for each physical chip. Compare the CS1x 4 MiB Wave ROM 1 against the MAME MU10 xr709a0.ic11 image (the exact Yamaha part-number match XR709A00, CRC32 4261c0bc, SHA-1 5286b933976f9e3a9ca82523b8d591b616cf9479). The MU50 two-chip region is a secondary cross-check. Only after a physical CS1x dump matches should this candidate be treated as a verified Wave ROM 1 image; then recover the additional 512 KiB Wave ROM 2 placement and the AWM2 sample directory. Only after that should the two byte spaces be mapped into the SWP00's 24-bit read interface.


## IC21 device organization: OKI MSM534021B

The CS1x parts list identifies IC21 as Yamaha XS291A00 / OKI MSM534021B, described as ROM 4M (WAVE2), one device. The available OKI datasheet record identifies MSM534021B as a 524,288-word × 8-bit mask ROM, using a single 5.0-V supply and TTL-compatible I/O. This confirms the nominal 512-KiB physical capacity and 8-bit device data width. It implies 19 logical address inputs (2^19 words) and eight data outputs, but the exact MSM534021B package drawing and pin numbers have not yet been verified.

CS1x Service Manual parts list: https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=60
OKI MSM534021B datasheet record: https://www.datasheetarchive.com/?q=msm534021b288-wordb724240

The 8-bit output organization is logically consistent with SWP00 MD0–MD7, but it does not prove the physical IC21 data-lane connection. IC21 CE/OE polarity, MA0–MA18 wiring, any decoder logic and its SWP00 logical base remain unresolved. Do not infer the address window from MU10: MAME MU10 has only the 4-MiB XR709A00 reference Wave ROM and no separate IC21-equivalent 512-KiB chip.

A new hardware dossier records the evidence boundary and dump procedure: [CS1X_WAVE2_MSM534021B_DOSSIER.md](CS1X_WAVE2_MSM534021B_DOSSIER.md).

### IC21 dump content integrity

The Wave ROM audit now reports byte distribution, entropy and uniform-fill warnings for 512-KiB IC21 images. An all-0xFF or all-0x00 file is marked as a suspected placeholder; correct size alone is no longer enough to look like a plausible content dump. A non-uniform distribution still requires chip provenance and read verification.
## IC21 exact-part vs family datasheet boundary

The exact MSM534021B indexed datasheet record identifies 524,288×8, 5.0 V and TTL-compatible. The accessible 1990 OKI Memory Data Book does **not** list MSM534021B; its closest 512K×8 entry is MSM534001A (DIP-32, 150 ns, +5 V). Those package/timing facts belong only to MSM534001A and must not be assigned to IC21 without an exact MSM534021B drawing or physical inspection. See [CS1X_WAVE2_MSM534021B_DOSSIER.md](CS1X_WAVE2_MSM534021B_DOSSIER.md).