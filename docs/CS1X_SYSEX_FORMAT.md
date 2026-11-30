# CS1x Performance SysEx and bank format observations

These observations are derived from the uploaded files, not a complete reverse-engineering of every Yamaha SysEx command.

## Single Performance stream

The checked sample 1550.syx (Bangin2) contains seven concatenated Yamaha CS1x model 0x4B messages. All pass the Yamaha 7-bit checksum rule used by the parser.

Its message sizes are 57, 34, 20, 52, 52, 52, 52 bytes (319 bytes total). The packet sequence uses prefixes 0x2E, 0x17, 0x09 and 0x29 (the latter for four layer/address blocks).

The 27 individual .sx files in CS1xEdit12.lha use this same 319-byte, seven-message form.

## Editor .bank records

Each of the four editor bank files is 40,576 bytes: 40,576 = 128 × 317.

Each 317-byte record is seven messages: 57, 32, 20, 52, 52, 52, 52.

The first message begins:

    F0 43 00 4B 00 2E 70 <slot>

where slot runs 0x00 through 0x7F. The eight bytes at offsets 9–16 of that message are the visible eight-character Performance name. Preserve the raw bytes as well as display text.

## Full-bank .syx streams

The eight unique 40,737-byte bank dumps in Performances.zip use the same 128 × seven-message Performance record sequence, with a 13-message leading section and one trailing message:

    910 messages = 13 + (128 × 7) + 1

The leading messages include other Yamaha model/system setup data. Preserve them when round-tripping a full bank dump.

## Checksum handling

For the CS1x model ID 0x4B messages checked here, the observed 7-bit checksum passes when:

    (sum(message[5:-1]) & 0x7F) == 0

Do not apply this validation blindly to Yamaha XG model 0x4C parameter messages. The bank dumps contain such setup messages in their leading section; these are not seven-message Performance records.

## Parser implementation rules

- Split by F0...F7 message boundaries, retaining source offsets and raw bytes.
- Recognize the model ID before applying a checksum rule.
- Accept both 317-byte and 319-byte Performance record forms; do not hard-code the second and third packet lengths.
- Validate bank slot indexes 0x00...0x7F.
- Preserve unknown messages and preamble/trailing packets.
- Preserve the raw eight-byte patch-name field; do not normalize it in serialized data.
- A 128-record bank is Performance parameter data, not a Wave ROM or PCM sample dump.
