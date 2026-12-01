#include "cs1x/swp00_midi_event_queue.hpp"

#include <limits>

namespace cs1x {
namespace {

bool validReleaseSpeeds(const Swp00ScheduledMidiEvent& event) noexcept {
    for (const auto speed : event.releaseSpeedByLayer) {
        if (speed > 0x7f)
            return false;
    }
    for (const auto speed : event.releaseSpeedByPart) {
        if (speed > 0x7f)
            return false;
    }
    return true;
}

bool validEvent(const Swp00ScheduledMidiEvent& event) noexcept {
    if (event.midiChannel > 15)
        return false;
    switch (event.type) {
    case Swp00MidiEventType::NoteOn:
        return event.note <= 127 && event.value <= 127 && validReleaseSpeeds(event);
    case Swp00MidiEventType::NoteOff:
        return event.note <= 127 && validReleaseSpeeds(event);
    case Swp00MidiEventType::SustainPedal:
        return event.value <= 127 && validReleaseSpeeds(event);
    case Swp00MidiEventType::AllNotesOff:
        return validReleaseSpeeds(event);
    case Swp00MidiEventType::PitchBend:
        return event.value <= 127 && event.valueLsb <= 127;
    case Swp00MidiEventType::ChannelAftertouch:
        return event.value <= 127;
    case Swp00MidiEventType::KeyAftertouch:
        return event.note <= 127 && event.value <= 127;
    case Swp00MidiEventType::ControlChange:
        return event.controller <= 127 && event.value <= 127 &&
               (event.controller != 64 || validReleaseSpeeds(event)) &&
               (event.controller != 121 || event.value == 0);
    case Swp00MidiEventType::ProgramChange:
        return event.value <= 127;
    }
    return false;
}

bool eventLess(const Swp00ScheduledMidiEvent& left,
               const Swp00ScheduledMidiEvent& right) noexcept {
    if (left.absoluteFrame != right.absoluteFrame)
        return left.absoluteFrame < right.absoluteFrame;
    return left.insertionOrder < right.insertionOrder;
}

} // namespace

bool Swp00MidiEventQueue::enqueue(
    const Swp00ScheduledMidiEvent& event) noexcept {
    if (count_ >= kCapacity ||
        nextInsertionOrder_ == std::numeric_limits<std::uint64_t>::max() ||
        !validEvent(event))
        return false;

    auto queued = event;
    queued.insertionOrder = nextInsertionOrder_++;
    queued.sampleOffset = 0;
    queued.late = false;

    std::size_t insertAt = count_;
    while (insertAt > 0 && eventLess(queued, events_[insertAt - 1])) {
        events_[insertAt] = events_[insertAt - 1];
        --insertAt;
    }
    events_[insertAt] = queued;
    ++count_;
    return true;
}

bool Swp00MidiEventQueue::popNextEventInBlock(
    std::uint64_t blockStart,
    std::size_t blockFrames,
    Swp00ScheduledMidiEvent& event) noexcept {
    if (count_ == 0 || blockFrames == 0 ||
        blockFrames > std::numeric_limits<std::uint64_t>::max() - blockStart)
        return false;

    const auto blockEnd = blockStart + static_cast<std::uint64_t>(blockFrames);
    if (events_[0].absoluteFrame >= blockEnd)
        return false;

    event = events_[0];
    event.late = event.absoluteFrame < blockStart;
    event.sampleOffset = event.late
        ? 0
        : static_cast<std::size_t>(event.absoluteFrame - blockStart);

    for (std::size_t i = 1; i < count_; ++i)
        events_[i - 1] = events_[i];
    --count_;
    return true;
}

void Swp00MidiEventQueue::clear() noexcept {
    count_ = 0;
    nextInsertionOrder_ = 0;
}

} // namespace cs1x
