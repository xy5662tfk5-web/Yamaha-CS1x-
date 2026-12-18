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

bool validPanelControl(const Swp00ScheduledMidiEvent& event) noexcept {
    switch (event.panelControl) {
    case Swp00PanelControl::Scene:
    case Swp00PanelControl::Mode:
        return event.value <= 2;
    case Swp00PanelControl::Layer:
        return event.value < 4;
    case Swp00PanelControl::Part:
        return event.value < 16;
    case Swp00PanelControl::Assign1Selector:
        return event.value <= 29;
    case Swp00PanelControl::DataParameter:
        return event.value < 0x29;
    case Swp00PanelControl::DataEncoderUp:
    case Swp00PanelControl::DataEncoderDown:
        return event.value >= 1 && event.value <= 127;
    case Swp00PanelControl::OutputVolume:
    case Swp00PanelControl::Attack:
    case Swp00PanelControl::Release:
    case Swp00PanelControl::Assign1:
    case Swp00PanelControl::Cutoff:
    case Swp00PanelControl::Resonance:
    case Swp00PanelControl::Assign2:
        return event.value <= 127;
    }
    return false;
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
    case Swp00MidiEventType::PanelControl:
        return validPanelControl(event);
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
    while (insertAt > 0 && eventLess(queued, events_[slot(insertAt - 1)]))
        --insertAt;

    // Keep the logical timeline sorted while allowing the consumer to pop in
    // O(1): only insertion shifts entries; the head advances on each pop.
    for (std::size_t i = count_; i > insertAt; --i)
        events_[slot(i)] = events_[slot(i - 1)];
    events_[slot(insertAt)] = queued;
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
    if (events_[head_].absoluteFrame >= blockEnd)
        return false;

    event = events_[head_];
    event.late = event.absoluteFrame < blockStart;
    event.sampleOffset = event.late
        ? 0
        : static_cast<std::size_t>(event.absoluteFrame - blockStart);

    head_ = (head_ + 1) % kCapacity;
    --count_;
    return true;
}

void Swp00MidiEventQueue::clear() noexcept {
    head_ = 0;
    count_ = 0;
    nextInsertionOrder_ = 0;
}


bool Swp00MidiEventSpscQueue::enqueue(
    const Swp00ScheduledMidiEvent& event) noexcept {
    if (!validEvent(event))
        return false;

    const auto write = writeIndex_.load(std::memory_order_relaxed);
    const auto read = readIndex_.load(std::memory_order_acquire);
    if (static_cast<std::uint32_t>(write - read) >= kCapacity)
        return false;

    auto queued = event;
    queued.insertionOrder = write;
    queued.sampleOffset = 0;
    queued.late = false;
    events_[write & kMask] = queued;
    writeIndex_.store(write + 1U, std::memory_order_release);
    return true;
}

bool Swp00MidiEventSpscQueue::peek(
    Swp00ScheduledMidiEvent& event) const noexcept {
    const auto read = readIndex_.load(std::memory_order_relaxed);
    const auto write = writeIndex_.load(std::memory_order_acquire);
    if (read == write)
        return false;
    event = events_[read & kMask];
    return true;
}

bool Swp00MidiEventSpscQueue::discard() noexcept {
    const auto read = readIndex_.load(std::memory_order_relaxed);
    const auto write = writeIndex_.load(std::memory_order_acquire);
    if (read == write)
        return false;
    readIndex_.store(read + 1U, std::memory_order_release);
    return true;
}

bool Swp00MidiEventSpscQueue::dequeue(
    Swp00ScheduledMidiEvent& event) noexcept {
    if (!peek(event))
        return false;
    return discard();
}

std::size_t Swp00MidiEventSpscQueue::sizeApprox() const noexcept {
    const auto write = writeIndex_.load(std::memory_order_acquire);
    const auto read = readIndex_.load(std::memory_order_acquire);
    const auto pending = static_cast<std::uint32_t>(write - read);
    // Concurrent snapshots can straddle a consumer update. Clamp this
    // diagnostic-only estimate rather than exposing unsigned underflow.
    return pending > kCapacity ? kCapacity : pending;
}

} // namespace cs1x
