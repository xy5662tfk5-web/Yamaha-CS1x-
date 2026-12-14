#!/usr/bin/env python3
"""Extract metadata from a user-supplied Yamaha MU50 v1.05 program ROM.

The tool exports metadata only. It never exports or packages firmware or waveform
ROM bytes. The table layout follows public MU50 reverse-engineering documentation
in TaleTN/MUTable; see THIRD_PARTY_NOTICES.md.
"""
import argparse
import hashlib
import json
import pathlib
import zipfile
import zlib

ROM_SIZE = 512 * 1024
ROM_SHA1 = "9ca892920598f9fdf08544dac4c0e54e7d46ee3c"
ROM_CRC32 = 0x902520A4
O = {"voices": 323584, "program_banks": 425734, "bank_lists": 443910,
     "samples": 460774, "sample_sets": 479030}
N = {"voices": 743, "program_banks": 71, "samples": 1141, "sample_sets": 247}
BANK_NAMES = [
    "MU Basic", "Key Scale Panning", "Stereo", "Single", "Slow", "Fast Decay",
    "Double Attack", "Bright 1", "Bright 2", "Dark 1", "Dark 2", "Resonant",
    "Attack", "Release", "Resonant Sweep", "Muted", "Detune 1", "Detune 2",
    "Detune 3", "Octave 1", "Octave 2", "5th 1", "5th 2", "Bend", "Tutti 1",
    "Tutti 2", "Tutti 3", "Velocity Switch", "Velocity Crossfade",
    "Other Waves 1", "Other Waves 2", "Other Waves 3", "Other Waves 4",
    "Other Waves 5", "Other Waves 6", "Other Waves 7", "Other Waves 8",
    "Other Waves 9", "Other Instrument 1", "Other Instrument 2",
    "Other Instrument 3", "Other Instrument 4", "Other Instrument 5",
    "Other Instrument 6", "SFX", "TG300B Bank 0", "TG300B Bank 1",
    "TG300B Bank 2", "TG300B Bank 3", "TG300B Bank 4", "TG300B Bank 5",
    "TG300B Bank 6", "TG300B Bank 7", "TG300B Bank 8", "TG300B Bank 9",
    "TG300B Bank 10", "TG300B Bank 11", "TG300B Bank 16", "TG300B Bank 17",
    "TG300B Bank 18", "TG300B Bank 19", "TG300B Bank 24", "TG300B Bank 25",
    "TG300B Bank 26", "TG300B Bank 32", "TG300B Bank 33", "TG300B Bank 40",
    "TG300B Bank 126", "TG300B Bank 127", "Silence", "DOC Voice List",
]
assert len(BANK_NAMES) == 71


class ExtractionError(ValueError):
    pass


def u16(b, p):
    if p < 0 or p + 2 > len(b):
        raise ExtractionError("16-bit table value is outside firmware bounds")
    return (b[p] << 8) | b[p + 1]


def s8(x):
    return x - 256 if x & 128 else x


def swap_words(raw):
    if len(raw) % 2:
        raise ExtractionError("firmware length must be even")
    decoded = bytearray(len(raw))
    decoded[0::2], decoded[1::2] = raw[1::2], raw[0::2]
    return bytes(decoded)


def read_rom(path):
    path = pathlib.Path(path)
    if not path.is_file():
        raise ExtractionError("firmware input does not exist: " + str(path))
    if zipfile.is_zipfile(path):
        with zipfile.ZipFile(path) as z:
            names = [n for n in z.namelist()
                     if pathlib.PurePosixPath(n).name.lower() == "xr174c0.ic7"]
            if len(names) != 1:
                raise ExtractionError("ZIP must contain exactly one xr174c0.ic7 v1.05 ROM")
            raw = z.read(names[0])
            source = str(path) + ":" + names[0]
    else:
        raw, source = path.read_bytes(), str(path)
    if len(raw) != ROM_SIZE:
        raise ExtractionError("MU50 v1.05 firmware must be exactly 524288 bytes")
    if hashlib.sha1(raw).hexdigest() != ROM_SHA1 or zlib.crc32(raw) & 0xffffffff != ROM_CRC32:
        raise ExtractionError("ROM fingerprint mismatch; parser supports xr174c0.ic7 v1.05 only")
    return swap_words(raw), {
        "model": "Yamaha MU50", "version": "1.05", "program_rom": "xr174c0.ic7",
        "source": source, "size_bytes": len(raw), "crc32": "%08X" % ROM_CRC32,
        "sha1": ROM_SHA1, "sha256": hashlib.sha256(raw).hexdigest(),
        "decode": "16-bit word byte-swap",
    }


