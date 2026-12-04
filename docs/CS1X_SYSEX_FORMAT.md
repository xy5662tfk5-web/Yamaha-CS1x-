# CS1x Performance SysEx and bank format

These observations are derived from the supplied CS1x files and the Yamaha TD01 tutorial disk. They are not a complete reverse-engineering of every Yamaha SysEx command.

## Individual Performance

The 1550.syx sample (Bangin2) contains seven concatenated Yamaha CS1x model 0x4B packets. The packets have lengths 57, 34, 20, 52, 52, 52 and 52 bytes (319 total). Common packet roles are commands 0x2E, 0x15 or 0x17, 0x09, and four 0x29 layer packets.

TD01 edit-buffer snapshots use page 0x60. MIDI event ordering varies, so classify by command/address rather than assuming the seven packets arrive in a fixed order.

## Editor banks

Each CS1x Editor 1.2 bank is 40,576 bytes (128 × 317). Each record uses packet lengths 57, 32, 20, 52, 52, 52 and 52. The first packet begins F0 43 00 4B 00 2E 70 followed by slot 0x00–0x7F.

## Full-bank streams

The eight unique 40,737-byte bank dumps in Performances.zip contain 910 SysEx packets: 13 setup/control packets, 128 × seven Performance packets, and one trailing packet. TUTORPFM.MID carries the same 128 records over MIDI and matches TutorialPFM.syx 128/128.

## Checksum and implementation rules

For observed CS1x model 0x4B packets, checksum passes when (sum(packet[5:-1]) & 0x7F) == 0. Do not apply this to Yamaha XG model 0x4C packets.

The C++ parser splits F0...F7 messages, validates manufacturer/model and checksum, accepts the 317-byte and 319-byte forms, classifies one 0x2E header, one 0x15/0x17 packet, one 0x09 packet and four 0x29 layers, and preserves message order. For banks it retains the preamble/trailer and serializes them back to the original concatenated stream.


## Requesting the Current Performance from the instrument

The Yamaha CS1x Data List specifies the native bulk-dump request frame:

```text
F0 43 2n 4B 60 00 00 F7
```

`n` is the instrument's MIDI Device Number (0..15). The request uses the base address `60 00 00` and must be sent while the CS1x is in Performance Mode; the Data List says Current Performance Data is ignored in Multi Mode. The reply is the current edit-buffer snapshot used by this parser: seven concatenated CS1x packets (three Common blocks and four Layer blocks) in page `0x60`. The four layer parameter payloads are addressed at `60 01 00` through `60 04 00`.

Generate the request with `tools/make_cs1x_current_performance_request.py`, record the unmodified MIDI OUT reply to a `.syx` file, and run `cs1x_inspect` on that reply. This recovers the live Performance's selectors, note/velocity windows, and layer parameter bytes; it does not reveal Wave IDs or the physical AWM2 sample directory.

For a machine-readable export of that raw reply, run:

```sh
python3 tools/export_cs1x_current_performance.py captures/cs1x-current-performance.syx \
  --label "PRE factory capture" \
  --json-report captures/cs1x-current-performance.json \
  --layers-csv captures/cs1x-current-performance-layers.csv
```

The JSON includes CRC32/SHA-1/SHA-256 of the untouched source file, per-packet addresses/checksum status/raw bytes, Common raw payloads, all four complete 41-byte Layer payloads, and decoded Bank MSB/LSB, zero-based Program Change plus the Data List 1-based Program number, enabled/mute state, key range, velocity range, note shift and selected layer controls. The CSV is a compact Layer selector/range table. Both formats retain the original layer payload as hexadecimal.

The exporter requires exactly three Current Performance Common blocks and four Layer blocks on page `0x60`. Packet order may vary. It rejects malformed lengths, non-7-bit payload bytes, unexpected addresses and invalid checksums by default. `--allow-invalid-checksums` is available only for damaged-capture diagnosis and leaves invalid-checksum status visible in the report.

The exporter deliberately does not synthesize element counts, Wave IDs, sample offsets, root pitch words or native SWP00 register profiles. It is a factory Performance/layer inventory step, not an AWM2 ROM directory extractor.

See [CS1x Reference Capture and Audio Comparison](CS1X_REFERENCE_CAPTURE_AND_AUDIO_COMPARISON.md) for a repeatable capture procedure.

## Newly inspected User Bank MIDI: CSUSER.MID

A later archive review included the Yamaha BLUE X-TRA disk file `CSUSER.MID`. It is a Standard MIDI File (Format 0, one track) containing 896 SysEx messages arranged as 128 consecutive seven-message groups. Its slot names and ordering correspond to the Yamaha User Performance List.

The expected packet-count pattern for a complete record is `2E, 17, 09, 29, 29, 29, 29`. The supplied file has this pattern in 103 slots. The other 25 slots (1-based slot numbers 4, 6, 8, 10, 12, 36, 38, 39, 40, 41, 42, 43, 45, 47, 71, 73, 75, 77, 79, 107, 108, 109, 110, 112, 114) instead have `2E, 09, 09, 29, 29, 29, 29`. In each of these 25 groups, the two `09` messages are byte-identical and address-identical; the expected `17` common-data message is absent. These records must remain structurally unverified. Do not fabricate the missing block or promote them to complete Performance fixtures.

All 896 source packets have lengths consistent with their Byte Count fields, but only 7 of their source checksum bytes pass the Yamaha checksum equation. An explicitly derived copy recalculates checksum bytes only; all 896 checksums then pass arithmetic verification. This does not repair the 25 packet-shape anomalies and is not an instrument-confirmed capture.

The reusable extractor `tools/extract_cs1x_sysex_from_smf.py` parses MIDI track events and extracts complete `F0...F7` streams while retaining source track/tick metadata in its JSON manifest. It leaves extracted packet bytes unchanged by default. The optional `--repair-checksums` mode creates a derived raw SysEx stream and recalculates only CS1x model `0x4B` checksum bytes. Its seven-message classifier reports the 103 standard-shaped groups separately from anomalous groups.

