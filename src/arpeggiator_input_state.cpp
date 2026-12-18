#include "cs1x/arpeggiator_input_state.hpp"

#include <limits>

namespace cs1x {

bool Cs1xArpeggiatorInputState::setSplitPointMidiNote(
    std::uint8_t midiNote) noexcept {
    if (midiNote > 127)
        return false;
    splitPointMidiNote_ = midiNote;
    splitPointSet_ = true;
    return true;
}

bool Cs1xArpeggiatorInputState::setSplitEnabled(bool enabled) noexcept {
    if (enabled && !splitPointSet_)
        return false;
    splitEnabled_ = enabled;
    return true;
}

void Cs1xArpeggiatorInputState::setHoldEnabled(bool enabled) noexcept {
    if (holdEnabled_ == enabled)
        return;

    if (!enabled) {
        for (auto& note : latched_)
            note.active = false;
        holdEnabled_ = false;
        return;
    }

    // Rebuild a complete latch snapshot from currently depressed
    // arpeggiated keys. At most kCapacity press records can be active.
    for (auto& note : latched_)
        note.active = false;

    std::size_t latchIndex = 0;
    for (const auto& press : presses_) {
        if (!press.active || !press.arpeggiated)
            continue;
        while (latchIndex < latched_.size() && latched_[latchIndex].active)
            ++latchIndex;
        if (latchIndex >= latched_.size())
            break;
        latched_[latchIndex] = {
            true, press.midiChannel, press.note,
            press.velocity, press.insertionOrder
        };
        ++latchIndex;
    }

    holdEnabled_ = true;
}

std::size_t Cs1xArpeggiatorInputState::physicalArpeggiatedNoteCount(
    std::uint8_t midiChannel) const noexcept {
    if (midiChannel > 15)
        return 0;

    std::size_t count = 0;
    for (const auto& press : presses_) {
        if (press.active && press.arpeggiated &&
            press.midiChannel == midiChannel)
            ++count;
    }
    return count;
}

std::size_t Cs1xArpeggiatorInputState::countLatchedNotesOtherChannels(
    std::uint8_t midiChannel) const noexcept {
    std::size_t count = 0;
    for (const auto& note : latched_) {
        if (note.active && note.midiChannel != midiChannel)
            ++count;
    }
    return count;
}

void Cs1xArpeggiatorInputState::clearLatchedNotes(
    std::uint8_t midiChannel) noexcept {
    for (auto& note : latched_) {
        if (note.active && note.midiChannel == midiChannel)
            note.active = false;
    }
}

Cs1xArpeggiatorInputResult Cs1xArpeggiatorInputState::noteOn(
    std::uint8_t midiChannel,
    std::uint8_t note,
    std::uint8_t velocity) noexcept {
    if (midiChannel > 15 || note > 127 || velocity == 0 || velocity > 127)
        return {Cs1xArpeggiatorInputStatus::InvalidMidiData,
                Cs1xArpeggiatorInputDisposition::Arpeggiated};

    if (nextInsertionOrder_ == std::numeric_limits<std::uint64_t>::max())
        return {Cs1xArpeggiatorInputStatus::CapacityExceeded,
                Cs1xArpeggiatorInputDisposition::Arpeggiated};

    std::size_t pressIndex = 0;
    while (pressIndex < presses_.size() && presses_[pressIndex].active)
        ++pressIndex;
    if (pressIndex >= presses_.size())
        return {Cs1xArpeggiatorInputStatus::CapacityExceeded,
                Cs1xArpeggiatorInputDisposition::Arpeggiated};

    const bool arpeggiated =
        !(splitEnabled_ && note >= splitPointMidiNote_);
    const auto disposition = arpeggiated
        ? Cs1xArpeggiatorInputDisposition::Arpeggiated
        : Cs1xArpeggiatorInputDisposition::Direct;

    std::size_t latchIndex = latched_.size();
    if (holdEnabled_ && arpeggiated) {
        if (physicalArpeggiatedNoteCount(midiChannel) == 0) {
            // Starting a new chord replaces this channel's previous latch.
            // Check other channels first so a full table cannot erase the
            // current chord and then fail to store its replacement.
            if (countLatchedNotesOtherChannels(midiChannel) >= latched_.size())
                return {Cs1xArpeggiatorInputStatus::CapacityExceeded,
                        disposition};
            clearLatchedNotes(midiChannel);
        }

        latchIndex = 0;
        while (latchIndex < latched_.size() && latched_[latchIndex].active)
            ++latchIndex;
        if (latchIndex >= latched_.size())
            return {Cs1xArpeggiatorInputStatus::CapacityExceeded,
                    disposition};
    }

    const auto order = nextInsertionOrder_++;
    presses_[pressIndex] = {
        true, arpeggiated, midiChannel, note, velocity, order
    };

    if (holdEnabled_ && arpeggiated) {
        latched_[latchIndex] = {
            true, midiChannel, note, velocity, order
        };
    }

    return {Cs1xArpeggiatorInputStatus::Accepted, disposition};
}

Cs1xArpeggiatorInputResult Cs1xArpeggiatorInputState::noteOff(
    std::uint8_t midiChannel,
    std::uint8_t note) noexcept {
    if (midiChannel > 15 || note > 127)
        return {Cs1xArpeggiatorInputStatus::InvalidMidiData,
                Cs1xArpeggiatorInputDisposition::Arpeggiated};

    std::size_t oldestIndex = presses_.size();
    std::uint64_t oldestOrder = std::numeric_limits<std::uint64_t>::max();
    for (std::size_t index = 0; index < presses_.size(); ++index) {
        const auto& press = presses_[index];
        if (press.active && press.midiChannel == midiChannel &&
            press.note == note && press.insertionOrder < oldestOrder) {
            oldestIndex = index;
            oldestOrder = press.insertionOrder;
        }
    }

    if (oldestIndex >= presses_.size())
        return {Cs1xArpeggiatorInputStatus::NoteNotFound,
                Cs1xArpeggiatorInputDisposition::Arpeggiated};

    const auto disposition = presses_[oldestIndex].arpeggiated
        ? Cs1xArpeggiatorInputDisposition::Arpeggiated
        : Cs1xArpeggiatorInputDisposition::Direct;
    presses_[oldestIndex].active = false;
    return {Cs1xArpeggiatorInputStatus::Accepted, disposition};
}

bool Cs1xArpeggiatorInputState::allNotesOff(
    std::uint8_t midiChannel) noexcept {
    if (midiChannel > 15)
        return false;

    for (auto& press : presses_) {
        if (press.active && press.midiChannel == midiChannel)
            press.active = false;
    }
    clearLatchedNotes(midiChannel);
    return true;
}

void Cs1xArpeggiatorInputState::clear() noexcept {
    for (auto& press : presses_)
        press.active = false;
    for (auto& note : latched_)
        note.active = false;
    nextInsertionOrder_ = 0;
}

bool Cs1xArpeggiatorInputState::copyArpeggiatedNotes(
    std::uint8_t midiChannel,
    Cs1xArpeggiatorNoteSnapshot& output) const noexcept {
    output.count = 0;
    if (midiChannel > 15)
        return false;

    if (holdEnabled_) {
        for (const auto& note : latched_) {
            if (!note.active || note.midiChannel != midiChannel)
                continue;
            output.notes[output.count++] = {
                note.midiChannel, note.note, note.velocity, note.insertionOrder
            };
        }
    } else {
        for (const auto& press : presses_) {
            if (!press.active || !press.arpeggiated ||
                press.midiChannel != midiChannel)
                continue;
            output.notes[output.count++] = {
                press.midiChannel, press.note, press.velocity,
                press.insertionOrder
            };
        }
    }

    sortSnapshot(output);
    return true;
}

void Cs1xArpeggiatorInputState::sortSnapshot(
    Cs1xArpeggiatorNoteSnapshot& output) const noexcept {
    for (std::size_t index = 1; index < output.count; ++index) {
        const auto value = output.notes[index];
        std::size_t position = index;
        while (position > 0 &&
               output.notes[position - 1].insertionOrder > value.insertionOrder) {
            output.notes[position] = output.notes[position - 1];
            --position;
        }
        output.notes[position] = value;
    }
}

} // namespace cs1x
