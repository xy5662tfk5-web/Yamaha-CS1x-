#!/usr/bin/env python3
"""Create the Yamaha CS1x Current Performance native bulk-dump request.

The CS1x must be in Performance Mode. The device number is the low nibble
of the 0x2n request status byte and must match the CS1x MIDI Device Number.
The generated file contains a single SysEx request, not the returned dump.
"""
from __future__ import annotations

import argparse
import pathlib


def build_current_performance_request(device_number: int = 0) -> bytes:
    """Return F0 43 2n 4B 60 00 00 F7 for device number n (0..15)."""
    if not isinstance(device_number, int) or not 0 <= device_number <= 15:
        raise ValueError("device_number must be an integer in 0..15")
    return bytes((
        0xF0, 0x43, 0x20 | device_number, 0x4B,
        0x60, 0x00, 0x00, 0xF7,
    ))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=pathlib.Path, help="output .syx request file")
    parser.add_argument(
        "--device-number", type=int, default=0,
        help="CS1x MIDI Device Number 0..15 (default: 0)",
    )
    args = parser.parse_args()

    try:
        request = build_current_performance_request(args.device_number)
        if not args.output.parent.is_dir():
            parser.error(f"output directory does not exist: {args.output.parent}")
        args.output.write_bytes(request)
    except (OSError, ValueError) as exc:
        parser.error(str(exc))

    print(f"Wrote {args.output}: " + " ".join(f"{byte:02X}" for byte in request))
    print("Connect MIDI OUT to the CS1x MIDI IN and set the instrument to Performance Mode.")
    print("Record the seven-packet Current Performance reply and inspect it with cs1x_inspect.")
    print("The request itself is not the Performance dump and contains no Yamaha ROM data.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
