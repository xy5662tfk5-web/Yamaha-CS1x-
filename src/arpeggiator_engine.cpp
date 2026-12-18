#include "cs1x/arpeggiator_engine.hpp"

#include <limits>

namespace cs1x {

Cs1xArpeggiatorEngine::Cs1xArpeggiatorEngine(
    std::uint8_t midiChannel) noexcept
    : midiChannel_(midiChannel <= 15 ? midiChannel : 0) {}

bool Cs1xArpeggiatorEngine::configureInternalClock(
    std::uint8_t subdivision,
    std::uint16_t tempoBpm,
    std::uint32_t sampleRate) noexcept {
    return clock_.configureInternal(subdivision, tempoBpm, sampleRate);
}

bool Cs1xArpeggiatorEngine::configureMidiClock(
    std::uint8_t subdivision) noexcept {
    return clock_.configureMidiClock(subdivision);
}

bool Cs1xArpeggiatorEngine::setPatternSelector(
    std::uint8_t selectorValue) noexcept {
    const auto* info = findCs1xArpeggiatorTypeInfo(selectorValue);
    if (info == nullptr)
        return false;

    switch (info->family) {
    case Cs1xArpeggiatorPatternFamily::Ascending:
    case Cs1xArpeggiatorPatternFamily::Descending:
    case Cs1xArpeggiatorPatternFamily::Random:
        patternSelector_ = selectorValue;
        octaveRange_ = info->octaveRange;
        patternFamily_ = info->family;
        hasPattern_ = true;
        resetPatternTraversal();
        return true;
    case Cs1xArpeggiatorPatternFamily::AscendingDescendingA:
    case Cs1xArpeggiatorPatternFamily::AscendingDescendingB:
    case Cs1xArpeggiatorPatternFamily::SpecialSequence:
        return false;
    }
    return false;
}

void Cs1xArpeggiatorEngine::setRandomSeed(std::uint64_t seed) noexcept {
    randomState_ = seed == 0 ? 0x9e3779b97f4a7c15ULL : seed;
    previousRandomIndex_ = kCandidateCapacity;
}

bool Cs1xArpeggiatorEngine::setSplitPointMidiNote(std::uint8_t note) noexcept {
    return input_.setSplitPointMidiNote(note);
}

bool Cs1xArpeggiatorEngine::setSplitEnabled(bool enabled) noexcept {
    return input_.setSplitEnabled(enabled);
}

void Cs1xArpeggiatorEngine::setHoldEnabled(bool enabled) noexcept {
    input_.setHoldEnabled(enabled);
}

bool Cs1xArpeggiatorEngine::setReleaseSpeeds(
    const std::array<std::uint8_t, 4>& speeds) noexcept {
    for (const auto speed : speeds) {
        if (speed > 0x7f)
            return false;
    }
    releaseSpeedByLayer_ = speeds;
    return true;
}

void Cs1xArpeggiatorEngine::start() noexcept {
    clock_.start();
    resetPatternTraversal();
}

void Cs1xArpeggiatorEngine::continuePlayback() noexcept {
    clock_.continuePlayback();
}

Cs1xArpeggiatorEngineStatus Cs1xArpeggiatorEngine::stop(
    std::uint64_t absoluteFrame,
    Cs1xArpeggiatorMidiBatch& output) noexcept {
    if (activeArpeggiatedNote_ && output.count >= output.events.size())
        return Cs1xArpeggiatorEngineStatus::OutputCapacityExceeded;

    clock_.stop();
    if (activeArpeggiatedNote_) {
        if (!appendNoteEvent(Swp00MidiEventType::NoteOff, absoluteFrame,
                             activeNote_, 0, output))
            return Cs1xArpeggiatorEngineStatus::OutputCapacityExceeded;
        activeArpeggiatedNote_ = false;
    }
    return Cs1xArpeggiatorEngineStatus::Accepted;
}

Cs1xArpeggiatorEngineResult Cs1xArpeggiatorEngine::noteOn(
    std::uint64_t absoluteFrame,
    std::uint8_t midiChannel,
    std::uint8_t note,
    std::uint8_t velocity,
    Cs1xArpeggiatorMidiBatch& output) noexcept {
    if (midiChannel != midiChannel_ || midiChannel > 15 ||
        note > 127 || velocity == 0 || velocity > 127)
        return {Cs1xArpeggiatorEngineStatus::InvalidInput,
                Cs1xArpeggiatorInputDisposition::Arpeggiated};

    const bool direct = input_.splitEnabled() && input_.hasSplitPoint() &&
                        note >= input_.splitPointMidiNote();
    if (direct) {
        if (output.count >= output.events.size())
            return {Cs1xArpeggiatorEngineStatus::OutputCapacityExceeded,
                    Cs1xArpeggiatorInputDisposition::Direct};
        std::size_t freeIndex = 0;
        while (freeIndex < directPresses_.size() && directPresses_[freeIndex].active)
            ++freeIndex;
        if (freeIndex >= directPresses_.size() ||
            nextDirectOrder_ == std::numeric_limits<std::uint64_t>::max())
            return {Cs1xArpeggiatorEngineStatus::InputCapacityExceeded,
                    Cs1xArpeggiatorInputDisposition::Direct};

        const auto result = input_.noteOn(midiChannel, note, velocity);
        if (!result.accepted())
            return {Cs1xArpeggiatorEngineStatus::InputCapacityExceeded,
                    result.disposition};

        directPresses_[freeIndex] = {true, note, nextDirectOrder_++};
        if (!appendNoteEvent(Swp00MidiEventType::NoteOn, absoluteFrame,
                             note, velocity, output))
            return {Cs1xArpeggiatorEngineStatus::OutputCapacityExceeded,
                    Cs1xArpeggiatorInputDisposition::Direct};
        return {Cs1xArpeggiatorEngineStatus::Accepted,
                Cs1xArpeggiatorInputDisposition::Direct};
    }

    const auto result = input_.noteOn(midiChannel, note, velocity);
    if (!result.accepted()) {
        return {result.status == Cs1xArpeggiatorInputStatus::CapacityExceeded
                    ? Cs1xArpeggiatorEngineStatus::InputCapacityExceeded
                    : Cs1xArpeggiatorEngineStatus::InvalidInput,
                result.disposition};
    }
    return {Cs1xArpeggiatorEngineStatus::Accepted,
            Cs1xArpeggiatorInputDisposition::Arpeggiated};
}

Cs1xArpeggiatorEngineResult Cs1xArpeggiatorEngine::noteOff(
    std::uint64_t absoluteFrame,
    std::uint8_t midiChannel,
    std::uint8_t note,
    Cs1xArpeggiatorMidiBatch& output) noexcept {
    if (midiChannel != midiChannel_ || midiChannel > 15 || note > 127)
        return {Cs1xArpeggiatorEngineStatus::InvalidInput,
                Cs1xArpeggiatorInputDisposition::Arpeggiated};
    if (output.count >= output.events.size())
        return {Cs1xArpeggiatorEngineStatus::OutputCapacityExceeded,
                Cs1xArpeggiatorInputDisposition::Arpeggiated};

    const auto result = input_.noteOff(midiChannel, note);
    if (!result.accepted()) {
        return {result.status == Cs1xArpeggiatorInputStatus::NoteNotFound
                    ? Cs1xArpeggiatorEngineStatus::NoteNotFound
                    : Cs1xArpeggiatorEngineStatus::InvalidInput,
                result.disposition};
    }

    if (result.disposition == Cs1xArpeggiatorInputDisposition::Direct) {
        std::size_t oldestIndex = directPresses_.size();
        std::uint64_t oldestOrder = std::numeric_limits<std::uint64_t>::max();
        for (std::size_t index = 0; index < directPresses_.size(); ++index) {
            const auto& press = directPresses_[index];
            if (press.active && press.note == note &&
                press.insertionOrder < oldestOrder) {
                oldestIndex = index;
                oldestOrder = press.insertionOrder;
            }
        }
        if (oldestIndex >= directPresses_.size())
            return {Cs1xArpeggiatorEngineStatus::NoteNotFound,
                    Cs1xArpeggiatorInputDisposition::Direct};
        directPresses_[oldestIndex].active = false;
        if (!appendNoteEvent(Swp00MidiEventType::NoteOff, absoluteFrame,
                             note, 0, output))
            return {Cs1xArpeggiatorEngineStatus::OutputCapacityExceeded,
                    Cs1xArpeggiatorInputDisposition::Direct};
        return {Cs1xArpeggiatorEngineStatus::Accepted,
                Cs1xArpeggiatorInputDisposition::Direct};
    }

    Cs1xArpeggiatorNoteSnapshot snapshot;
    if (!input_.copyArpeggiatedNotes(midiChannel_, snapshot))
        return {Cs1xArpeggiatorEngineStatus::InvalidInput,
                Cs1xArpeggiatorInputDisposition::Arpeggiated};
    if (snapshot.count == 0 && activeArpeggiatedNote_) {
        if (!appendNoteEvent(Swp00MidiEventType::NoteOff, absoluteFrame,
                             activeNote_, 0, output))
            return {Cs1xArpeggiatorEngineStatus::OutputCapacityExceeded,
                    Cs1xArpeggiatorInputDisposition::Arpeggiated};
        activeArpeggiatedNote_ = false;
        hasPreviousSnapshot_ = false;
        candidateCount_ = 0;
    }
    return {Cs1xArpeggiatorEngineStatus::Accepted,
            Cs1xArpeggiatorInputDisposition::Arpeggiated};
}

Cs1xArpeggiatorEngineStatus Cs1xArpeggiatorEngine::allNotesOff(
    std::uint64_t absoluteFrame,
    Cs1xArpeggiatorMidiBatch& output) noexcept {
    std::size_t directCount = 0;
    for (const auto& press : directPresses_) {
        if (press.active)
            ++directCount;
    }
    const std::size_t arpOffCount = activeArpeggiatedNote_ ? 1U : 0U;
    if (output.events.size() - output.count < directCount + arpOffCount)
        return Cs1xArpeggiatorEngineStatus::OutputCapacityExceeded;

    for (auto& press : directPresses_) {
        if (!press.active)
            continue;
        if (!appendNoteEvent(Swp00MidiEventType::NoteOff, absoluteFrame,
                             press.note, 0, output))
            return Cs1xArpeggiatorEngineStatus::OutputCapacityExceeded;
        press.active = false;
    }
    input_.allNotesOff(midiChannel_);
    if (activeArpeggiatedNote_) {
        appendNoteEvent(Swp00MidiEventType::NoteOff, absoluteFrame,
                        activeNote_, 0, output);
        activeArpeggiatedNote_ = false;
    }
    candidateCount_ = 0;
    hasPreviousSnapshot_ = false;
    return Cs1xArpeggiatorEngineStatus::Accepted;
}

bool Cs1xArpeggiatorEngine::processInternalBlock(
    std::uint64_t blockStartFrame,
    std::size_t blockFrames,
    Cs1xArpeggiatorMidiBatch& output) noexcept {
    Cs1xArpeggiatorStepBatch steps;
    if (!clock_.processInternalBlock(blockStartFrame, blockFrames, steps))
        return false;

    for (std::size_t index = 0; index < steps.count; ++index) {
        if (!processStep(steps.boundaries[index].absoluteFrame, output))
            return false;
    }
    return true;
}

bool Cs1xArpeggiatorEngine::onMidiClockPulse(
    std::uint64_t absoluteFrame,
    Cs1xArpeggiatorMidiBatch& output,
    bool& producedStep) noexcept {
    producedStep = false;
    Cs1xArpeggiatorStepBoundary boundary{};
    if (!clock_.onMidiClockPulse(absoluteFrame, boundary))
        return false;

    producedStep = true;
    return processStep(boundary.absoluteFrame, output);
}

bool Cs1xArpeggiatorEngine::appendNoteEvent(
    Swp00MidiEventType type,
    std::uint64_t frame,
    std::uint8_t note,
    std::uint8_t velocity,
    Cs1xArpeggiatorMidiBatch& output) const noexcept {
    Swp00ScheduledMidiEvent event{};
    event.type = type;
    event.absoluteFrame = frame;
    event.midiChannel = midiChannel_;
    event.note = note;
    event.value = velocity;
    event.releaseSpeedByLayer = releaseSpeedByLayer_;
    return output.append(event);
}

bool Cs1xArpeggiatorEngine::snapshotChanged(
    const Cs1xArpeggiatorNoteSnapshot& snapshot) const noexcept {
    if (!hasPreviousSnapshot_ || snapshot.count != previousSnapshot_.count)
        return true;
    for (std::size_t index = 0; index < snapshot.count; ++index) {
        const auto& a = snapshot.notes[index];
        const auto& b = previousSnapshot_.notes[index];
        if (a.note != b.note || a.velocity != b.velocity ||
            a.insertionOrder != b.insertionOrder)
            return true;
    }
    return false;
}

void Cs1xArpeggiatorEngine::sortCandidates() noexcept {
    for (std::size_t index = 1; index < candidateCount_; ++index) {
        const auto value = candidates_[index];
        std::size_t position = index;
        while (position > 0) {
            const auto& previous = candidates_[position - 1];
            const bool after =
                previous.note > value.note ||
                (previous.note == value.note &&
                 previous.insertionOrder > value.insertionOrder);
            if (!after)
                break;
            candidates_[position] = previous;
            --position;
        }
        candidates_[position] = value;
    }
}

bool Cs1xArpeggiatorEngine::buildCandidates() noexcept {
    Cs1xArpeggiatorNoteSnapshot snapshot;
    if (!input_.copyArpeggiatedNotes(midiChannel_, snapshot))
        return false;

    if (!snapshotChanged(snapshot))
        return true;

    previousSnapshot_ = snapshot;
    hasPreviousSnapshot_ = true;
    candidateCount_ = 0;
    for (std::size_t noteIndex = 0; noteIndex < snapshot.count; ++noteIndex) {
        const auto& held = snapshot.notes[noteIndex];
        for (std::uint8_t octave = 0; octave < octaveRange_; ++octave) {
            const auto transposed = static_cast<unsigned>(held.note) +
                                    static_cast<unsigned>(octave) * 12U;
            if (transposed > 127U)
                continue;
            if (candidateCount_ >= candidates_.size())
                return false;
            candidates_[candidateCount_++] = {
                static_cast<std::uint8_t>(transposed),
                held.velocity,
                held.insertionOrder
            };
        }
    }
    sortCandidates();
    nextAscendingIndex_ = 0;
    nextDescendingIndex_ = candidateCount_ == 0 ? 0 : candidateCount_ - 1;
    previousRandomIndex_ = kCandidateCapacity;
    return true;
}

std::uint64_t Cs1xArpeggiatorEngine::nextRandom() noexcept {
    // xorshift64*: deterministic and allocation-free for repeatable captures/tests.
    randomState_ ^= randomState_ >> 12;
    randomState_ ^= randomState_ << 25;
    randomState_ ^= randomState_ >> 27;
    return randomState_ * 0x2545f4914f6cdd1dULL;
}

bool Cs1xArpeggiatorEngine::selectNextCandidate(
    CandidateNote& candidate) noexcept {
    if (candidateCount_ == 0)
        return false;

    std::size_t index = 0;
    switch (patternFamily_) {
    case Cs1xArpeggiatorPatternFamily::Ascending:
        index = nextAscendingIndex_;
        nextAscendingIndex_ = (nextAscendingIndex_ + 1) % candidateCount_;
        break;
    case Cs1xArpeggiatorPatternFamily::Descending:
        index = nextDescendingIndex_;
        nextDescendingIndex_ = nextDescendingIndex_ == 0
            ? candidateCount_ - 1 : nextDescendingIndex_ - 1;
        break;
    case Cs1xArpeggiatorPatternFamily::Random:
        if (candidateCount_ == 1) {
            index = 0;
        } else {
            index = static_cast<std::size_t>(nextRandom() % (candidateCount_ - 1));
            if (index >= previousRandomIndex_)
                ++index;
        }
        previousRandomIndex_ = index;
        break;
    case Cs1xArpeggiatorPatternFamily::AscendingDescendingA:
    case Cs1xArpeggiatorPatternFamily::AscendingDescendingB:
    case Cs1xArpeggiatorPatternFamily::SpecialSequence:
        return false;
    }

    candidate = candidates_[index];
    return true;
}

bool Cs1xArpeggiatorEngine::processStep(
    std::uint64_t frame,
    Cs1xArpeggiatorMidiBatch& output) noexcept {
    if (!buildCandidates())
        return false;

    if (candidateCount_ == 0) {
        if (!activeArpeggiatedNote_)
            return true;
        if (!appendNoteEvent(Swp00MidiEventType::NoteOff, frame,
                             activeNote_, 0, output))
            return false;
        activeArpeggiatedNote_ = false;
        return true;
    }

    CandidateNote next{};
    if (!hasPattern_ || !selectNextCandidate(next))
        return false;

    if (activeArpeggiatedNote_) {
        if (!appendNoteEvent(Swp00MidiEventType::NoteOff, frame,
                             activeNote_, 0, output))
            return false;
    }
    if (!appendNoteEvent(Swp00MidiEventType::NoteOn, frame,
                         next.note, next.velocity, output))
        return false;

    activeArpeggiatedNote_ = true;
    activeNote_ = next.note;
    activeVelocity_ = next.velocity;
    return true;
}

void Cs1xArpeggiatorEngine::resetPatternTraversal() noexcept {
    nextAscendingIndex_ = 0;
    nextDescendingIndex_ = candidateCount_ == 0 ? 0 : candidateCount_ - 1;
    previousRandomIndex_ = kCandidateCapacity;
    hasPreviousSnapshot_ = false;
}

void Cs1xArpeggiatorEngine::clearDirectPresses() noexcept {
    for (auto& press : directPresses_)
        press.active = false;
}

} // namespace cs1x
