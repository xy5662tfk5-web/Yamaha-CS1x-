#!/usr/bin/env python3
"""Create a tiny synthetic CS1X_RUNTIME_BUNDLE_V3 for AU integration tests.

All ROM bytes and voice/sample records are generated fixtures explicitly
marked hypothesis-only. No Yamaha ROM dump is embedded or redistributed.
"""
from __future__ import annotations
import argparse
import shutil
import struct
import zlib
from pathlib import Path


def packet(count: int, high: int, middle: int, low: int, data: bytes) -> bytes:
    if len(data) != count:
        raise ValueError("SysEx payload length does not match packet count")
    body = bytearray((0xF0, 0x43, 0x00, 0x4B, 0x00,
                      count, high, middle, low))
    body.extend(data)
    checksum = (0x80 - (sum(body[5:]) & 0x7F)) & 0x7F
    body.extend((checksum, 0xF7))
    return bytes(body)


def performance_sysex(page: int = 0x60, slot: int = 0,\n                     voice_program_raw: int = 0) -> bytes:
    common_middle = slot if page == 0x70 else 0
    common = bytearray([0x40] * 0x2E)
    if page == 0x70:
        common[:8] = f"AU{slot + 1:06d}".encode("ascii")
    else:
        common[:8] = b"AU-TEST1"
    common[8] = 0x12
    common[9] = 0x64
    common[41:46] = bytes((0x00, 0x65, 0x09, 0x07, 0x01))

    effects_size = 0x15 if page == 0x70 else 0x17
    effects = bytearray(effects_size)
    effects[:6] = bytes((0x01, 0x00, 0x41, 0x00, 0x05, 0x00))
    effects[19:21] = bytes((0x40, 0x30))
    if effects_size > 0x15:
        effects[21:23] = bytes((0x28, 0x20))

    controls = bytearray([0x40] * 9)
    controls[0:4] = bytes((0x40, 0x0A, 0x00, 0x42))
    controls[7] = 0x01
    controls[8] = 0x32

    messages = [
        packet(0x2E, page, common_middle, 0x00, bytes(common)),
        packet(effects_size, page, common_middle, 0x30, bytes(effects)),
        packet(0x09, page, common_middle, 0x50, bytes(controls)),
    ]
    for layer in range(4):
        data = bytearray([0x40] * 0x29)
        data[0] = 0x3F if layer == 0 else 0x00
        data[1] = 0x00
        data[2] = voice_program_raw
        data[3] = 0x01
        data[4] = 0x40
        data[5] = 0x08
        data[6] = 0x00
        data[7] = 0x64
        data[8:11] = bytes((0x40, 0x40, 0x40))
        data[11] = 0x00
        data[12] = 0x7F
        data[13] = 0x22
        data[14] = 0x28
        data[15] = 0x7F
        data[16] = 0x02
        data[17:22] = bytes((0x40, 0x40, 0x40, 0x40, 0x40))
        data[22] = 0x01 if layer == 0 else 0x00
        data[27] = 0x01
        data[28] = 0x7F
        data[29:31] = bytes((0x40, 0x40))
        data[31] = 0x03
        data[35] = 0x40
        data[40] = 0x40
        if page == 0x70:
            messages.append(packet(0x29, 0x71 + layer, slot, 0x00, bytes(data)))
        else:
            messages.append(packet(0x29, page, layer + 1, 0x00, bytes(data)))
    return b"".join(messages)


def performance_bank_sysex(bank_number: int) -> bytes:
    # Deliberately make P001 unmapped while P002 is mapped. This regression
    # catches an AU host that blindly auto-selects the first bank entry even
    # though RuntimeSession has already resolved a later playable slot.
    return b"".join(
        performance_sysex(
            page=0x70,
            slot=slot,
            voice_program_raw=1 if slot == 0 else 0,
        )
        for slot in range(128)
    )


