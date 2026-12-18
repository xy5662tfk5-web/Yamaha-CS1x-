#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace cs1x {

enum class Cs1xArpeggiatorInputDisposition : std::uint8_t {
    Arpeggiated,
    Direct
};

enum class Cs1xArpeggiatorInputStatus : std::uint8_t {
    Accepted,
    InvalidMidiData,
    CapacityExceeded,
    NoteNotFound
};

struct Cs1xArpeggiatorInputResult {
    Cs1xArpeggiatorInputStatus status{Cs1xArpeggiatorInputStatus::InvalidMidiData};
    Cs1xArpeggiatorInputDisposition disposition{
        Cs1xArpeggiatorInputDisposition::Arpeggiated
    };

    bool accepted() const noexcept {
        return status == Cs1xArpeggiatorInputStatus::Accepted;
    }
};

struct Cs1xArpeggiatorHeldNote {
    std::uint8_t midiChannel{};
    std::uint8_t note{};
    std::uint8_t velocity{};
    std::uint64_t insertionOrder{};
};

struct Cs1xArpeggiatorNoteSnapshot {
    static constexpr std::size_t kCapacity = 256;
    std::array<Cs1xArpeggiatorHeldNote, kCapacity> notes{};
    std::size_t count{};
};

// Captures Performance-mode keyboard/MIDI input for a later pattern scheduler.
// Note-on order and velocity are preserved; duplicate keys are separate FIFO
// presses. In Hold mode, the latest chord remains latched after key release
// and is replaced when the next chord begins.
//
// Split classification is configurable in MIDI note numbers. The caller
// supplies the note number corresponding to the instrument's displayed C3;
// this class does not assume a Yamaha octave-number convention.
class Cs1xArpeggiatorInputState {
public:
    static constexpr std::size_t kCapacity = 256;

    bool setSplitPointMidiNote(std::uint8_t midiNote) noexcept;
    bool setSplitEnabled(bool enabled) noexcept;
    void setHoldEnabled(bool enabled) noexcept;

    Cs1xArpeggiatorInputResult noteOn(std::uint8_t midiChannel,
                                      std::uint8_t note,
                                      std::uint8_t velocity) noexcept;
    Cs1xArpeggiatorInputResult noteOff(std::uint8_t midiChannel,
                                       std::uint8_t note) noexcept;

    // CC123 / mode cleanup helper. Clears physical and latched notes for one
    // input channel; direct-note Note Offs must still be handled by the caller.
    bool allNotesOff(std::uint8_t midiChannel) noexcept;
    void clear() noexcept;

    // Returns the current note collection in note-on order. In Hold mode,
    // this is the latched chord; otherwise it is the currently held key set.
    bool copyArpeggiatedNotes(std::uint8_t midiChannel,
                              Cs1xArpeggiatorNoteSnapshot& output) const noexcept;

    std::size_t physicalArpeggiatedNoteCount(
        std::uint8_t midiChannel) const noexcept;
    bool holdEnabled() const noexcept { return holdEnabled_; }
    bool splitEnabled() const noexcept { return splitEnabled_; }
    bool hasSplitPoint() const noexcept { return splitPointSet_; }
    std::uint8_t splitPointMidiNote() const noexcept { return splitPointMidiNote_; }

private:
    struct PressRecord {
        bool active{};
        bool arpeggiated{};
        std::uint8_t midiChannel{};
        std::uint8_t note{};
        std::uint8_t velocity{};
        std::uint64_t insertionOrder{};
    };

    struct LatchedRecord {
        bool active{};
        std::uint8_t midiChannel{};
        std::uint8_t note{};
        std::uint8_t velocity{};
        std::uint64_t insertionOrder{};
    };

    std::array<PressRecord, kCapacity> presses_{};
    std::array<LatchedRecord, kCapacity> latched_{};
    std::uint64_t nextInsertionOrder_{};

    bool holdEnabled_{};
    bool splitEnabled_{};
    bool splitPointSet_{};
    std::uint8_t splitPointMidiNote_{};

    std::size_t countLatchedNotesOtherChannels(
        std::uint8_t midiChannel) const noexcept;
    void clearLatchedNotes(std::uint8_t midiChannel) noexcept;
    void sortSnapshot(Cs1xArpeggiatorNoteSnapshot& output) const noexcept;
};

} // namespace cs1x
