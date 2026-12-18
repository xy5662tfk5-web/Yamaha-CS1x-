#pragma once

#include "cs1x/arpeggiator_clock.hpp"
#include "cs1x/arpeggiator_input_state.hpp"
#include "cs1x/swp00_midi_event_queue.hpp"
#include "cs1x/arpeggiator_type.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace cs1x {

enum class Cs1xArpeggiatorEngineStatus : std::uint8_t {
    Accepted,
    InvalidInput,
    InputCapacityExceeded,
    OutputCapacityExceeded,
    NoteNotFound,
    UnsupportedPattern,
    ClockUnavailable
};

struct Cs1xArpeggiatorEngineResult {
    Cs1xArpeggiatorEngineStatus status{Cs1xArpeggiatorEngineStatus::InvalidInput};
    Cs1xArpeggiatorInputDisposition disposition{
        Cs1xArpeggiatorInputDisposition::Arpeggiated
    };

    bool accepted() const noexcept {
        return status == Cs1xArpeggiatorEngineStatus::Accepted;
    }
};

struct Cs1xArpeggiatorMidiBatch {
    static constexpr std::size_t kCapacity = 1024;
    std::array<Swp00ScheduledMidiEvent, kCapacity> events{};
    std::size_t count{};

    void clear() noexcept { count = 0; }

    bool append(const Swp00ScheduledMidiEvent& event) noexcept {
        if (count >= kCapacity)
            return false;
        events[count++] = event;
        return true;
    }
};

// First connected pattern scheduler for CS1x Performance mode.
//
// Supported selectors are the documented UpOct1/2/4, DwOct1/2/4 and
// RandmOct1/2/4 families. Up-Down and named phrase patterns remain disabled
// until their precise endpoint/step data is verified.
//
// Policy boundary: generated notes use the input velocity unchanged and a
// full-step gate (previous Note Off then next Note On at the following step).
// Yamaha-specific gate percentages, accents and phrase timing are not guessed.
class Cs1xArpeggiatorEngine {
public:
    explicit Cs1xArpeggiatorEngine(std::uint8_t midiChannel = 0) noexcept;

    bool configureInternalClock(std::uint8_t subdivision,
                                std::uint16_t tempoBpm,
                                std::uint32_t sampleRate) noexcept;
    bool configureMidiClock(std::uint8_t subdivision) noexcept;

    bool setPatternSelector(std::uint8_t selectorValue) noexcept;
    void setRandomSeed(std::uint64_t seed) noexcept;
    bool setSplitPointMidiNote(std::uint8_t note) noexcept;
    bool setSplitEnabled(bool enabled) noexcept;
    void setHoldEnabled(bool enabled) noexcept;
    bool setReleaseSpeeds(const std::array<std::uint8_t, 4>& speeds) noexcept;

    void start() noexcept;
    void continuePlayback() noexcept;

    // Stop the arpeggiated note and pause the clock. Split/direct notes that
    // are physically held are not implicitly released; use allNotesOff().
    Cs1xArpeggiatorEngineStatus stop(
        std::uint64_t absoluteFrame,
        Cs1xArpeggiatorMidiBatch& output) noexcept;

    Cs1xArpeggiatorEngineResult noteOn(
        std::uint64_t absoluteFrame,
        std::uint8_t midiChannel,
        std::uint8_t note,
        std::uint8_t velocity,
        Cs1xArpeggiatorMidiBatch& output) noexcept;

    Cs1xArpeggiatorEngineResult noteOff(
        std::uint64_t absoluteFrame,
        std::uint8_t midiChannel,
        std::uint8_t note,
        Cs1xArpeggiatorMidiBatch& output) noexcept;

    Cs1xArpeggiatorEngineStatus allNotesOff(
        std::uint64_t absoluteFrame,
        Cs1xArpeggiatorMidiBatch& output) noexcept;

    // Appends generated Note Off/On messages for every clock boundary in the
    // block. Internal blocks are bounded by the clock's fixed maximum size.
    bool processInternalBlock(std::uint64_t blockStartFrame,
                              std::size_t blockFrames,
                              Cs1xArpeggiatorMidiBatch& output) noexcept;

    // External MIDI Clock path. Returns true when this pulse produced a step.
    bool onMidiClockPulse(std::uint64_t absoluteFrame,
                          Cs1xArpeggiatorMidiBatch& output,
                          bool& producedStep) noexcept;

    std::uint8_t midiChannel() const noexcept { return midiChannel_; }
    std::uint8_t patternSelector() const noexcept { return patternSelector_; }
    bool hasSupportedPattern() const noexcept { return hasPattern_; }
    const Cs1xArpeggiatorClock& clock() const noexcept { return clock_; }
    const Cs1xArpeggiatorInputState& inputState() const noexcept { return input_; }

private:
    struct CandidateNote {
        std::uint8_t note{};
        std::uint8_t velocity{};
        std::uint64_t insertionOrder{};
    };

    struct DirectPress {
        bool active{};
        std::uint8_t note{};
        std::uint64_t insertionOrder{};
    };

    static constexpr std::size_t kCandidateCapacity =
        Cs1xArpeggiatorNoteSnapshot::kCapacity * 4;

    std::uint8_t midiChannel_{};
    Cs1xArpeggiatorClock clock_{};
    Cs1xArpeggiatorInputState input_{};
    std::array<std::uint8_t, 4> releaseSpeedByLayer_{};

    std::uint8_t patternSelector_{};
    std::uint8_t octaveRange_{1};
    Cs1xArpeggiatorPatternFamily patternFamily_{
        Cs1xArpeggiatorPatternFamily::Ascending
    };
    bool hasPattern_{};

    std::array<DirectPress, Cs1xArpeggiatorInputState::kCapacity> directPresses_{};
    std::uint64_t nextDirectOrder_{};

    std::array<CandidateNote, kCandidateCapacity> candidates_{};
    std::size_t candidateCount_{};
    Cs1xArpeggiatorNoteSnapshot previousSnapshot_{};
    bool hasPreviousSnapshot_{};
    std::size_t nextAscendingIndex_{};
    std::size_t nextDescendingIndex_{};
    std::size_t previousRandomIndex_{kCandidateCapacity};
    std::uint64_t randomState_{0x9e3779b97f4a7c15ULL};

    bool activeArpeggiatedNote_{};
    std::uint8_t activeNote_{};
    std::uint8_t activeVelocity_{};

    bool appendNoteEvent(Swp00MidiEventType type,
                         std::uint64_t frame,
                         std::uint8_t note,
                         std::uint8_t velocity,
                         Cs1xArpeggiatorMidiBatch& output) const noexcept;
    bool buildCandidates() noexcept;
    bool snapshotChanged(const Cs1xArpeggiatorNoteSnapshot& snapshot) const noexcept;
    void sortCandidates() noexcept;
    std::uint64_t nextRandom() noexcept;
    bool selectNextCandidate(CandidateNote& candidate) noexcept;
    bool processStep(std::uint64_t frame,
                     Cs1xArpeggiatorMidiBatch& output) noexcept;
    void resetPatternTraversal() noexcept;
    void clearDirectPresses() noexcept;
};

} // namespace cs1x
