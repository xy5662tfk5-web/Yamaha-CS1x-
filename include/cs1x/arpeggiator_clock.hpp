#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace cs1x {

enum class Cs1xArpeggiatorClockSource : std::uint8_t {
    InternalTempo,
    MidiClock
};

struct Cs1xArpeggiatorSubdivisionInfo {
    std::uint8_t selectorValue{};
    std::string_view noteValue{};
    std::uint8_t midiClockTicksPerStep{};
};

const Cs1xArpeggiatorSubdivisionInfo* findCs1xArpeggiatorSubdivisionInfo(
    std::uint8_t selectorValue) noexcept;

struct Cs1xArpeggiatorStepBoundary {
    // Absolute sample frame. A boundary may equal the end frame of a
    // processed block and then belongs to offset zero of the next block.
    std::uint64_t absoluteFrame{};
};

struct Cs1xArpeggiatorStepBatch {
    static constexpr std::size_t kCapacity = 256;
    std::array<Cs1xArpeggiatorStepBoundary, kCapacity> boundaries{};
    std::size_t count{};

    void clear() noexcept { count = 0; }
};

// Timing-only core. It does not choose notes, generate patterns, set gate
// lengths or enqueue MIDI events. The caller translates boundaries into
// note events once the note/pattern scheduler is implemented.
//
// Internal timing uses integer rational phase to avoid cumulative
// floating-point drift. External mode consumes MIDI Clock at 24 PPQN.
class Cs1xArpeggiatorClock {
public:
    static constexpr std::uint16_t kMinimumTempoBpm = 40;
    static constexpr std::uint16_t kMaximumTempoBpm = 240;
    static constexpr std::uint32_t kMinimumSampleRate = 8000;
    static constexpr std::uint32_t kMaximumSampleRate = 768000;
    // At the shortest supported subdivision and fastest tempo, this limit
    // produces fewer than 256 boundaries at the minimum supported sample rate.
    static constexpr std::size_t kMaximumInternalBlockFrames = 32768;

    bool configureInternal(std::uint8_t subdivision,
                           std::uint16_t tempoBpm,
                           std::uint32_t sampleRate) noexcept;
    bool configureMidiClock(std::uint8_t subdivision) noexcept;

    // Start resets phase. Continue resumes a paused partial subdivision.
    // Stop pauses without discarding the partial subdivision.
    void start() noexcept;
    void continuePlayback() noexcept;
    void stop() noexcept;
    void reset() noexcept;

    // Processes the frame-time interval covered by this block. A boundary
    // exactly at block end is returned for the next block. Returns false
    // without advancing state for invalid configuration, wrong clock source,
    // oversized blocks or frame-range overflow.
    bool processInternalBlock(std::uint64_t blockStartFrame,
                              std::size_t blockFrames,
                              Cs1xArpeggiatorStepBatch& output) noexcept;

    // Call once for each incoming MIDI Clock (F8) pulse with its host sample
    // timestamp. Returns true only when a subdivision boundary is reached.
    // MIDI Start maps to start(), Continue to continuePlayback(), Stop to stop().
    bool onMidiClockPulse(std::uint64_t absoluteFrame,
                          Cs1xArpeggiatorStepBoundary& boundary) noexcept;

    bool isConfigured() const noexcept { return configured_; }
    bool isRunning() const noexcept { return running_; }
    Cs1xArpeggiatorClockSource source() const noexcept { return source_; }
    std::uint8_t subdivision() const noexcept { return subdivision_; }
    std::uint8_t midiClockTicksPerStep() const noexcept {
        return midiClockTicksPerStep_;
    }
    std::uint16_t tempoBpm() const noexcept { return tempoBpm_; }
    std::uint32_t sampleRate() const noexcept { return sampleRate_; }

private:
    bool configured_{};
    bool running_{};
    Cs1xArpeggiatorClockSource source_{Cs1xArpeggiatorClockSource::InternalTempo};
    std::uint8_t subdivision_{};
    std::uint8_t midiClockTicksPerStep_{};
    std::uint16_t tempoBpm_{};
    std::uint32_t sampleRate_{};

    // Each output frame adds BPM * 24. A step occurs at sampleRate * 60 * ticks.
    std::uint64_t internalStepNumerator_{};
    std::uint64_t internalPhaseNumerator_{};
    std::uint32_t internalPhaseIncrement_{};
    std::uint8_t externalTicksSinceStep_{};
};

} // namespace cs1x
