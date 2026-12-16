#pragma once

#include <array>
#include <atomic>
#include <type_traits>
#include <cstddef>
#include <cstdint>

namespace cs1x {

enum class Swp00MidiEventType : std::uint8_t {
    NoteOn,
    NoteOff,
    SustainPedal,
    AllNotesOff,
    PitchBend,
    ChannelAftertouch,
    KeyAftertouch,
    ControlChange,
    ProgramChange,
    PanelControl
};

enum class Swp00PanelControl : std::uint8_t {
    OutputVolume,
    Attack,
    Release,
    Assign1,
    Cutoff,
    Resonance,
    Assign2,
    Assign1Selector,
    Scene,
    Mode,
    Layer,
    Part,
    DataParameter,
    DataEncoderUp,
    DataEncoderDown
};

struct Swp00ScheduledMidiEvent {
    Swp00MidiEventType type{Swp00MidiEventType::NoteOn};
    std::uint64_t absoluteFrame{};
    std::uint64_t insertionOrder{};
    std::uint8_t midiChannel{};
    std::uint8_t note{};
    // For PitchBend, valueLsb is the low 7 bits and value is the high 7 bits.
    // For Channel/Key Aftertouch, value is the 7-bit pressure.
    std::uint8_t value{};
    std::uint8_t valueLsb{};
    std::uint8_t controller{};
    Swp00PanelControl panelControl{Swp00PanelControl::OutputVolume};
    std::array<std::uint8_t, 4> releaseSpeedByLayer{};
    std::array<std::uint8_t, 16> releaseSpeedByPart{};
    std::size_t sampleOffset{};
    bool late{};
};

// Fixed-capacity, allocation-free MIDI event ordering by absolute audio frame.
// Equal-frame events retain enqueue order. This class is not internally
// synchronized: the producer and consumer must be serialized by the host.
class Swp00MidiEventQueue {
public:
    static constexpr std::size_t kCapacity = 1024;

    bool enqueue(const Swp00ScheduledMidiEvent& event) noexcept;

    // Pop the next event whose absolute frame is inside [blockStart, blockEnd).
    // Late events (absoluteFrame < blockStart) are clamped to sampleOffset 0
    // and marked late. Events exactly at blockEnd belong to the next block.
    bool popNextEventInBlock(
        std::uint64_t blockStart,
        std::size_t blockFrames,
        Swp00ScheduledMidiEvent& event) noexcept;

    std::size_t size() const noexcept { return count_; }
    bool empty() const noexcept { return count_ == 0; }
    void clear() noexcept;

private:
    std::array<Swp00ScheduledMidiEvent, kCapacity> events_{};
    std::size_t head_{};
    std::size_t count_{};

    std::size_t slot(std::size_t logicalIndex) const noexcept {
        return (head_ + logicalIndex) % kCapacity;
    }
    std::uint64_t nextInsertionOrder_{};
};


// Single-producer/single-consumer ingress queue for a host MIDI/UI thread
// feeding the audio thread. Exactly one producer and one consumer may access
// the queue concurrently. The consumer may peek, transfer into its private
// sample-sorted timeline, and only then discard the ingress slot.
class Swp00MidiEventSpscQueue {
public:
    // Keep short MIDI bursts (chords, dense arpeggios and controller runs)
    // queued across host callback boundaries rather than silently losing notes.
    static constexpr std::uint32_t kCapacity = 1024;
    static constexpr std::uint32_t kMask = kCapacity - 1;

    Swp00MidiEventSpscQueue() noexcept = default;
    Swp00MidiEventSpscQueue(const Swp00MidiEventSpscQueue&) = delete;
    Swp00MidiEventSpscQueue& operator=(const Swp00MidiEventSpscQueue&) = delete;

    bool enqueue(const Swp00ScheduledMidiEvent& event) noexcept;
    bool peek(Swp00ScheduledMidiEvent& event) const noexcept;
    bool discard() noexcept;
    bool dequeue(Swp00ScheduledMidiEvent& event) noexcept;

    std::size_t sizeApprox() const noexcept;
    bool emptyApprox() const noexcept { return sizeApprox() == 0; }

private:
    static_assert((kCapacity & (kCapacity - 1U)) == 0,
                  "SPSC queue capacity must be a power of two");
    static_assert(std::is_trivially_copyable<Swp00ScheduledMidiEvent>::value,
                  "SPSC payload must remain trivially copyable");
    static_assert(std::atomic<std::uint32_t>::is_always_lock_free,
                  "SPSC MIDI ingress requires lock-free 32-bit atomics");

    std::array<Swp00ScheduledMidiEvent, kCapacity> events_{};
    alignas(64) std::atomic<std::uint32_t> writeIndex_{0};
    alignas(64) std::atomic<std::uint32_t> readIndex_{0};
};

} // namespace cs1x