def parse_voices(b):
    out, pos, base = [], O["voices"], O["voices"]
    for index in range(N["voices"]):
        if pos + 10 > len(b):
            raise ExtractionError("normal voice header outside firmware")
        level, switch = b[pos], b[pos + 1]
        if switch not in (1, 3):
            raise ExtractionError("unsupported element switch at voice %d" % index)
        count = switch.bit_length()
        name = b[pos + 2:pos + 10].decode("ascii", "replace").rstrip(" \0")
        voice = {"index": index, "offset": pos, "relative_offset": pos - base,
                 "name": name, "level": level, "element_switch": switch, "elements": []}
        for ei in range(count):
            p = pos + 10 + ei * 80
            if p + 80 > len(b):
                raise ExtractionError("normal voice element outside firmware")
            e = b[p:p + 80]
            wave = (e[0] << 7) | e[1]
            if wave >= N["sample_sets"]:
                raise ExtractionError("invalid Wave ID %d in voice %d" % (wave, index))
            voice["elements"].append({
                "index": ei, "offset": p, "wave_id": wave,
                "key_low": e[2], "key_high": e[3],
                "velocity_low": e[4], "velocity_high": e[5],
                "note_shift": e[15] - 64, "detune": e[16] - 64,
                "filter_cutoff": e[35], "filter_resonance": e[33],
                "pan": e[67], "amp_attack": e[71], "amp_decay1": e[72],
                "amp_decay2": e[73], "amp_release": e[74],
                "attack_address_offset": (e[77] << 7) | e[78],
                "raw_hex": e.hex(),
            })
        out.append(voice)
        pos += 10 + count * 80
    if pos > O["program_banks"]:
        raise ExtractionError("normal voice records overlap program-bank table")
    return out


