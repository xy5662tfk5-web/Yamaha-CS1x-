#include "cs1x/arpeggiator_clock.hpp"

#include <array>
#include <limits>

namespace cs1x {
namespace {

constexpr std::array<Cs1xArpeggiatorSubdivisionInfo, 10> kSubdivisions{{
    {0, "3/8", 36},
    {1, "1/4", 24},
    {2, "3/16", 18},
    {3, "1/6", 16},
    {4, "1/8", 12},
    {5, "3/32", 9},
    {6, "1/12", 8},
    {7, "1/16", 6},
    {8, "1/24", 4},
    {9, "1/32", 3}
}};

} // namespace

const Cs1xArpeggiatorSubdivisionInfo* findCs1xArpeggiatorSubdivisionInfo(
    std::uint8_t selectorValue) noexcept {
    if (selectorValue >= kSubdivisions.size())
        return nullptr;
    return &kSubdivisions[selectorValue];
}

bool Cs1xArpeggiatorClock::configureInternal(
    std::uint8_t subdivision,
    std::uint16_t tempoBpm,
    std::uint32_t sampleRate) noexcept {
    const auto* info = findCs1xArpeggiatorSubdivisionInfo(subdivision);
    if (info == nullptr ||
        tempoBpm < kMinimumTempoBpm ||
        tempoBpm > kMaximumTempoBpm ||
        sampleRate < kMinimumSampleRate ||
        sampleRate > kMaximumSampleRate)
        return false;

    source_ = Cs1xArpeggiatorClockSource::InternalTempo;
    subdivision_ = subdivision;
    midiClockTicksPerStep_ = info->midiClockTicksPerStep;
    tempoBpm_ = tempoBpm;
    sampleRate_ = sampleRate;
    internalStepNumerator_ =
        static_cast<std::uint64_t>(sampleRate) * 60U *
        static_cast<std::uint64_t>(midiClockTicksPerStep_);
    internalPhaseIncrement_ = static_cast<std::uint32_t>(tempoBpm) * 24U;
    internalPhaseNumerator_ = 0;
    externalTicksSinceStep_ = 0;
    configured_ = true;
    running_ = false;
    return true;
}

bool Cs1xArpeggiatorClock::configureMidiClock(
    std::uint8_t subdivision) noexcept {
    const auto* info = findCs1xArpeggiatorSubdivisionInfo(subdivision);
    if (info == nullptr)
        return false;

    source_ = Cs1xArpeggiatorClockSource::MidiClock;
    subdivision_ = subdivision;
    midiClockTicksPerStep_ = info->midiClockTicksPerStep;
    tempoBpm_ = 0;
    sampleRate_ = 0;
    internalStepNumerator_ = 0;
    internalPhaseIncrement_ = 0;
    internalPhaseNumerator_ = 0;
    externalTicksSinceStep_ = 0;
    configured_ = true;
    running_ = false;
    return true;
}

void Cs1xArpeggiatorClock::start() noexcept {
    if (!configured_)
        return;
    internalPhaseNumerator_ = 0;
    externalTicksSinceStep_ = 0;
    running_ = true;
}

void Cs1xArpeggiatorClock::continuePlayback() noexcept {
    if (configured_)
        running_ = true;
}

void Cs1xArpeggiatorClock::stop() noexcept {
    running_ = false;
}

void Cs1xArpeggiatorClock::reset() noexcept {
    running_ = false;
    internalPhaseNumerator_ = 0;
    externalTicksSinceStep_ = 0;
}

bool Cs1xArpeggiatorClock::processInternalBlock(
    std::uint64_t blockStartFrame,
    std::size_t blockFrames,
    Cs1xArpeggiatorStepBatch& output) noexcept {
    output.clear();

    if (!configured_ ||
        source_ != Cs1xArpeggiatorClockSource::InternalTempo ||
        blockFrames > kMaximumInternalBlockFrames ||
        static_cast<std::uint64_t>(blockFrames) >
            std::numeric_limits<std::uint64_t>::max() - blockStartFrame)
        return false;

    if (!running_ || blockFrames == 0)
        return true;

    for (std::size_t offset = 0; offset < blockFrames; ++offset) {
        internalPhaseNumerator_ += internalPhaseIncrement_;
        if (internalPhaseNumerator_ >= internalStepNumerator_) {
            internalPhaseNumerator_ -= internalStepNumerator_;
            output.boundaries[output.count++].absoluteFrame =
                blockStartFrame + static_cast<std::uint64_t>(offset) + 1U;
        }
    }

    return true;
}

bool Cs1xArpeggiatorClock::onMidiClockPulse(
    std::uint64_t absoluteFrame,
    Cs1xArpeggiatorStepBoundary& boundary) noexcept {
    if (!configured_ ||
        source_ != Cs1xArpeggiatorClockSource::MidiClock ||
        !running_)
        return false;

    ++externalTicksSinceStep_;
    if (externalTicksSinceStep_ < midiClockTicksPerStep_)
        return false;

    externalTicksSinceStep_ = 0;
    boundary.absoluteFrame = absoluteFrame;
    return true;
}

} // namespace cs1x
