#!/usr/bin/env python3
"""Generate a CS1x PRE12 drum-kit capture MIDI file.

The sequence sends Bank Select MSB 63 / LSB 12, selects Programs 1..6 and
plays the documented note range 13..96 once for each kit. It is intended for
recording a real CS1x as a reference for the missing IC21 waveform content.
"""
from __future__ import annotations

import argparse
import pathlib

KIT_NAMES = (
    "TechKt A", "ElctrKtA", "JnglKt A",
    "HpHpKt A", "8o8Kit A", "9o9Kit A",
)
NOTE_LOW = 13
NOTE_HIGH = 96
TICKS_PER_QUARTER = 480


def vlq(value: int) -> bytes:
    value = max(0, int(value))
    encoded = [value & 0x7F]
    value >>= 7
    while value:
        encoded.insert(0, (value & 0x7F) | 0x80)
        value >>= 7
    return bytes(encoded)


def meta(delta: int, kind: int, payload: bytes) -> bytes:
    return vlq(delta) + bytes((0xFF, kind)) + vlq(len(payload)) + payload


def channel(delta: int, status: int, a: int, b: int | None = None) -> bytes:
    payload = bytes((status, a)) if b is None else bytes((status, a, b))
    return vlq(delta) + payload


def build_midi(*, velocity: int = 100, note_duration: int = 120,
               inter_note_gap: int = 20, kit_gap: int = 480) -> bytes:
    if not 1 <= velocity <= 127:
        raise ValueError("velocity must be in 1..127")
    if note_duration < 1 or inter_note_gap < 0 or kit_gap < 0:
        raise ValueError("durations must be non-negative and note duration > 0")

    events = [
        meta(0, 0x03, b"CS1x PRE12 IC21 drum-kit capture sweep"),
        meta(0, 0x51, (500000).to_bytes(3, "big")),  # 120 BPM
    ]

    for program, kit_name in enumerate(KIT_NAMES):
        events.append(meta(0, 0x06, kit_name.encode("ascii")))
        # MIDI channel 1: PRE12, MSB 63 / LSB 12, Programs 1..6.
        events.append(channel(0, 0xB0, 0, 63))
        events.append(channel(0, 0xB0, 32, 12))
        events.append(channel(0, 0xC0, program))
        for note in range(NOTE_LOW, NOTE_HIGH + 1):
            events.append(channel(0, 0x90, note, velocity))
            events.append(channel(note_duration, 0x80, note, 0))
            if note != NOTE_HIGH:
                events.append(meta(inter_note_gap, 0x7F, b""))
        events.append(meta(kit_gap, 0x7F, b""))

    events.append(meta(0, 0x2F, b""))
    track = b"".join(events)
    header = (
        b"MThd" + (6).to_bytes(4, "big") +
        (0).to_bytes(2, "big") + (1).to_bytes(2, "big") +
        TICKS_PER_QUARTER.to_bytes(2, "big")
    )
    return header + b"MTrk" + len(track).to_bytes(4, "big") + track


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=pathlib.Path)
    parser.add_argument("--velocity", type=int, default=100)
    parser.add_argument("--note-duration", type=int, default=120)
    parser.add_argument("--inter-note-gap", type=int, default=20)
    parser.add_argument("--kit-gap", type=int, default=480)
    args = parser.parse_args()
    try:
        data = build_midi(
            velocity=args.velocity,
            note_duration=args.note_duration,
            inter_note_gap=args.inter_note_gap,
            kit_gap=args.kit_gap,
        )
    except ValueError as exc:
        parser.error(str(exc))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(data)
    print(
        f"Wrote {args.output} ({len(data)} bytes), six PRE12 kits, "
        f"notes {NOTE_LOW}..{NOTE_HIGH}, velocity {args.velocity}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