def swp00_nominal_read_footprint(attack, loop, fmt, format_parameter=0):
    """Return byte offsets [first, end_exclusive) read by MAME's SWP00 stream.

    Offsets are relative to the 24-bit loop-anchor address. The model follows
    SWP00 keyon() and read_16/read_12/read_8/read_8c() for the nominal integer
    source-position sweep. It includes interpolation fetches, not arbitrary
    pitch-modulation overshoot.
    """
    if fmt == 3:  # DPCM: read_8c consumes compressed bytes at m_pos + 1.
        first = 1 - attack
        count = attack + loop
        if count == 0:
            # With start=loop=0, keyon still primes one compressed byte.
            count = 1
        return first, first + count, 0

    if fmt in (1, 2) and loop > 0:
        # MAME adds the low-six-bit loop adjustment to the fractional phase
        # at a PCM loop wrap. Preserve one possible extra source position as
        # the loop-phase guard when that field is nonzero. DPCM reuses these
        # bits as codec controls and does not use the loop adjustment.
        loop_wrap_guard_samples = 1 if (format_parameter & 0x3F) else 0
    else:
        loop_wrap_guard_samples = 0
    adjusted_loop = loop + loop_wrap_guard_samples

    if fmt == 2:  # PCM8: each step reads m_pos and m_pos + 1.
        first = -attack if attack else 0
        last_position = adjusted_loop - 1 if adjusted_loop else (-1 if attack else 0)
        return first, last_position + 2, loop_wrap_guard_samples

    if fmt == 1:  # PCM12: mirror the word reads selected by m_pos & 3.
        first_position = -attack if attack else 0
        last_position = adjusted_loop - 1 if adjusted_loop else (-1 if attack else 1)
        # For each m_pos phase: (lowest byte offset, end-exclusive offset)
        # within its six-byte/four-sample packed group.
        phase_reads = {
            0: (0, 4),  # read words at group +0 and +2
            1: (0, 6),  # read words at group +0, +2 and +4
            2: (2, 6),  # read words at group +2 and +4
            3: (4, 8),  # read words at group +4 and +6
        }
        first_byte = None
        end_byte = None
        for phase, (before, after) in phase_reads.items():
            first_at_phase = first_position + ((phase - first_position) % 4)
            if first_at_phase > last_position:
                continue
            last_at_phase = last_position - ((last_position - phase) % 4)
            low = (first_at_phase // 4) * 6 + before
            high = (last_at_phase // 4) * 6 + after
            first_byte = low if first_byte is None else min(first_byte, low)
            end_byte = high if end_byte is None else max(end_byte, high)
        if first_byte is None or end_byte is None:
            raise ExtractionError("empty PCM12 source-position footprint")
        return first_byte, end_byte, loop_wrap_guard_samples

    # Format code 0 is reserved/unused in the supported MU50 firmware.
    return None


def parse_sample_descriptor(d, index, offset):
    """Decode one 16-byte MU50 v1.05 firmware sample descriptor.

    This is the MU50 IC7 program-ROM format documented by MUTable. It is
    deliberately not the S-YXG50 TBL byte-12 convention or the SWP00 stream
    format-control register. Byte spans are calculated from the SWP00 reader,
    not from a generic bits-per-sample approximation.
    """
    if len(d) != 16:
        raise ExtractionError("MU50 sample descriptor must be exactly 16 bytes")

    attack, loop = u16(d, 4), u16(d, 7)
    fmt = d[12] >> 6
    control = d[12] & 0x3F
    anchor = int.from_bytes(d[9:12], "big")

    loop_phase_adjust = None
    dpcm_scale = None
    dpcm_offset_code = None
    dpcm_initial_offset = None

    if fmt == 1:
        encoding = "pcm12"
        loop_phase_adjust = control
    elif fmt == 2:
        encoding = "pcm8"
        loop_phase_adjust = control
    elif fmt == 3:
        encoding = "dpcm8"
        dpcm_scale = (control >> 2) & 0x07
        dpcm_offset_code = control & 0x03
        dpcm_initial_offset = (-7, -6, -4, 0)[dpcm_offset_code]
    else:
        encoding = "reserved"

    footprint = swp00_nominal_read_footprint(attack, loop, fmt, control)
    if footprint is None:
        data_start = None
        data_end = None
        span = None
        loop_wrap_guard_samples = 0
    else:
        first_offset, end_offset, loop_wrap_guard_samples = footprint
        data_start = anchor + first_offset
        data_end = anchor + end_offset
        span = end_offset - first_offset

    return {
        "index": index, "offset": offset, "attenuation": d[0],
        "root_key": s8(d[1]), "fine_tune": s8(d[2]),
        "attack_samples": attack, "loop_samples": loop,
        "loop_anchor": anchor, "format_code": fmt, "format": encoding,
        "format_byte": d[12], "format_parameter": control,
        "loop_phase_adjust_code": loop_phase_adjust,
        "loop_fraction_code": loop_phase_adjust,  # compatibility alias
        "loop_wrap_guard_samples": loop_wrap_guard_samples,
        "dpcm_scale_exponent": dpcm_scale,
        "dpcm_offset_code": dpcm_offset_code,
        "dpcm_initial_offset": dpcm_initial_offset,
        "unknown_byte_13": d[13], "key_low": d[14], "key_high": d[15],
        "data_start": data_start, "data_end_exclusive": data_end,
        "nominal_read_span_bytes": span,
        # Compatibility field: this is the actual nominal SWP00 read span,
        # not a generic extra-guard estimate. DPCM uses m_pos + 1.
        "encoded_bytes_with_guard": span,
        "read_footprint_model": "MAME_SWP00_nominal_source_positions",
    }


def parse_samples(b):
    rows = []
    for i in range(N["samples"]):
        p = O["samples"] + i * 16
        rows.append(parse_sample_descriptor(b[p:p + 16], i, p))
    return rows


def parse_sample_sets(b):
    table_size = N["samples"] * 16
    pointers = [u16(b, O["sample_sets"] + i * 2) for i in range(N["sample_sets"])]
    for wave, p in enumerate(pointers):
        if p % 16 or p > table_size:
            raise ExtractionError("invalid sample-set pointer for Wave ID %d" % wave)
    starts = sorted(set(pointers + [table_size]))
    next_start = {p: starts[i + 1] for i, p in enumerate(starts[:-1])}
    return [{
        "wave_id": wave, "sample_offset": p, "first_descriptor": p // 16,
        "descriptor_indices": list(range(p // 16, next_start.get(p, p) // 16)),
    } for wave, p in enumerate(pointers)]


def parse_banks(b, voices):
    by_offset = {v["relative_offset"]: v for v in voices}
    banks = []
    for bi, name in enumerate(BANK_NAMES):
        programs = []
        for pc in range(128):
            rel = u16(b, O["program_banks"] + bi * 256 + pc * 2) * 2
            voice = by_offset.get(rel)
            if voice is None:
                raise ExtractionError("program bank %d PC %d points outside voice table" % (bi, pc))
            programs.append({"program_change": pc, "program_number": pc + 1,
                             "voice_index": voice["index"], "voice_name": voice["name"],
                             "voice_offset": rel})
        banks.append({"index": bi, "name": name, "programs": programs})
    xg = b[O["bank_lists"] + 128:O["bank_lists"] + 256]
    selectors = []
    for lsb, bi in enumerate(xg):
        if bi != 255 and bi >= len(banks):
            raise ExtractionError("XG Bank LSB %d maps to invalid program bank %d" % (lsb, bi))
        selectors.append({"bank_msb": 0, "bank_lsb": lsb,
                          "program_bank_index": None if bi == 255 else bi,
                          "program_bank_name": None if bi == 255 else banks[bi]["name"]})
    return {"xg_bank_selectors": selectors, "program_banks": banks}


def parse_decoded(b):
    if len(b) != ROM_SIZE:
        raise ExtractionError("decoded firmware has wrong size")
    voices, samples = parse_voices(b), parse_samples(b)
    sets, banks = parse_sample_sets(b), parse_banks(b, voices)
    used_waves = {e["wave_id"] for v in voices for e in v["elements"]}
    used_samples = {i for w in used_waves for i in sets[w]["descriptor_indices"]}
    selectors = [x for x in banks["xg_bank_selectors"]
                 if x["program_bank_index"] not in (None, 0)]
    return {
        "schema": "MU50_V105_TABLES_1",
        "program_maps": banks, "normal_voices": voices,
        "sample_sets": sets, "sample_descriptors": samples,
        "summary": {
            "normal_voice_records": len(voices),
            "normal_voice_elements": sum(len(v["elements"]) for v in voices),
            "program_banks": len(banks["program_banks"]),
            "xg_bank_selectors": len(banks["xg_bank_selectors"]),
            "explicit_xg_expansion_selectors": len(selectors),
            "sample_descriptors": len(samples), "wave_ids": len(sets),
            "wave_ids_referenced_by_voices": len(used_waves),
            "sample_descriptors_referenced_by_voices": len(used_samples),
            "sample_format_counts": {
                fmt: sum(s["format"] == fmt for s in samples)
                for fmt in ("pcm12", "pcm8", "dpcm8", "reserved")
            },
        },
    }


def audit_wave1(report, path):
    data = pathlib.Path(path).read_bytes()
    if len(data) != 0x400000:
        raise ExtractionError("Wave ROM 1 must be exactly 4194304 bytes")
    unsupported = [s["index"] for s in report["sample_descriptors"]
                   if s["data_start"] is None or s["data_end_exclusive"] is None]
    bad = [s["index"] for s in report["sample_descriptors"]
           if s["data_start"] is not None and (
               s["data_start"] < 0 or s["data_end_exclusive"] > len(data))]
    return {"source": str(path), "size_bytes": len(data),
            "crc32": "%08X" % (zlib.crc32(data) & 0xffffffff),
            "sha1": hashlib.sha1(data).hexdigest(),
            "sha256": hashlib.sha256(data).hexdigest(),
            "out_of_range_descriptors": bad,
            "unsupported_format_descriptors": unsupported,
            "min_read_start_byte": min(
                (s["data_start"] for s in report["sample_descriptors"]
                 if s["data_start"] is not None), default=None),
            "max_read_end_byte_exclusive": max(
                (s["data_end_exclusive"] for s in report["sample_descriptors"]
                 if s["data_end_exclusive"] is not None), default=None),
            "all_ranges_in_bounds": not bad and not unsupported}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("firmware", type=pathlib.Path,
                    help="xr174c0.ic7 raw image or ZIP containing that member")
    ap.add_argument("--wave1", type=pathlib.Path,
                    help="optional combined 4 MiB Wave ROM 1 image for range validation")
    ap.add_argument("--json", type=pathlib.Path, required=True,
                    help="local JSON output path; do not commit extracted ROM tables")
    args = ap.parse_args()
    try:
        decoded, identity = read_rom(args.firmware)
        report = parse_decoded(decoded)
        report["firmware"] = identity
        if args.wave1:
            report["wave_rom1_audit"] = audit_wave1(report, args.wave1)
            if not report["wave_rom1_audit"]["all_ranges_in_bounds"]:
                raise ExtractionError("one or more sample ranges exceed Wave ROM 1")
        args.json.parent.mkdir(parents=True, exist_ok=True)
        args.json.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    except (OSError, zipfile.BadZipFile, ExtractionError) as exc:
        ap.error(str(exc))
    print(json.dumps({"output": str(args.json), "firmware": identity,
                      "summary": report["summary"],
                      "wave_rom1_audit": report.get("wave_rom1_audit")}, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
