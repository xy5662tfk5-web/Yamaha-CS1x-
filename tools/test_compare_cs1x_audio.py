import math
import pathlib
import tempfile
import unittest
import wave

from tools.compare_cs1x_audio import AudioCompareError, compare_waves


def write_pcm16(path: pathlib.Path, channels: list[list[int]], sample_rate: int = 44100) -> None:
    channel_count = len(channels)
    if not channels or len({len(channel) for channel in channels}) != 1:
        raise ValueError("test channels must have equal lengths")
    with wave.open(str(path), "wb") as wav:
        wav.setnchannels(channel_count)
        wav.setsampwidth(2)
        wav.setframerate(sample_rate)
        interleaved = bytearray()
        for frame in range(len(channels[0])):
            for channel in channels:
                interleaved.extend(int(channel[frame]).to_bytes(2, "little", signed=True))
        wav.writeframes(bytes(interleaved))


def write_pcm32(path: pathlib.Path, channels: list[list[int]], sample_rate: int = 44100) -> None:
    channel_count = len(channels)
    if not channels or len({len(channel) for channel in channels}) != 1:
        raise ValueError("test channels must have equal lengths")
    with wave.open(str(path), "wb") as wav:
        wav.setnchannels(channel_count)
        wav.setsampwidth(4)
        wav.setframerate(sample_rate)
        interleaved = bytearray()
        for frame in range(len(channels[0])):
            for channel in channels:
                interleaved.extend(int(channel[frame]).to_bytes(4, "little", signed=True))
        wav.writeframes(bytes(interleaved))


class CompareCs1xAudioTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self.temp.name)

    def tearDown(self):
        self.temp.cleanup()

    def test_identical_waves_have_zero_error_and_unit_correlation(self):
        values = [0, 1000, 2000, 1000, 0, -1000, -2000, -1000] * 4
        reference = self.root / "real.wav"
        emulator = self.root / "emu.wav"
        write_pcm16(reference, [values])
        write_pcm16(emulator, [values])
        result = compare_waves(reference, emulator)
        metrics = result["per_channel"][0]
        self.assertAlmostEqual(metrics["error_rms"], 0.0)
        self.assertAlmostEqual(metrics["normalized_correlation"], 1.0)
        self.assertEqual(result["alignment"]["comparison_frames"], len(values))

    def test_gain_difference_is_measured_without_normalization(self):
        values = [1000, -2000, 3000, -1000] * 4
        amplified = [value * 2 for value in values]
        reference = self.root / "real.wav"
        emulator = self.root / "emu.wav"
        write_pcm16(reference, [values])
        write_pcm16(emulator, [amplified])
        result = compare_waves(reference, emulator)
        self.assertAlmostEqual(
            result["per_channel"][0]["level_delta_db_emulator_vs_reference"],
            20.0 * math.log10(2.0), places=3,
        )
        self.assertAlmostEqual(result["per_channel"][0]["normalized_correlation"], 1.0)

    def test_positive_offset_aligns_delayed_emulator(self):
        values = [100, 1000, -200, -1800, 400, 3000]
        reference = self.root / "real.wav"
        emulator = self.root / "emu.wav"
        write_pcm16(reference, [values])
        write_pcm16(emulator, [[321, 123, *values]])
        result = compare_waves(reference, emulator, emulator_offset_frames=2)
        self.assertAlmostEqual(result["per_channel"][0]["error_rms"], 0.0)
        self.assertEqual(result["alignment"]["emulator_start_frame"], 2)

    def test_negative_offset_aligns_earlier_emulator(self):
        values = [100, 1000, -200, -1800, 400]
        reference = self.root / "real.wav"
        emulator = self.root / "emu.wav"
        write_pcm16(reference, [[321, 123, *values]])
        write_pcm16(emulator, [values])
        result = compare_waves(reference, emulator, emulator_offset_frames=-2)
        self.assertAlmostEqual(result["per_channel"][0]["error_rms"], 0.0)
        self.assertEqual(result["alignment"]["reference_start_frame"], 2)

    def test_rejects_sample_rate_mismatch(self):
        reference = self.root / "real.wav"
        emulator = self.root / "emu.wav"
        write_pcm16(reference, [[1, 2, 3]], sample_rate=44100)
        write_pcm16(emulator, [[1, 2, 3]], sample_rate=48000)
        with self.assertRaisesRegex(AudioCompareError, "sample rates differ"):
            compare_waves(reference, emulator)

    def test_rejects_channel_count_mismatch(self):
        reference = self.root / "real.wav"
        emulator = self.root / "emu.wav"
        write_pcm16(reference, [[1, 2, 3]])
        write_pcm16(emulator, [[1, 2, 3], [1, 2, 3]])
        with self.assertRaisesRegex(AudioCompareError, "channel counts differ"):
            compare_waves(reference, emulator)

    def test_reports_stereo_channels_independently(self):
        left = [100, -100, 200, -200]
        right = [300, -300, 400, -400]
        reference = self.root / "real.wav"
        emulator = self.root / "emu.wav"
        write_pcm16(reference, [left, right])
        write_pcm16(emulator, [left, list(reversed(right))])
        result = compare_waves(reference, emulator)
        self.assertEqual(len(result["per_channel"]), 2)
        self.assertAlmostEqual(result["per_channel"][0]["error_rms"], 0.0)
        self.assertGreater(result["per_channel"][1]["error_rms"], 0.0)


    def test_preserves_one_lsb_difference_in_32bit_pcm(self):
        values = [100_000_000, -100_000_000, 200_000_000, -200_000_000]
        incremented = [value + 1 for value in values]
        reference = self.root / "real-32bit.wav"
        emulator = self.root / "emu-32bit.wav"
        write_pcm32(reference, [values])
        write_pcm32(emulator, [incremented])
        result = compare_waves(reference, emulator)
        expected_error = 1.0 / 2147483648.0
        self.assertAlmostEqual(
            result["per_channel"][0]["error_rms"], expected_error, places=15
        )
        self.assertGreater(result["per_channel"][0]["error_rms"], 0.0)


if __name__ == "__main__":
    unittest.main()