def voice_record(element_index: int) -> str:
    prefix = (
        f"synthetic-test-zone-element-{element_index}|"
        "63|0|1|0|127|1|127|60|0|0x0f00|"
        "synthetic-test-sample|hypothesis|synthetic test zone only|"
        "hypothesis|synthetic 16-register test profile only"
    )
    registers = (
        0x27, 0xFF, 0x00, 0x00, 0x80, 0x00, 0xFF, 0x00,
        0x03, 0x10, 0xFF, 0x00, 0xFF, 0xFF, 0x00, 0x00
    )
    return prefix + "|" + "|".join(f"0x{x:02x}" for x in registers) + f"|{element_index}"


def create_bundle(root: Path) -> None:
    root.mkdir(parents=True, exist_ok=True)
    wave1 = bytearray([0xFF]) * 0x400000
    wave2 = bytes([0xFF]) * 0x080000
    for i in range(128):
        sample = 12000 if (i & 8) else -12000
        struct.pack_into("<h", wave1, i * 2, sample)

    (root / "wave1.bin").write_bytes(wave1)
    (root / "wave2.bin").write_bytes(wave2)
    bank_directory = root / "banks"
    bank_directory.mkdir(parents=True, exist_ok=True)
    (bank_directory / "01_AUFactoryBankA.syx").write_bytes(
        performance_bank_sysex(0)
    )
    (bank_directory / "02_AUFactoryBankB.bank").write_bytes(
        performance_bank_sysex(1)
    )
    # One individual 7-packet Performance is a sparse virtual library entry.
    # The program is compatible with the fixture's synthetic voice map so the
    # AU Factory Preset browser must expose it and be able to select it.
    (bank_directory / "03_SinglePerformance.syx").write_bytes(
        performance_sysex(page=0x70, slot=43)
    )

    crc1 = zlib.crc32(wave1) & 0xFFFFFFFF
    crc2 = zlib.crc32(wave2) & 0xFFFFFFFF
    (root / "runtime.ini").write_text(
        "format=CS1X_RUNTIME_BUNDLE_V3\n"
        "wave_rom_1=wave1.bin\n"
        f"wave_rom_1_crc32={crc1}\n"
        "wave_rom_2=wave2.bin\n"
        f"wave_rom_2_crc32={crc2}\n"
        "performance=banks\n"
        "wave_windows=wave_windows.psv\n"
        "samples=samples.psv\n"
        "voices=voices.psv\n"
        "release_by_layer=0x35,0x35,0x35,0x35\n"
        "release_by_part=" + ",".join(["0x35"] * 16) + "\n",
        encoding="utf-8",
    )
    (root / "wave_windows.psv").write_text(
        "# chip|bus base|chip offset|length|evidence|source note\n"
        "wave1|0x000000|0x000000|0x400000|hypothesis|synthetic bus window for loader test\n"
        "wave2|0x400000|0x000000|0x080000|hypothesis|synthetic second-chip window for loader test\n",
        encoding="utf-8",
    )
    (root / "samples.psv").write_text(
        "# id|name|data address|encoded bytes|anchor|pre-loop|loop|format|format byte|evidence|source\n"
        "synthetic-test-sample|Synthetic PCM test only|0x000000|0x100|0x80|64|0|pcm16|0x00|hypothesis|generated PCM bytes, not Yamaha ROM content\n",
        encoding="utf-8",
    )
    (root / "voices.psv").write_text(
        "# id|bank MSB|bank LSB|program|key low|key high|velocity low|velocity high|root key|fine tune cents|root pitch|sample ID|zone evidence|zone source|control evidence|control source|16 raw SWP00 register bytes|elementIndex in V3\n"
        + voice_record(0) + "\n" + voice_record(1) + "\n",
        encoding="utf-8",
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()
    if args.directory.exists():
        shutil.rmtree(args.directory)
    create_bundle(args.directory)
    required = ("runtime.ini", "wave1.bin", "wave2.bin",
                "banks/01_AUFactoryBankA.syx", "banks/02_AUFactoryBankB.bank",
                "banks/03_SinglePerformance.syx",
                "wave_windows.psv", "samples.psv", "voices.psv")
    for name in required:
        path = args.directory / name
        if not path.is_file() or path.stat().st_size == 0:
            raise SystemExit(f"missing/empty runtime fixture file: {name}")
    print(f"Created hypothesis-only AU runtime fixture at {args.directory}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
