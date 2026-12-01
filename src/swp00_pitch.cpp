#include "cs1x/swp00_pitch.hpp"

#include <cmath>
#include <cstdint>
#include <limits>

namespace cs1x {
namespace {

int signExtendExponent(std::uint16_t pitchWord) noexcept {
    int exponent = static_cast<int>((pitchWord >> 12) & 0x0fU);
    if ((exponent & 0x08) != 0)
        exponent -= 0x10;
    return exponent;
}

constexpr std::uint32_t kMaxPitchStep = (0x0fffU << 11);

} // namespace

std::uint32_t decodeSwp00PitchStep(std::uint16_t pitchWord) noexcept {
    const std::uint32_t mantissa = pitchWord & 0x0fffU;
    const int exponent = signExtendExponent(pitchWord);
    const unsigned shift = static_cast<unsigned>(8 + exponent);
    return (mantissa << shift) >> 4;
}

std::optional<std::uint16_t> encodeSwp00PitchStep(std::uint32_t targetStep) noexcept {
    if (targetStep == 0 || targetStep > kMaxPitchStep)
        return std::nullopt;

    std::uint64_t bestError = std::numeric_limits<std::uint64_t>::max();
    bool bestNormalized = false;
    std::uint16_t bestWord = 0;
    bool found = false;

    for (int exponent = -8; exponent <= 7; ++exponent) {
        const long double scale = std::ldexp(1.0L, exponent + 4);
        const long double ideal = static_cast<long double>(targetStep) / scale;
        const auto lower = static_cast<std::int64_t>(std::floor(ideal));

        for (std::int64_t mantissa = lower - 1; mantissa <= lower + 2; ++mantissa) {
            if (mantissa < 1 || mantissa > 0x0fff)
                continue;

            const auto m = static_cast<std::uint32_t>(mantissa);
            const auto word = static_cast<std::uint16_t>(
                (static_cast<std::uint16_t>(exponent & 0x0f) << 12) | m);
            const auto decoded = decodeSwp00PitchStep(word);
            if (decoded == 0)
                continue;

            const std::uint64_t error = decoded > targetStep
                ? static_cast<std::uint64_t>(decoded - targetStep)
                : static_cast<std::uint64_t>(targetStep - decoded);
            const bool normalized = (m & 0x0800U) != 0;
            if (!found || error < bestError ||
                (error == bestError && normalized && !bestNormalized)) {
                found = true;
                bestError = error;
                bestNormalized = normalized;
                bestWord = word;
            }
        }
    }

    return found ? std::optional<std::uint16_t>(bestWord) : std::nullopt;
}

std::optional<std::uint16_t> interpolateSwp00PitchWord(
    std::uint16_t startPitchWord,
    std::uint16_t targetPitchWord,
    std::uint32_t elapsedFrames,
    std::uint32_t totalFrames) noexcept {
    if (totalFrames == 0 || elapsedFrames >= totalFrames)
        return decodeSwp00PitchStep(targetPitchWord) != 0
            ? std::optional<std::uint16_t>(targetPitchWord) : std::nullopt;

    const auto startStep = decodeSwp00PitchStep(startPitchWord);
    const auto targetStep = decodeSwp00PitchStep(targetPitchWord);
    if (startStep == 0 || targetStep == 0)
        return std::nullopt;
    if (startStep == targetStep)
        return targetPitchWord;

    const long double progress =
        static_cast<long double>(elapsedFrames) /
        static_cast<long double>(totalFrames);
    const long double startLog =
        std::log2(static_cast<long double>(startStep));
    const long double targetLog =
        std::log2(static_cast<long double>(targetStep));
    const long double interpolated =
        std::exp2(startLog + (targetLog - startLog) * progress);
    if (!std::isfinite(interpolated) || interpolated < 0.5L ||
        interpolated > static_cast<long double>(kMaxPitchStep) + 0.5L)
        return std::nullopt;
    const auto step = static_cast<std::uint64_t>(std::llround(interpolated));
    if (step == 0 || step > kMaxPitchStep)
        return std::nullopt;
    return encodeSwp00PitchStep(static_cast<std::uint32_t>(step));
}

std::optional<std::uint16_t> transposeSwp00PitchWord(
    std::uint16_t rootPitchWord,
    std::int16_t semitoneOffset,
    std::int16_t fineTuneCents) noexcept {
    const std::uint32_t rootStep = decodeSwp00PitchStep(rootPitchWord);
    if (rootStep == 0)
        return std::nullopt;

    const long double semitones =
        static_cast<long double>(semitoneOffset) +
        static_cast<long double>(fineTuneCents) / 100.0L;
    const long double multiplier = std::exp2(semitones / 12.0L);
    if (!std::isfinite(multiplier) || multiplier <= 0.0L)
        return std::nullopt;

    const long double target = static_cast<long double>(rootStep) * multiplier;
    if (!std::isfinite(target) || target < 0.5L ||
        target > static_cast<long double>(kMaxPitchStep) + 0.5L)
        return std::nullopt;

    const auto rounded = static_cast<std::uint64_t>(std::llround(target));
    if (rounded == 0 || rounded > kMaxPitchStep)
        return std::nullopt;
    return encodeSwp00PitchStep(static_cast<std::uint32_t>(rounded));
}

std::optional<std::uint16_t> transposeSwp00PitchWordWithRpnTuning(
    std::uint16_t rootPitchWord,
    std::int16_t coarseTuneSemitones,
    std::int32_t fineTuneRpnDelta,
    std::int16_t modulationCents) noexcept {
    if (coarseTuneSemitones < -24 || coarseTuneSemitones > 24 ||
        fineTuneRpnDelta < -8192 || fineTuneRpnDelta > 8191)
        return std::nullopt;

    const std::uint32_t rootStep = decodeSwp00PitchStep(rootPitchWord);
    if (rootStep == 0)
        return std::nullopt;

    // RPN 00/01 has 14-bit centre 0x2000 and one step of 100/8192 cent.
    // Dividing that value by 100 cents/semitone gives fineTuneDelta/8192
    // semitones. Keep the fractional semitone here instead of rounding the
    // RPN parameter to whole cents.
    const long double semitones =
        static_cast<long double>(coarseTuneSemitones) +
        static_cast<long double>(fineTuneRpnDelta) / 8192.0L +
        static_cast<long double>(modulationCents) / 100.0L;
    const long double multiplier = std::exp2(semitones / 12.0L);
    if (!std::isfinite(multiplier) || multiplier <= 0.0L)
        return std::nullopt;

    const long double target =
        static_cast<long double>(rootStep) * multiplier;
    if (!std::isfinite(target) || target < 0.5L ||
        target > static_cast<long double>(kMaxPitchStep) + 0.5L)
        return std::nullopt;

    const auto rounded = static_cast<std::uint64_t>(std::llround(target));
    if (rounded == 0 || rounded > kMaxPitchStep)
        return std::nullopt;
    return encodeSwp00PitchStep(static_cast<std::uint32_t>(rounded));
}

std::optional<std::uint16_t> offsetSwp00PitchWordByDetuneTenthsHz(
    std::uint16_t basePitchWord,
    std::uint8_t midiNote,
    std::int16_t fineTuneCents,
    std::int16_t detuneTenthsHz) noexcept {
    if (midiNote > 127)
        return std::nullopt;
    const std::uint32_t baseStep = decodeSwp00PitchStep(basePitchWord);
    if (baseStep == 0)
        return std::nullopt;
    if (detuneTenthsHz == 0)
        return basePitchWord;

    // MIDI note frequency with the zone's already-applied fine tuning.
    const long double semitonePosition =
        (static_cast<long double>(midiNote) - 69.0L) +
        static_cast<long double>(fineTuneCents) / 100.0L;
    const long double baseFrequency =
        440.0L * std::exp2(semitonePosition / 12.0L);
    const long double targetFrequency =
        baseFrequency + static_cast<long double>(detuneTenthsHz) / 10.0L;
    if (!std::isfinite(baseFrequency) || baseFrequency <= 0.0L ||
        !std::isfinite(targetFrequency) || targetFrequency <= 0.0L)
        return std::nullopt;

    // SWP00 advances the sample position by the pitch step on every output
    // frame, so its phase increment scales linearly with playback frequency.
    const long double targetStep =
        static_cast<long double>(baseStep) * (targetFrequency / baseFrequency);
    if (!std::isfinite(targetStep) || targetStep < 0.5L ||
        targetStep > static_cast<long double>(kMaxPitchStep) + 0.5L)
        return std::nullopt;

    const auto rounded = static_cast<std::uint64_t>(std::llround(targetStep));
    if (rounded == 0 || rounded > kMaxPitchStep)
        return std::nullopt;
    return encodeSwp00PitchStep(static_cast<std::uint32_t>(rounded));
}

} // namespace cs1x
