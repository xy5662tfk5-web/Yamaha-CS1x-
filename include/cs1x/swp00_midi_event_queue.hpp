#pragma once

#include <array>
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
    ProgramChange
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
    static constexpr std::size_t kCapacity = 256;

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

} // namespace cs1x
