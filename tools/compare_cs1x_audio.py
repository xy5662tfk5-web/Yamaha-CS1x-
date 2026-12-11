#!/usr/bin/env python3
"""Compare an uncompressed PCM capture from a real CS1x with an emulator WAV.

This tool reports measurements; it does not decide that two sounds are
perceptually or electrically equivalent. It deliberately does not resample,
normalize, denoise, or time-warp either input.
"""
from __future__ import annotations

import argparse
import array
import json
import math
import pathlib
import struct
import wave
from typing import Any


class AudioCompareError(ValueError):
    """Raised when input files cannot be compared without altering them."""


def _decode_pcm(raw: bytes, sample_width: int) -> array.array:
    values = array.array("d")
    if sample_width == 1:
        values.extend((sample - 128) / 128.0 for sample in raw)
    elif sample_width == 2:
        values.extend(sample / 32768.0 for (sample,) in struct.iter_unpack("<h", raw))
    elif sample_width == 3:
        for i in range(0, len(raw), 3):
            sample = raw[i] | (raw[i + 1] << 8) | (raw[i + 2] << 16)
            if sample & 0x800000:
                sample -= 0x1000000
            values.append(sample / 8388608.0)
    elif sample_width == 4:
        values.extend(sample / 2147483648.0 for (sample,) in struct.iter_unpack("<i", raw))
    else:
        raise AudioCompareError(f"unsupported PCM sample width: {sample_width}")
    return values


def read_pcm_wave(path: pathlib.Path) -> dict[str, Any]:
    """Read PCM WAV into per-channel float arrays in the [-1, 1) range."""
    try:
        with wave.open(str(path), "rb") as wav:
            channels = wav.getnchannels()
            sample_rate = wav.getframerate()
            sample_width = wav.getsampwidth()
            frame_count = wav.getnframes()
            compression = wav.getcomptype()
            compression_name = wav.getcompname()
            raw = wav.readframes(frame_count)
    except (OSError, wave.Error, EOFError) as exc:
        raise AudioCompareError(f"cannot read WAV {path}: {exc}") from exc

    if compression != "NONE":
        raise AudioCompareError(
            f"{path}: expected uncompressed PCM, got {compression_name} ({compression})"
        )
    if channels < 1 or sample_rate < 1:
        raise AudioCompareError(f"{path}: invalid channel count or sample rate")
    if sample_width not in (1, 2, 3, 4):
        raise AudioCompareError(
            f"{path}: supported integer PCM widths are 8/16/24/32 bit; got {sample_width * 8}"
        )
    bytes_per_frame = channels * sample_width
    if len(raw) != frame_count * bytes_per_frame:
        raise AudioCompareError(
            f"{path}: truncated WAV data ({len(raw)} bytes for {frame_count} frames)"
        )

    interleaved = _decode_pcm(raw, sample_width)
    per_channel = [array.array("d") for _ in range(channels)]
    for frame in range(frame_count):
        base = frame * channels
        for channel in range(channels):
            per_channel[channel].append(interleaved[base + channel])

    return {
        "path": str(path),
        "file": path.name,
        "channels": channels,
        "sample_rate_hz": sample_rate,
        "sample_width_bits": sample_width * 8,
        "frames": frame_count,
        "duration_seconds": frame_count / sample_rate,
        "samples": per_channel,
    }


def _db_ratio(numerator: float, denominator: float) -> float | None:
    if numerator <= 0.0 or denominator <= 0.0:
        return None
    return 20.0 * math.log10(numerator / denominator)


def _metrics(reference: array.array, emulator: array.array) -> dict[str, Any]:
    count = len(reference)
    if count == 0 or len(emulator) != count:
        raise AudioCompareError("internal error: metric buffers must have equal non-zero length")

    ref_mean = math.fsum(reference) / count
    emu_mean = math.fsum(emulator) / count
    ref_rms = math.sqrt(math.fsum(x * x for x in reference) / count)
    emu_rms = math.sqrt(math.fsum(x * x for x in emulator) / count)
    error_values = array.array("d", (emu - ref for ref, emu in zip(reference, emulator)))
    error_rms = math.sqrt(math.fsum(x * x for x in error_values) / count)
    max_error = max(abs(x) for x in error_values)

    covariance = math.fsum(
        (ref - ref_mean) * (emu - emu_mean)
        for ref, emu in zip(reference, emulator)
    )
    ref_variance = math.fsum((x - ref_mean) ** 2 for x in reference)
    emu_variance = math.fsum((x - emu_mean) ** 2 for x in emulator)
    correlation_denominator = math.sqrt(ref_variance * emu_variance)
    correlation = (
        covariance / correlation_denominator if correlation_denominator > 0.0 else None
    )

    return {
        "frames": count,
        "reference_dc_offset": ref_mean,
        "emulator_dc_offset": emu_mean,
        "reference_rms": ref_rms,
        "emulator_rms": emu_rms,
        "reference_peak": max(abs(x) for x in reference),
        "emulator_peak": max(abs(x) for x in emulator),
        "level_delta_db_emulator_vs_reference": _db_ratio(emu_rms, ref_rms),
        "error_rms": error_rms,
        "error_rms_dbfs": _db_ratio(error_rms, 1.0),
        "relative_error": error_rms / ref_rms if ref_rms > 0.0 else None,
        "snr_db": _db_ratio(ref_rms, error_rms),
        "max_absolute_error": max_error,
        "normalized_correlation": correlation,
    }


