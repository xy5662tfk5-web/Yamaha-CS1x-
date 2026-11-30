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
