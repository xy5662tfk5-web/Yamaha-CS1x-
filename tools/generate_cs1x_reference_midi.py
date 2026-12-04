#!/usr/bin/env python3
"""Generate a repeatable XG Multi MIDI sequence for real-CS1x A/B captures.

This is a performance-control fixture only. It contains no audio samples,
factory ROM data, or claims about the correct factory voice map.
"""
from __future__ import annotations

import argparse
import pathlib
import struct
from dataclasses import dataclass


@dataclass(frozen=True)
class MidiEvent:
    tick: int
    payload: bytes


def encode_vlq(value: int) -> bytes:
    if value < 0 or value > 0x0FFFFFFF:
        raise ValueError("MIDI delta time must be in 0..0x0FFFFFFF")
    buffer = value & 0x7F
    encoded = bytearray()
    while True:
        value >>= 7
        if value == 0:
            break
        buffer <<= 8
        buffer |= ((value & 0x7F) | 0x80)
    while True:
        encoded.append(buffer & 0xFF)
        if buffer & 0x80:
            buffer >>= 8
        else:
            break
    return bytes(encoded)


def _meta_event(meta_type: int, data: bytes) -> bytes:
    return b"\xFF" + bytes([meta_type]) + encode_vlq(len(data)) + data


def _track_chunk(events: list[MidiEvent]) -> bytes:
    ordered = sorted(enumerate(events), key=lambda pair: (pair[1].tick, pair[0]))
    track = bytearray()
    previous_tick = 0
    for _, event in ordered:
        if event.tick < previous_tick:
            raise ValueError("MIDI events must not move backwards in time")
        track.extend(encode_vlq(event.tick - previous_tick))
        track.extend(event.payload)
        previous_tick = event.tick
    track.extend(encode_vlq(0))
    track.extend(b"\xFF\x2F\x00")
    return b"MTrk" + struct.pack(">I", len(track)) + bytes(track)


def build_reference_midi(
    *,
    bank_msb: int = 0,
    bank_lsb: int = 0,
    program: int = 1,
    channel: int = 1,
    tempo_bpm: int = 120,
) -> bytes:
    """Build format-1 SMF with setup/tempo tracks and one repeatable note track."""
    for name, value, maximum in (
        ("bank_msb", bank_msb, 127),
        ("bank_lsb", bank_lsb, 127),
        ("program", program, 128),
        ("channel", channel, 16),
        ("tempo_bpm", tempo_bpm, 300),
    ):
        minimum = 1 if name in ("program", "channel", "tempo_bpm") else 0
        if not isinstance(value, int) or not minimum <= value <= maximum:
            raise ValueError(f"{name} must be an integer in {minimum}..{maximum}")

    ppqn = 480
    microseconds_per_quarter = round(60_000_000 / tempo_bpm)
    tempo_data = microseconds_per_quarter.to_bytes(3, "big")
    tempo_track = [
        MidiEvent(0, _meta_event(0x03, b"CS1x Reference Tempo")),
        MidiEvent(0, _meta_event(0x51, tempo_data)),
        MidiEvent(0, _meta_event(0x58, bytes([4, 2, 24, 8]))),
    ]

    ch = channel - 1
    control = 0xB0 | ch
    program_change = 0xC0 | ch
    note_on = 0x90 | ch
    note_off = 0x80 | ch

    events: list[MidiEvent] = [
        MidiEvent(0, _meta_event(0x03, b"CS1x XG Multi Reference Sweep")),
        MidiEvent(0, bytes([control, 120, 0])),  # All Sound Off: clear previous take
        MidiEvent(0, bytes([control, 0, bank_msb])),
        MidiEvent(0, bytes([control, 32, bank_lsb])),
        MidiEvent(0, bytes([program_change, program - 1])),
        MidiEvent(0, bytes([control, 7, 120])),    # Part Volume
        MidiEvent(0, bytes([control, 10, 64])),    # Pan centre
        MidiEvent(0, bytes([control, 11, 127])),   # Expression
        MidiEvent(0, bytes([control, 91, 0])),     # Reverb send
        MidiEvent(0, bytes([control, 93, 0])),     # Chorus send
        MidiEvent(0, bytes([control, 94, 0])),     # Variation send
    ]

    cursor = ppqn  # one-quarter-note setup pause
    # Sustain/loop test: middle C, velocity 100, held for four beats.
    events.append(MidiEvent(cursor, bytes([note_on, 60, 100])))
    cursor += 4 * ppqn
    events.append(MidiEvent(cursor, bytes([note_off, 60, 0])))
    cursor += ppqn

    # Velocity response: fixed key C4, one beat on / one beat off per step.
    for velocity in (1, 32, 64, 96, 127):
        events.append(MidiEvent(cursor, bytes([note_on, 60, velocity])))
        cursor += ppqn
        events.append(MidiEvent(cursor, bytes([note_off, 60, 0])))
        cursor += ppqn

    # Key-zone/root-pitch sweep: fixed velocity, one beat on / one beat off.
    for key in (48, 54, 60, 66, 72):
        events.append(MidiEvent(cursor, bytes([note_on, key, 100])))
        cursor += ppqn
        events.append(MidiEvent(cursor, bytes([note_off, key, 0])))
        cursor += ppqn

    events.append(MidiEvent(cursor, bytes([control, 123, 0])))  # All Notes Off

    chunks = [
        _track_chunk(tempo_track),
        _track_chunk(events),
    ]
    header = b"MThd" + struct.pack(">IHHH", 6, 1, len(chunks), ppqn)
    return header + b"".join(chunks)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=pathlib.Path, help="output .mid path")
    parser.add_argument("--bank-msb", type=int, default=0)
    parser.add_argument("--bank-lsb", type=int, default=0)
    parser.add_argument("--program", type=int, default=1, help="1-based CS1x/XG program number")
    parser.add_argument("--channel", type=int, default=1, help="MIDI channel 1..16")
    parser.add_argument("--tempo", type=int, default=120, help="tempo in quarter notes per minute")
    args = parser.parse_args()

    try:
        data = build_reference_midi(
            bank_msb=args.bank_msb,
            bank_lsb=args.bank_lsb,
            program=args.program,
            channel=args.channel,
            tempo_bpm=args.tempo,
        )
        if not args.output.parent.exists():
            parser.error(f"output directory does not exist: {args.output.parent}")
        args.output.write_bytes(data)
    except (OSError, ValueError) as exc:
        parser.error(str(exc))

    print(f"Wrote {args.output} ({len(data)} bytes)")
    print(
        f"Bank {args.bank_msb}:{args.bank_lsb}, Program {args.program}, "
        f"MIDI channel {args.channel}, {args.tempo} BPM"
    )
    print("Sequence: sustain C4, velocity 1/32/64/96/127, key sweep C3/F#3/C4/F#4/C5")
    print("Configure the physical CS1x in XG Multi mode before recording.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