def compare_waves(
    reference_path: pathlib.Path,
    emulator_path: pathlib.Path,
    *,
    emulator_offset_frames: int = 0,
    requested_frames: int | None = None,
) -> dict[str, Any]:
    reference = read_pcm_wave(reference_path)
    emulator = read_pcm_wave(emulator_path)

    if reference["sample_rate_hz"] != emulator["sample_rate_hz"]:
        raise AudioCompareError(
            "sample rates differ; resampling is intentionally not performed "
            f"({reference['sample_rate_hz']} vs {emulator['sample_rate_hz']} Hz)"
        )
    if reference["channels"] != emulator["channels"]:
        raise AudioCompareError(
            "channel counts differ; compare matching mono/stereo captures "
            f"({reference['channels']} vs {emulator['channels']})"
        )

    if emulator_offset_frames >= 0:
        reference_start = 0
        emulator_start = emulator_offset_frames
    else:
        reference_start = -emulator_offset_frames
        emulator_start = 0

    available = min(
        reference["frames"] - reference_start,
        emulator["frames"] - emulator_start,
    )
    if available <= 0:
        raise AudioCompareError("the selected frame offset leaves no overlapping audio")
    compare_frames = available if requested_frames is None else requested_frames
    if compare_frames < 1:
        raise AudioCompareError("--frames must be greater than zero")
    if compare_frames > available:
        raise AudioCompareError(
            f"requested {compare_frames} frames but only {available} overlap at this offset"
        )

    channel_metrics = []
    ref_flat = array.array("d")
    emu_flat = array.array("d")
    for channel in range(reference["channels"]):
        ref = reference["samples"][channel][reference_start:reference_start + compare_frames]
        emu = emulator["samples"][channel][emulator_start:emulator_start + compare_frames]
        ref_flat.extend(ref)
        emu_flat.extend(emu)
        channel_metrics.append({"channel": channel + 1, **_metrics(ref, emu)})

    return {
        "format": "CS1X_AUDIO_COMPARE_V1",
        "reference": {key: value for key, value in reference.items() if key != "samples"},
        "emulator": {key: value for key, value in emulator.items() if key != "samples"},
        "alignment": {
            "emulator_offset_frames": emulator_offset_frames,
            "reference_start_frame": reference_start,
            "emulator_start_frame": emulator_start,
            "comparison_frames": compare_frames,
            "duration_seconds": compare_frames / reference["sample_rate_hz"],
        },
        "per_channel": channel_metrics,
        "aggregate_all_channels": _metrics(ref_flat, emu_flat),
        "interpretation": (
            "Objective PCM measurements only. No resampling, normalization, denoising, "
            "or time-warping was applied. Results do not establish perceptual, "
            "analog-path, or hardware equivalence."
        ),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=pathlib.Path, help="real CS1x PCM WAV capture")
    parser.add_argument("emulator", type=pathlib.Path, help="emulator PCM WAV render/capture")
    parser.add_argument(
        "--offset-frames", type=int, default=0,
        help="emulator start offset relative to reference; positive means emulator starts later",
    )
    parser.add_argument("--frames", type=int, help="number of overlapping frames to compare")
    parser.add_argument("--json-report", type=pathlib.Path, help="write the JSON report here")
    args = parser.parse_args()

    try:
        report = compare_waves(
            args.reference, args.emulator,
            emulator_offset_frames=args.offset_frames,
            requested_frames=args.frames,
        )
        if args.json_report is not None:
            report_path = args.json_report.resolve()
            if report_path in (args.reference.resolve(), args.emulator.resolve()):
                parser.error("--json-report must not overwrite either input WAV")
            if not report_path.parent.is_dir():
                parser.error(f"report directory does not exist: {report_path.parent}")
            report_path.write_text(
                json.dumps(report, indent=2, sort_keys=True) + "\n",
                encoding="utf-8",
            )
    except (AudioCompareError, OSError) as exc:
        parser.error(str(exc))

    print(json.dumps(report, indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
