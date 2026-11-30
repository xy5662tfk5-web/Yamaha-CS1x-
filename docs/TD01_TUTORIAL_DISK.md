# Yamaha CS1x TD01 tutorial floppy

The uploaded outer ZIP is 691,774 bytes (CRC32 B5F1346D; SHA-1 b6399f4e437063d726d5bac0bbacc84b91c9c106; SHA-256 c7abca607a24d77b1e25b908f4c3b1bc80b2045578db6c49a833f1904bfa3683). Its disk-label scan reads Yamaha Music Software, TUTORIAL DISK, X-amples Performances, Setup, TD01-CS1xYE and © Yamaha Europa GmbH 6/96. Archive metadata identifies Yamaha Europe and June 1996. This is period-correct companion material, not ROM data.

The inner TD01-CS1xYE ZIP has 35 entries, including 30 Standard MIDI Files. It contains three arpeggiator demos, musical demos, Performance/XG setup files, knob/request examples, and TUTORPFM.MID.

## Six additional Performance snapshots

Six MIDI files contain complete seven-packet temporary/edit-buffer Performance snapshots on page 0x60. Message order varies within the MIDI recording. Importers must classify packets by command/address role and preserve original order.

| MIDI source | Name | Packet lengths | Total | Checksums |
|---|---|---|---:|---|
| ARPDEMO1.MID | Ap-DEMO1 | 57, 34, 20, 52 × 4 | 319 B | 7/7 valid |
| ARPDEMO2.MID | Ap-DEMO2 | 57, 34, 20, 52 × 4 | 319 B | 7/7 valid |
| ARPDEMO3.MID | Ap-DEMO3 | 57, 34, 20, 52 × 4 | 319 B | 7/7 valid |
| BLUEFUZZ.MID | Dist Kik | 57, 34, 20, 52 × 4 | 319 B | 7/7 valid |
| TEKKIT.MID | Synchord | 57, 34, 20, 52 × 4 | 319 B | 7/7 valid |
| SWEEPRUN.MID | SweepRun | 57, 34, 20, 52 × 4 | 319 B | 7/7 valid |

These six payloads are unique and absent from the earlier Performance ZIP. They contain Performance parameters, not PCM waveforms.

## TUTORPFM.MID bank

TUTORPFM.MID has 910 SysEx events: 13 leading setup/control packets, 896 Performance packets (128 × 7), and one trailer. All 128 sequential records pass the CS1x packet checksums. Their 317-byte payloads match the earlier TutorialPFM.syx bank 128/128, so this is a useful alternate MIDI transport fixture rather than 128 new sounds.

## Protocol examples

REQPART1.MID through REQPART16.MID demonstrate XG model 0x4C part requests. REQALLXG.MID contains 16 XG requests; REQALLPF.MID contains 12 Performance requests. KNOBMUL.MID and KNOBPFM.MID provide knob-related packets for addresses 0x0F–0x14. SETUPPF.MID and SETUPXG.MID provide initialization examples. Do not apply the CS1x model 0x4B Performance checksum rule to XG model 0x4C packets.

## What this archive does not contain

No confirmed Main Firmware ROM, Wave ROM, raw PCM waveform data, sample start/loop map, or proof of exact AWM2/DSP implementation. The tutorial disk advances the MIDI and Performance layers, not waveform restoration.
