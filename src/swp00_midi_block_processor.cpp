#include "cs1x/swp00_midi_block_processor.hpp"

#include <limits>

namespace cs1x {

Swp00MidiBlockResult renderSwp00MidiBlock(
    Swp00& swp,
    Swp00VoiceDispatcher& dispatcher,
    Swp00MidiEventQueue& queue,
    const DecodedPerformance& performance,
    std::uint64_t blockStartFrame,
    float* left,
    float* right,
    std::size_t blockFrames,
    bool allowHypothesis) {
    Swp00MidiBlockResult result;
    if (blockFrames == 0)
        return result;
    if (left == nullptr || right == nullptr) {
        result.status = Swp00MidiBlockStatus::InvalidBuffer;
        return result;
    }
    if (blockFrames > std::numeric_limits<std::uint64_t>::max() - blockStartFrame) {
        result.status = Swp00MidiBlockStatus::FrameRangeOverflow;
        return result;
    }

    std::size_t renderCursor = 0;
    Swp00ScheduledMidiEvent event{};
    while (queue.popNextEventInBlock(blockStartFrame, blockFrames, event)) {
        const auto eventOffset = event.sampleOffset;
        if (eventOffset > renderCursor) {
            const auto segmentFrames = eventOffset - renderCursor;
            swp.render(left + renderCursor, right + renderCursor, segmentFrames);
            renderCursor = eventOffset;
        }

        ++result.eventsProcessed;
        if (event.late)
            ++result.lateEvents;

        bool accepted = true;
        switch (event.type) {
        case Swp00MidiEventType::NoteOn: {
            const auto dispatched = dispatcher.dispatchMidiNoteOn(
                performance, event.midiChannel, event.note, event.value,
                event.releaseSpeedByLayer, allowHypothesis);
            if (dispatched.interpretedAsNoteOff) {
                accepted = dispatched.noteOff.status == Swp00NoteOffStatus::Released ||
                           dispatched.noteOff.status == Swp00NoteOffStatus::DeferredBySustain;
            } else {
                accepted = dispatched.noteOn.status == Swp00NoteOnStatus::Started ||
                           dispatched.noteOn.status == Swp00NoteOnStatus::PartiallyStarted;
            }
            break;
        }
        case Swp00MidiEventType::NoteOff: {
            const auto released = dispatcher.noteOff(
                event.midiChannel, event.note, event.releaseSpeedByLayer);
            accepted = released.status == Swp00NoteOffStatus::Released ||
                       released.status == Swp00NoteOffStatus::DeferredBySustain;
            break;
        }
        case Swp00MidiEventType::SustainPedal: {
            const auto sustain = dispatcher.setSustainPedal(
                event.midiChannel, event.value);
            accepted = sustain.status != Swp00SustainStatus::InvalidMidiChannel;
            break;
        }
        case Swp00MidiEventType::AllNotesOff: {
            const auto allOff = dispatcher.allNotesOff(
                event.midiChannel, event.releaseSpeedByLayer);
            accepted = allOff.status == Swp00AllNotesOffStatus::Completed;
            break;
        }
        }
        if (!accepted)
            ++result.rejectedEvents;
    }

    if (renderCursor < blockFrames) {
        const auto segmentFrames = blockFrames - renderCursor;
        swp.render(left + renderCursor, right + renderCursor, segmentFrames);
    }

    result.outputFrames = blockFrames;
    return result;
}

} // namespace cs1x
