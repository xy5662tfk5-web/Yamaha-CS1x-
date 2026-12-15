#include "cs1x/dsp_preview_processor.hpp"

#include <algorithm>
#include <cmath>

namespace cs1x {
namespace {
constexpr double tau = 6.283185307179586476925286766559;
constexpr float tiny = 1.0e-20f;

float finiteSample(float value) noexcept {
    return std::isfinite(value) ? value : 0.0f;
}
} // namespace

DspPreviewPreset parseDspPreviewPreset(std::string_view value) noexcept {
    if (value == "room" || value == "Room") return DspPreviewPreset::Room;
    if (value == "hall" || value == "Hall") return DspPreviewPreset::Hall;
    if (value == "hall_chorus" || value == "Hall+Chorus" ||
        value == "HallChorus") return DspPreviewPreset::HallChorus;
    if (value == "chorus" || value == "Chorus") return DspPreviewPreset::Chorus;
    return DspPreviewPreset::Off;
}

std::string_view dspPreviewPresetName(DspPreviewPreset preset) noexcept {
    switch (preset) {
    case DspPreviewPreset::Room: return "Room";
    case DspPreviewPreset::Hall: return "Hall";
    case DspPreviewPreset::HallChorus: return "Hall + Chorus";
    case DspPreviewPreset::Chorus: return "Chorus";
    case DspPreviewPreset::Off:
    default: return "Off";
    }
}

void DspPreviewProcessor::configure(
    DspPreviewPreset preset, std::uint8_t wetPercent) noexcept {
    requestedWet_.store(std::min<std::uint8_t>(wetPercent, 60),
                        std::memory_order_release);
    requestedPreset_.store(static_cast<std::uint8_t>(preset),
                           std::memory_order_release);
}

void DspPreviewProcessor::Comb::configure(
    std::size_t delay, float feedbackValue, float dampingValue) noexcept {
    length = std::clamp<std::size_t>(delay, 1, combCapacity);
    feedback = std::clamp(feedbackValue, 0.0f, 0.92f);
    damping = std::clamp(dampingValue, 0.0f, 0.95f);
    cursor = 0;
    filterState = 0.0f;
}

void DspPreviewProcessor::Comb::reset() noexcept {
    buffer.fill(0.0f);
    cursor = 0;
    filterState = 0.0f;
}

float DspPreviewProcessor::Comb::process(float input) noexcept {
    const float delayed = buffer[cursor];
    filterState = delayed * (1.0f - damping) + filterState * damping;
    buffer[cursor] = finiteSample(input + filterState * feedback);
    if (++cursor >= length) cursor = 0;
    return delayed;
}

void DspPreviewProcessor::Allpass::configure(
    std::size_t delay, float feedbackValue) noexcept {
    length = std::clamp<std::size_t>(delay, 1, allpassCapacity);
    feedback = std::clamp(feedbackValue, 0.0f, 0.85f);
    cursor = 0;
}

void DspPreviewProcessor::Allpass::reset() noexcept {
    buffer.fill(0.0f);
    cursor = 0;
}

float DspPreviewProcessor::Allpass::process(float input) noexcept {
    const float delayed = buffer[cursor];
    const float output = delayed - input;
    buffer[cursor] = finiteSample(input + delayed * feedback);
    if (++cursor >= length) cursor = 0;
    return output;
}

void DspPreviewProcessor::ChorusLine::reset() noexcept {
    buffer.fill(0.0f);
    cursor = 0;
    phase = 0.0;
}

float DspPreviewProcessor::ChorusLine::process(
    float input, double phaseOffset) noexcept {
    constexpr double rateHz = 0.23;
    constexpr float baseDelay = 980.0f;
    constexpr float depth = 150.0f;

    buffer[cursor] = finiteSample(input);
    const double modulation = std::sin(phase + phaseOffset);
    const float delay = baseDelay + depth * static_cast<float>(modulation);
    const float readPosition = static_cast<float>(cursor) + chorusCapacity - delay;
    const auto index0 = static_cast<std::size_t>(readPosition) &
                        (chorusCapacity - 1);
    const auto index1 = (index0 + 1) & (chorusCapacity - 1);
    const float fraction = readPosition - std::floor(readPosition);
    const float delayed = buffer[index0] * (1.0f - fraction) +
                          buffer[index1] * fraction;

    cursor = (cursor + 1) & (chorusCapacity - 1);
    phase += tau * rateHz / static_cast<double>(sampleRate);
    if (phase >= tau) phase -= tau;
    return finiteSample(input * 0.68f + delayed * 0.32f);
}

void DspPreviewProcessor::ReverbChannel::configure(
    bool hall, bool right) noexcept {
    static constexpr std::array<std::size_t, 4> roomLeft{
        1116, 1188, 1277, 1356};
    static constexpr std::array<std::size_t, 4> roomRight{
        1139, 1211, 1300, 1379};
    static constexpr std::array<std::size_t, 4> hallLeft{
        1423, 1499, 1601, 1699};
    static constexpr std::array<std::size_t, 4> hallRight{
        1463, 1547, 1649, 1753};
    static constexpr std::array<std::size_t, 2> allpassLeft{
        225, 556};
    static constexpr std::array<std::size_t, 2> allpassRight{
        248, 579};

    const auto& delays = hall
        ? (right ? hallRight : hallLeft)
        : (right ? roomRight : roomLeft);
    const float feedback = hall ? 0.79f : 0.68f;
    const float damping = hall ? 0.24f : 0.32f;
    for (std::size_t i = 0; i < combs.size(); ++i)
        combs[i].configure(delays[i], feedback, damping);

    const auto& ap = right ? allpassRight : allpassLeft;
    allpasses[0].configure(ap[0], 0.50f);
    allpasses[1].configure(ap[1], 0.50f);
}

void DspPreviewProcessor::ReverbChannel::reset() noexcept {
    for (auto& comb : combs) comb.reset();
    for (auto& allpass : allpasses) allpass.reset();
}

float DspPreviewProcessor::ReverbChannel::process(float input) noexcept {
    float sum = 0.0f;
    for (auto& comb : combs) sum += comb.process(input);
    float output = sum * 0.25f;
    for (auto& allpass : allpasses) output = allpass.process(output);
    return finiteSample(output);
}

void DspPreviewProcessor::reset() noexcept {
    for (auto& channel : reverb_) channel.reset();
    for (auto& line : chorus_) line.reset();
    initialized_ = false;
    activePreset_ = DspPreviewPreset::Off;
}

void DspPreviewProcessor::adoptRequestedPreset() noexcept {
    const auto requested = static_cast<DspPreviewPreset>(
        requestedPreset_.load(std::memory_order_acquire));
    const auto wet = requestedWet_.load(std::memory_order_acquire);
    if (initialized_ && requested == activePreset_ &&
        std::abs(activeWet_ - static_cast<float>(wet) / 100.0f) < 0.0001f)
        return;

    activePreset_ = requested;
    activeWet_ = static_cast<float>(wet) / 100.0f;
    const bool hall = requested == DspPreviewPreset::Hall ||
                      requested == DspPreviewPreset::HallChorus;
    reverb_[0].configure(hall, false);
    reverb_[1].configure(hall, true);
    for (auto& channel : reverb_) channel.reset();
    for (auto& line : chorus_) line.reset();
    initialized_ = true;
}

float DspPreviewProcessor::chorusSample(
    std::size_t channel, float input) noexcept {
    const double offset = channel == 0 ? 0.0 : (tau * 0.25);
    return chorus_[channel].process(input, offset);
}

void DspPreviewProcessor::processInterleaved(
    float* stereo, std::size_t frames) noexcept {
    if (stereo == nullptr || frames == 0) return;
    adoptRequestedPreset();
    if (activePreset_ == DspPreviewPreset::Off || activeWet_ <= 0.0f)
        return;

    const float dryGain = 1.0f - activeWet_;
    const bool wantsChorus = activePreset_ == DspPreviewPreset::Chorus ||
                             activePreset_ == DspPreviewPreset::HallChorus;
    const bool wantsReverb = activePreset_ != DspPreviewPreset::Chorus;

    for (std::size_t frame = 0; frame < frames; ++frame) {
        const float dryLeft = finiteSample(stereo[frame * 2]);
        const float dryRight = finiteSample(stereo[frame * 2 + 1]);

        const float chorusLeft = wantsChorus
            ? chorusSample(0, dryLeft) : dryLeft;
        const float chorusRight = wantsChorus
            ? chorusSample(1, dryRight) : dryRight;

        const float wetLeft = wantsReverb
            ? reverb_[0].process(chorusLeft) : chorusLeft;
        const float wetRight = wantsReverb
            ? reverb_[1].process(chorusRight) : chorusRight;

        float effectLeft = wetLeft;
        float effectRight = wetRight;
        if (activePreset_ == DspPreviewPreset::HallChorus) {
            effectLeft = wetLeft * 0.78f + chorusLeft * 0.22f;
            effectRight = wetRight * 0.78f + chorusRight * 0.22f;
        }
        // The four parallel feedback combs can sum above unity on dense
        // piano material. Keep the software audition return conservative so
        // the preview does not clip the already mixed SWP00 output.
        constexpr float effectReturnGain = 0.45f;
        stereo[frame * 2] = finiteSample(
            dryLeft * dryGain + effectLeft * activeWet_ * effectReturnGain);
        stereo[frame * 2 + 1] = finiteSample(
            dryRight * dryGain + effectRight * activeWet_ * effectReturnGain);
    }

}

} // namespace cs1x
