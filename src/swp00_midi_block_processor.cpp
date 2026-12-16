#include "cs1x/swp00_midi_block_processor.hpp"

#include <limits>

namespace cs1x {
namespace {

bool applyQueuedPanelControl(
    Cs1xPanelBinding& panel,
    const Swp00ScheduledMidiEvent& event) noexcept {
    const char* name = nullptr;
    switch (event.panelControl) {
    case Swp00PanelControl::OutputVolume: name = "master_volume"; break;
    case Swp00PanelControl::Attack: name = "attack"; break;
    case Swp00PanelControl::Release: name = "release"; break;
    case Swp00PanelControl::Assign1: name = "assign1"; break;
    case Swp00PanelControl::Cutoff: name = "cutoff"; break;
    case Swp00PanelControl::Resonance: name = "resonance"; break;
    case Swp00PanelControl::Assign2: name = "assign2"; break;
    case Swp00PanelControl::Assign1Selector: name = "assign1_selector"; break;
    case Swp00PanelControl::Scene: name = "scene"; break;
    case Swp00PanelControl::Mode: name = "mode"; break;
    case Swp00PanelControl::Layer: name = "layer"; break;
    case Swp00PanelControl::Part: name = "part"; break;
    case Swp00PanelControl::DataParameter: name = "data_parameter"; break;
    case Swp00PanelControl::DataEncoderUp: name = "data_encoder_up"; break;
    case Swp00PanelControl::DataEncoderDown: name = "data_encoder_down"; break;
    default: return false;
    }
    const auto status = panel.handleControl(name, event.value);
    return status == Cs1xPanelStatus::Applied ||
           status == Cs1xPanelStatus::UnsupportedAssignment;
}

} // namespace

static Swp00MidiBlockResult renderSwp00MidiBlockImpl(
    Swp00& swp,
    Swp00VoiceDispatcher& dispatcher,
    Swp00MidiEventQueue& queue,
    const DecodedPerformance& performance,
    std::uint64_t blockStartFrame,
    float* left,
    float* right,
    std::size_t blockFrames,
    bool allowHypothesis,
    Cs1xPanelBinding* panel) {
    Swp00MidiBlockResult result;
    Swp00NoteOnResult noteOnScratch;
    Swp00NoteOffResult noteOffScratch;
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

    const auto renderSegment = [&](std::size_t offset, std::size_t frames) {
        if (frames == 0) return;
        swp.render(left + offset, right + offset, frames);
        if (panel) panel->applyOutputGain(left + offset, right + offset, frames);
    };

    std::size_t renderCursor = 0;
    Swp00ScheduledMidiEvent event{};
    while (queue.popNextEventInBlock(blockStartFrame, blockFrames, event)) {
        const auto eventOffset = event.sampleOffset;
        if (eventOffset > renderCursor) {
            const auto segmentFrames = eventOffset - renderCursor;
            renderSegment(renderCursor, segmentFrames);
            renderCursor = eventOffset;
        }

        ++result.eventsProcessed;
        if (event.late)
            ++result.lateEvents;

        bool accepted = true;
        switch (event.type) {
        case Swp00MidiEventType::NoteOn: {
            if (event.value == 0) {
                dispatcher.noteOffInto(
                    event.midiChannel, event.note, event.releaseSpeedByLayer,
                    noteOffScratch);
                accepted = noteOffScratch.status == Swp00NoteOffStatus::Released ||
                           noteOffScratch.status == Swp00NoteOffStatus::DeferredBySustain;
            } else {
                dispatcher.noteOnInto(
                    performance, event.midiChannel, event.note, event.value,
                    noteOnScratch, allowHypothesis);
                accepted = noteOnScratch.status == Swp00NoteOnStatus::Started ||
                           noteOnScratch.status == Swp00NoteOnStatus::PartiallyStarted;
            }
            break;
        }
        case Swp00MidiEventType::NoteOff: {
            dispatcher.noteOffInto(
                event.midiChannel, event.note, event.releaseSpeedByLayer,
                noteOffScratch);
            accepted = noteOffScratch.status == Swp00NoteOffStatus::Released ||
                       noteOffScratch.status == Swp00NoteOffStatus::DeferredBySustain;
            break;
        }
        case Swp00MidiEventType::SustainPedal: {
            const auto sustain = dispatcher.setSustainPedalRealtime(
                event.midiChannel, event.value);
            accepted = sustain.status != Swp00SustainStatus::InvalidMidiChannel;
            break;
        }
        case Swp00MidiEventType::AllNotesOff: {
            const auto allOff = dispatcher.allNotesOffRealtime(
                event.midiChannel, event.releaseSpeedByLayer);
            accepted = allOff.status == Swp00AllNotesOffStatus::Completed;
            break;
        }
        case Swp00MidiEventType::PitchBend: {
            const auto update = dispatcher.dispatchPerformancePitchBend(
                performance, event.midiChannel, event.valueLsb, event.value);
            accepted = update.accepted;
            break;
        }
        case Swp00MidiEventType::ControlChange: {
            if (panel != nullptr && event.controller == 1 &&
                panel->audioMode() == Cs1xPanelMode::Performance) {
                if (panel->sceneLocked()) {
                    const auto morph = panel->setSceneMorph(event.value);
                    accepted = morph == Cs1xPanelStatus::Applied ||
                               morph == Cs1xPanelStatus::UnsupportedAssignment;
                } else {
                    // Ordinary Performance MW filter/LFO transfers are not
                    // calibrated yet. Do not mutate inactive Multi state.
                    accepted = false;
                }
            } else {
                accepted = false;
            }
            break;
        }
        case Swp00MidiEventType::ChannelAftertouch:
        case Swp00MidiEventType::KeyAftertouch:
        case Swp00MidiEventType::ProgramChange:
            accepted = false; // Not yet mapped to verified Performance controls.
            break;
        case Swp00MidiEventType::PanelControl:
            accepted = panel && applyQueuedPanelControl(*panel, event);
            break;
        }
        if (!accepted)
            ++result.rejectedEvents;
    }

    if (renderCursor < blockFrames) {
        const auto segmentFrames = blockFrames - renderCursor;
        renderSegment(renderCursor, segmentFrames);
    }

    result.outputFrames = blockFrames;
    return result;
}

Swp00MidiBlockResult renderSwp00MidiBlock(
    Swp00& swp, Swp00VoiceDispatcher& dispatcher,
    Swp00MidiEventQueue& queue, const DecodedPerformance& performance,
    std::uint64_t blockStartFrame, float* left, float* right,
    std::size_t blockFrames, bool allowHypothesis) {
    return renderSwp00MidiBlockImpl(
        swp, dispatcher, queue, performance, blockStartFrame,
        left, right, blockFrames, allowHypothesis, nullptr);
}

static Swp00MidiBlockResult renderSwp00MultiPartMidiBlockImpl(
    Swp00& swp,
    Swp00VoiceDispatcher& dispatcher,
    Swp00MidiEventQueue& queue,
    MultiModeState& multi,
    std::uint64_t blockStartFrame,
    float* left,
    float* right,
    std::size_t blockFrames,
    bool allowHypothesis,
    Cs1xPanelBinding* panel) {
    Swp00MidiBlockResult result;
    Swp00NoteOnResult melodicNoteOnScratch;
    Swp00NoteOnResult drumNoteOnScratch;
    Swp00NoteOffResult noteOffScratch;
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

    const auto renderMultiSegment = [&](std::size_t offset,
                                         std::size_t frames) {
        if (frames == 0) return;
        if (!dispatcher.hasActiveMultiPartPortamento()) {
            swp.render(left + offset, right + offset, frames);
        } else {
            // Portamento is sample-frame based. Split only while an active ramp
            // exists; ordinary segments retain the SWP00 block renderer fast path.
            for (std::size_t frame = 0; frame < frames; ++frame) {
                dispatcher.advanceMultiPartPortamentoFrames(1);
                swp.render(left + offset + frame, right + offset + frame, 1);
            }
        }
        if (panel) panel->applyOutputGain(left + offset, right + offset, frames);
    };

    std::size_t renderCursor = 0;
    Swp00ScheduledMidiEvent event{};
    while (queue.popNextEventInBlock(blockStartFrame, blockFrames, event)) {
        const auto eventOffset = event.sampleOffset;
        if (eventOffset > renderCursor) {
            const auto segmentFrames = eventOffset - renderCursor;
            renderMultiSegment(renderCursor, segmentFrames);
            renderCursor = eventOffset;
        }

        ++result.eventsProcessed;
        if (event.late)
            ++result.lateEvents;

        bool accepted = true;
        switch (event.type) {
        case Swp00MidiEventType::NoteOn: {
            if (event.value == 0) {
                // MIDI velocity-zero Note On is a Note Off for the combined
                // melodic + Drum Setup voice group.
                dispatcher.noteOffMultiPartInto(
                    event.midiChannel, event.note, event.releaseSpeedByPart,
                    noteOffScratch);
                accepted = noteOffScratch.status == Swp00NoteOffStatus::Released ||
                           noteOffScratch.status == Swp00NoteOffStatus::DeferredBySustain;
                break;
            }

            // A single XG MIDI event may address melodic and Drum1/Drum2 Parts
            // sharing this channel. Start melodic Parts first, then merge drum
            // leases into the just-created key group so one Note Off reaches all
            // Parts exactly once.
            const auto heldBefore = dispatcher.heldNoteCount();
            dispatcher.noteOnMultiPartInto(
                multi, event.midiChannel, event.note, event.value,
                melodicNoteOnScratch, allowHypothesis);
            const bool melodicGroupCreated =
                dispatcher.heldNoteCount() > heldBefore;
            dispatcher.noteOnDrumSetupInto(
                multi, event.midiChannel, event.note, event.value,
                drumNoteOnScratch, allowHypothesis, melodicGroupCreated);

            const bool melodicStarted =
                melodicNoteOnScratch.status == Swp00NoteOnStatus::Started ||
                melodicNoteOnScratch.status == Swp00NoteOnStatus::PartiallyStarted;
            const bool drumsStarted =
                drumNoteOnScratch.status == Swp00NoteOnStatus::Started ||
                drumNoteOnScratch.status == Swp00NoteOnStatus::PartiallyStarted;
            accepted = melodicStarted || drumsStarted;
            break;
        }
        case Swp00MidiEventType::NoteOff: {
            dispatcher.noteOffMultiPartInto(
                event.midiChannel, event.note, event.releaseSpeedByPart,
                noteOffScratch);
            accepted = noteOffScratch.status == Swp00NoteOffStatus::Released ||
                       noteOffScratch.status == Swp00NoteOffStatus::DeferredBySustain;
            break;
        }
        case Swp00MidiEventType::SustainPedal: {
            // In XG Multi, Sustain is Part-specific CC64 rather than the
            // channel-global Performance pedal adapter.
            const auto sustain = dispatcher.dispatchMultiPartControlChange(
                multi, event.midiChannel, 64, event.value,
                event.releaseSpeedByPart);
            accepted = sustain.accepted();
            break;
        }
        case Swp00MidiEventType::AllNotesOff: {
            const auto allOff = dispatcher.allNotesOffMultiPartRealtime(
                event.midiChannel, event.releaseSpeedByPart);
            accepted = allOff.status == Swp00AllNotesOffStatus::Completed;
            break;
        }
        case Swp00MidiEventType::PitchBend: {
            const auto update = dispatcher.dispatchMultiPartPitchBend(
                multi, event.midiChannel, event.valueLsb, event.value);
            accepted = update.midiState.status == MultiPartMidiUpdateStatus::Applied ||
                       update.midiState.status == MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch;
            break;
        }
        case Swp00MidiEventType::ChannelAftertouch: {
            if (panel != nullptr && panel->audioMode() != Cs1xPanelMode::Multi) {
                accepted = false;
                break;
            }
            const auto update = dispatcher.dispatchMultiPartChannelAftertouch(
                multi, event.midiChannel, event.value);
            accepted = update.midiState.status == MultiPartMidiUpdateStatus::Applied ||
                       update.midiState.status == MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch;
            break;
        }
        case Swp00MidiEventType::KeyAftertouch: {
            if (panel != nullptr && panel->audioMode() != Cs1xPanelMode::Multi) {
                accepted = false;
                break;
            }
            const auto update = dispatcher.dispatchMultiPartKeyAftertouch(
                multi, event.midiChannel, event.note, event.value);
            accepted = update.midiState.status == MultiPartMidiUpdateStatus::Applied ||
                       update.midiState.status == MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch;
            break;
        }
        case Swp00MidiEventType::ControlChange: {
            // CC120 All Sound Off is immediate and deliberately differs
            // from the release-based CC123/124/125 note-off operation.
            if (event.controller == 120) {
                if (event.value != 0) {
                    accepted = false;
                } else {
                    const auto allSoundOff =
                        dispatcher.allSoundsOffMultiPart(event.midiChannel);
                    accepted =
                        allSoundOff.status == Swp00AllSoundOffStatus::Completed;
                }
                break;
            }

            // CS1x Channel Mode: All Notes Off and both Omni Mode changes
            // perform the same note-release action. They bypass Rcv CC.
            if (event.controller == 126 || event.controller == 127) {
                const bool validModeData =
                    event.controller == 126 ? event.value <= 16
                                            : event.value == 0;
                if (!validModeData) {
                    accepted = false;
                } else {
                    // CS1x Mono/Poly Channel Mode performs immediate All
                    // Sounds Off before changing the receiving Part states.
                    const auto allSoundOff = dispatcher.allSoundsOff(
                        event.midiChannel);
                    const auto modeUpdate = multi.applyMidiControlChange(
                        event.midiChannel, event.controller, event.value);
                    accepted =
                        allSoundOff.status == Swp00AllSoundOffStatus::Completed &&
                        (modeUpdate.status == MultiPartMidiUpdateStatus::Applied ||
                         modeUpdate.status == MultiPartMidiUpdateStatus::NoMatchingParts);
                }
                break;
            }

            if (event.controller == 123 || event.controller == 124 ||
                event.controller == 125) {
                if (event.value != 0) {
                    accepted = false;
                } else {
                    const auto allOff = dispatcher.allNotesOffMultiPartRealtime(
                        event.midiChannel, event.releaseSpeedByPart);
                    accepted = allOff.status == Swp00AllNotesOffStatus::Completed;
                }
                break;
            }

            if (event.controller == 6 || event.controller == 38 ||
                event.controller == 7 || event.controller == 10 ||
                event.controller == 64 ||
                event.controller == 66 || event.controller == 91 ||
                event.controller == 93 || event.controller == 94 ||
                event.controller == 96 || event.controller == 97 ||
                event.controller == 121) {
                const auto update = dispatcher.dispatchMultiPartControlChange(
                    multi, event.midiChannel, event.controller, event.value,
                    event.releaseSpeedByPart);
                accepted = update.accepted();
                break;
            }
            const auto update = multi.applyMidiControlChange(
                event.midiChannel, event.controller, event.value);
            accepted = update.status == MultiPartMidiUpdateStatus::Applied ||
                       update.status == MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch;
            break;
        }
        case Swp00MidiEventType::ProgramChange: {
            const auto update = multi.applyMidiProgramChange(
                event.midiChannel, event.value);
            accepted = update.status == MultiPartMidiUpdateStatus::Applied ||
                       update.status == MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch;
            break;
        }
        case Swp00MidiEventType::PanelControl:
            accepted = panel && applyQueuedPanelControl(*panel, event);
            break;
        }
        if (!accepted)
            ++result.rejectedEvents;
    }

    if (renderCursor < blockFrames) {
        const auto segmentFrames = blockFrames - renderCursor;
        renderMultiSegment(renderCursor, segmentFrames);
    }

    result.outputFrames = blockFrames;
    return result;
}


Swp00MidiBlockResult renderSwp00MultiPartMidiBlock(
    Swp00& swp, Swp00VoiceDispatcher& dispatcher,
    Swp00MidiEventQueue& queue, MultiModeState& multi,
    std::uint64_t blockStartFrame, float* left, float* right,
    std::size_t blockFrames, bool allowHypothesis) {
    return renderSwp00MultiPartMidiBlockImpl(
        swp, dispatcher, queue, multi, blockStartFrame,
        left, right, blockFrames, allowHypothesis, nullptr);
}

namespace {

std::size_t transferIngressEvents(
    Swp00MidiEventSpscQueue& ingress,
    Swp00MidiEventQueue& audioTimeline,
    bool& backpressured) noexcept {
    std::size_t transferred = 0;
    Swp00ScheduledMidiEvent event{};
    while (ingress.peek(event)) {
        // Do not discard a producer event until the audio-owned timeline has
        // accepted it. If full, leave it pending for the next callback.
        if (!audioTimeline.enqueue(event)) {
            backpressured = true;
            break;
        }
        if (!ingress.discard())
            break; // Only one consumer is permitted; protects misuse.
        ++transferred;
    }
    return transferred;
}

bool validRealtimeBlockArguments(
    std::uint64_t blockStartFrame, float* left, float* right,
    std::size_t blockFrames, Swp00MidiBlockResult& result) noexcept {
    if (blockFrames == 0)
        return false;
    if (left == nullptr || right == nullptr) {
        result.status = Swp00MidiBlockStatus::InvalidBuffer;
        return false;
    }
    if (blockFrames > std::numeric_limits<std::uint64_t>::max() - blockStartFrame) {
        result.status = Swp00MidiBlockStatus::FrameRangeOverflow;
        return false;
    }
    return true;
}

} // namespace

Swp00MidiBlockResult renderSwp00RealtimeMidiBlock(
    Swp00& swp,
    Swp00VoiceDispatcher& dispatcher,
    Swp00MidiEventSpscQueue& ingress,
    Swp00MidiEventQueue& audioTimeline,
    const DecodedPerformance& performance,
    std::uint64_t blockStartFrame,
    float* left,
    float* right,
    std::size_t blockFrames,
    bool allowHypothesis) {
    Swp00MidiBlockResult result;
    if (!validRealtimeBlockArguments(
            blockStartFrame, left, right, blockFrames, result))
        return result;

    result.ingressEventsTransferred =
        transferIngressEvents(ingress, audioTimeline, result.ingressBackpressured);
    auto rendered = renderSwp00MidiBlock(
        swp, dispatcher, audioTimeline, performance, blockStartFrame,
        left, right, blockFrames, allowHypothesis);
    rendered.ingressEventsTransferred = result.ingressEventsTransferred;
    rendered.ingressBackpressured = result.ingressBackpressured;
    return rendered;
}

Swp00MidiBlockResult renderSwp00RealtimeMultiPartMidiBlock(
    Swp00& swp,
    Swp00VoiceDispatcher& dispatcher,
    Swp00MidiEventSpscQueue& ingress,
    Swp00MidiEventQueue& audioTimeline,
    MultiModeState& multi,
    std::uint64_t blockStartFrame,
    float* left,
    float* right,
    std::size_t blockFrames,
    bool allowHypothesis) {
    Swp00MidiBlockResult result;
    if (!validRealtimeBlockArguments(
            blockStartFrame, left, right, blockFrames, result))
        return result;

    result.ingressEventsTransferred =
        transferIngressEvents(ingress, audioTimeline, result.ingressBackpressured);
    auto rendered = renderSwp00MultiPartMidiBlock(
        swp, dispatcher, audioTimeline, multi, blockStartFrame,
        left, right, blockFrames, allowHypothesis);
    rendered.ingressEventsTransferred = result.ingressEventsTransferred;
    rendered.ingressBackpressured = result.ingressBackpressured;
    return rendered;
}



Swp00MidiBlockResult renderSwp00RealtimePanelMidiBlock(
    Swp00& swp,
    Swp00VoiceDispatcher& dispatcher,
    Swp00MidiEventSpscQueue& ingress,
    Swp00MidiEventQueue& audioTimeline,
    const DecodedPerformance& performance,
    Cs1xPanelBinding& panel,
    std::uint64_t blockStartFrame,
    float* left,
    float* right,
    std::size_t blockFrames,
    bool allowHypothesis) {
    Swp00MidiBlockResult result;
    if (!validRealtimeBlockArguments(blockStartFrame, left, right, blockFrames, result))
        return result;
    result.ingressEventsTransferred =
        transferIngressEvents(ingress, audioTimeline, result.ingressBackpressured);
    auto rendered = renderSwp00MidiBlockImpl(
        swp, dispatcher, audioTimeline, performance, blockStartFrame,
        left, right, blockFrames, allowHypothesis, &panel);
    rendered.ingressEventsTransferred = result.ingressEventsTransferred;
    rendered.ingressBackpressured = result.ingressBackpressured;
    return rendered;
}

Swp00MidiBlockResult renderSwp00RealtimePanelMultiPartMidiBlock(
    Swp00& swp,
    Swp00VoiceDispatcher& dispatcher,
    Swp00MidiEventSpscQueue& ingress,
    Swp00MidiEventQueue& audioTimeline,
    MultiModeState& multi,
    Cs1xPanelBinding& panel,
    std::uint64_t blockStartFrame,
    float* left,
    float* right,
    std::size_t blockFrames,
    bool allowHypothesis) {
    Swp00MidiBlockResult result;
    if (!validRealtimeBlockArguments(blockStartFrame, left, right, blockFrames, result))
        return result;
    result.ingressEventsTransferred =
        transferIngressEvents(ingress, audioTimeline, result.ingressBackpressured);
    auto rendered = renderSwp00MultiPartMidiBlockImpl(
        swp, dispatcher, audioTimeline, multi, blockStartFrame,
        left, right, blockFrames, allowHypothesis, &panel);
    rendered.ingressEventsTransferred = result.ingressEventsTransferred;
    rendered.ingressBackpressured = result.ingressBackpressured;
    return rendered;
}

Swp00MidiBlockResult renderSwp00RealtimePanelModeBlock(
    Swp00& swp,
    Swp00VoiceDispatcher& dispatcher,
    Swp00MidiEventSpscQueue& ingress,
    Swp00MidiEventQueue& audioTimeline,
    const DecodedPerformance& performance,
    MultiModeState& multi,
    Cs1xPanelBinding& panel,
    std::uint64_t blockStartFrame,
    float* left,
    float* right,
    std::size_t blockFrames,
    bool allowHypothesis) {
    Swp00MidiBlockResult result;
    if (!validRealtimeBlockArguments(blockStartFrame, left, right, blockFrames, result))
        return result;

    result.ingressEventsTransferred =
        transferIngressEvents(ingress, audioTimeline, result.ingressBackpressured);

    Swp00NoteOnResult performanceNoteOn;
    Swp00NoteOnResult multiNoteOn;
    Swp00NoteOnResult drumNoteOn;
    Swp00NoteOffResult noteOff;
    std::size_t renderCursor = 0;
    Swp00ScheduledMidiEvent event{};

    const auto renderSegment = [&](std::size_t offset, std::size_t frames) {
        if (frames == 0)
            return;
        swp.render(left + offset, right + offset, frames);
        panel.applyOutputGain(left + offset, right + offset, frames);
    };

    const auto noteOffEitherMode = [&](const Swp00ScheduledMidiEvent& current) {
        dispatcher.noteOffEitherModeInto(
            current.midiChannel, current.note,
            current.releaseSpeedByLayer, current.releaseSpeedByPart, noteOff);
        return noteOff.status == Swp00NoteOffStatus::Released ||
               noteOff.status == Swp00NoteOffStatus::DeferredBySustain;
    };

    while (audioTimeline.popNextEventInBlock(
        blockStartFrame, blockFrames, event)) {
        if (event.sampleOffset > renderCursor) {
            renderSegment(renderCursor, event.sampleOffset - renderCursor);
            renderCursor = event.sampleOffset;
        }

        ++result.eventsProcessed;
        if (event.late)
            ++result.lateEvents;

        bool accepted = true;
        switch (event.type) {
        case Swp00MidiEventType::NoteOn: {
            if (event.value == 0) {
                accepted = noteOffEitherMode(event);
                break;
            }

            if (panel.audioMode() == Cs1xPanelMode::Multi) {
                const auto heldBefore = dispatcher.heldNoteCount();
                dispatcher.noteOnMultiPartInto(
                    multi, event.midiChannel, event.note, event.value,
                    multiNoteOn, allowHypothesis);
                const bool melodicGroupCreated =
                    dispatcher.heldNoteCount() > heldBefore;
                dispatcher.noteOnDrumSetupInto(
                    multi, event.midiChannel, event.note, event.value,
                    drumNoteOn, allowHypothesis, melodicGroupCreated);
                const bool melodicStarted =
                    multiNoteOn.status == Swp00NoteOnStatus::Started ||
                    multiNoteOn.status == Swp00NoteOnStatus::PartiallyStarted;
                const bool drumsStarted =
                    drumNoteOn.status == Swp00NoteOnStatus::Started ||
                    drumNoteOn.status == Swp00NoteOnStatus::PartiallyStarted;
                accepted = melodicStarted || drumsStarted;
            } else {
                dispatcher.noteOnInto(
                    performance, event.midiChannel, event.note, event.value,
                    performanceNoteOn, allowHypothesis);
                accepted =
                    performanceNoteOn.status == Swp00NoteOnStatus::Started ||
                    performanceNoteOn.status == Swp00NoteOnStatus::PartiallyStarted;
            }
            break;
        }
        case Swp00MidiEventType::NoteOff:
            accepted = noteOffEitherMode(event);
            break;

        case Swp00MidiEventType::SustainPedal: {
            // A mode switch can leave a deferred note in the previous engine.
            // Apply CC64 to both state machines so pedal-up can release it.
            const auto performanceSustain = dispatcher.setSustainPedalRealtime(
                event.midiChannel, event.value);
            const auto multiSustain = dispatcher.dispatchMultiPartControlChange(
                multi, event.midiChannel, 64, event.value,
                event.releaseSpeedByPart);
            accepted =
                performanceSustain.status != Swp00SustainStatus::InvalidMidiChannel &&
                (multiSustain.accepted() ||
                 multiSustain.midiState.status == MultiPartMidiUpdateStatus::NoMatchingParts);
            break;
        }

        case Swp00MidiEventType::AllNotesOff: {
            // CC123 must close notes that were started before a panel mode switch.
            const auto performanceOff = dispatcher.allNotesOffRealtime(
                event.midiChannel, event.releaseSpeedByLayer);
            const auto multiOff = dispatcher.allNotesOffMultiPartRealtime(
                event.midiChannel, event.releaseSpeedByPart);
            accepted =
                performanceOff.status == Swp00AllNotesOffStatus::Completed &&
                multiOff.status == Swp00AllNotesOffStatus::Completed;
            break;
        }

        case Swp00MidiEventType::PitchBend: {
            // Keep both stored wheel states current so an engine entered later
            // in this stream starts with the latest bend position.
            const auto performanceBend = dispatcher.dispatchPerformancePitchBend(
                performance, event.midiChannel, event.valueLsb, event.value);
            const auto multiBend = dispatcher.dispatchMultiPartPitchBend(
                multi, event.midiChannel, event.valueLsb, event.value);
            accepted = performanceBend.accepted ||
                multiBend.midiState.status == MultiPartMidiUpdateStatus::Applied ||
                multiBend.midiState.status == MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch ||
                multiBend.midiState.status == MultiPartMidiUpdateStatus::NoMatchingParts;
            break;
        }

        case Swp00MidiEventType::ChannelAftertouch: {
            if (panel.audioMode() != Cs1xPanelMode::Multi) {
                accepted = false;
                break;
            }
            const auto update = dispatcher.dispatchMultiPartChannelAftertouch(
                multi, event.midiChannel, event.value);
            accepted =
                update.midiState.status == MultiPartMidiUpdateStatus::Applied ||
                update.midiState.status == MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch ||
                update.midiState.status == MultiPartMidiUpdateStatus::NoMatchingParts;
            break;
        }

        case Swp00MidiEventType::KeyAftertouch: {
            if (panel.audioMode() != Cs1xPanelMode::Multi) {
                accepted = false;
                break;
            }
            const auto update = dispatcher.dispatchMultiPartKeyAftertouch(
                multi, event.midiChannel, event.note, event.value);
            accepted =
                update.midiState.status == MultiPartMidiUpdateStatus::Applied ||
                update.midiState.status == MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch ||
                update.midiState.status == MultiPartMidiUpdateStatus::NoMatchingParts;
            break;
        }

        case Swp00MidiEventType::ControlChange: {
            // On the CS1x, the Mod Wheel morphs between the stored Scene 1 and
            // Scene 2 snapshots only after either Scene button has activated
            // scene mode. In Live, leave CC1 to the normal Performance
            // modulation path rather than silently changing dormant Multi.
            if (event.controller == 1 &&
                panel.audioMode() == Cs1xPanelMode::Performance) {
                if (panel.sceneLocked()) {
                    const auto morph = panel.setSceneMorph(event.value);
                    accepted = morph == Cs1xPanelStatus::Applied ||
                               morph == Cs1xPanelStatus::UnsupportedAssignment;
                } else {
                    // Ordinary Performance Mod Wheel destinations (MW filter
                    // and LFO depths) still need the IC15/SWP00 transfer path.
                    // Reject explicitly rather than mutating inactive Multi.
                    accepted = false;
                }
                break;
            }

            // These CCs address XG Multi Part parameters. Until the matching
            // CS1x Performance-to-SWP00 control translators are calibrated,
            // reject them in Performance instead of mutating hidden Multi state.
            const bool multiPartOnlyController =
                event.controller == 6 || event.controller == 38 ||
                event.controller == 7 || event.controller == 10 ||
                event.controller == 66 || event.controller == 91 ||
                event.controller == 93 || event.controller == 94 ||
                event.controller == 96 || event.controller == 97;
            if (panel.audioMode() != Cs1xPanelMode::Multi &&
                multiPartOnlyController) {
                accepted = false;
                break;
            }

            // In Performance mode Bank Select belongs to the Performance
            // preset selector (MSB 63: Preset/User Performance), not to the
            // dormant XG Multi Part state. No Performance bank resolver is
            // installed yet, so report this path as unsupported rather than
            // mutating hidden Multi Parts.
            if ((event.controller == 0 || event.controller == 32) &&
                panel.audioMode() != Cs1xPanelMode::Multi) {
                accepted = false;
                break;
            }

            if (event.controller == 120) {
                // CC120 is immediate for every voice owner. This includes a
                // Performance note that remains held across a panel mode switch.
                const auto allSoundOff = dispatcher.allSoundsOff(event.midiChannel);
                accepted =
                    event.value == 0 &&
                    allSoundOff.status == Swp00AllSoundOffStatus::Completed;
                break;
            }

            if (event.controller == 121) {
                if (event.value != 0) {
                    accepted = false;
                } else {
                    // Reset both engines: the currently visible mode may not
                    // own every held/pending note after timestamped mode changes.
                    const auto performanceSustainReset =
                        dispatcher.setSustainPedalRealtime(event.midiChannel, 0);
                    const auto performancePitchReset =
                        dispatcher.dispatchPerformancePitchBend(
                            performance, event.midiChannel, 0, 64);
                    const auto multiReset =
                        dispatcher.dispatchMultiPartControlChange(
                            multi, event.midiChannel, 121, 0,
                            event.releaseSpeedByPart);
                    accepted =
                        performanceSustainReset.status !=
                            Swp00SustainStatus::InvalidMidiChannel &&
                        (multiReset.accepted() ||
                         multiReset.midiState.status ==
                            MultiPartMidiUpdateStatus::NoMatchingParts);
                    // An out-of-range Performance Bend Sensitivity prevents
                    // applying a pitch reset, but must not block controller
                    // reset of Sustain/Part latches.
                    (void)performancePitchReset;
                }
                break;
            }

            if (event.controller == 123 || event.controller == 124 ||
                event.controller == 125) {
                if (event.value != 0) {
                    accepted = false;
                } else {
                    const auto performanceOff = dispatcher.allNotesOffRealtime(
                        event.midiChannel, event.releaseSpeedByLayer);
                    const auto multiOff = dispatcher.allNotesOffMultiPartRealtime(
                        event.midiChannel, event.releaseSpeedByPart);
                    accepted =
                        performanceOff.status == Swp00AllNotesOffStatus::Completed &&
                        multiOff.status == Swp00AllNotesOffStatus::Completed;
                }
                break;
            }

            if (event.controller == 6 || event.controller == 38 ||
                event.controller == 7 || event.controller == 10 ||
                event.controller == 64 || event.controller == 66 ||
                event.controller == 91 || event.controller == 93 ||
                event.controller == 94 || event.controller == 96 ||
                event.controller == 97 || event.controller == 121) {
                const auto update = dispatcher.dispatchMultiPartControlChange(
                    multi, event.midiChannel, event.controller, event.value,
                    event.releaseSpeedByPart);
                accepted = update.accepted();
            } else {
                const auto update = multi.applyMidiControlChange(
                    event.midiChannel, event.controller, event.value);
                accepted =
                    update.status == MultiPartMidiUpdateStatus::Applied ||
                    update.status == MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch;
            }
            break;
        }

        case Swp00MidiEventType::ProgramChange: {
            if (panel.audioMode() != Cs1xPanelMode::Multi) {
                // Program Change in Performance mode selects a Performance
                // preset; that bank/program resolver is not present yet.
                // Never apply it to the inactive Multi Part program table.
                accepted = false;
            } else {
                const auto update = multi.applyMidiProgramChange(
                    event.midiChannel, event.value);
                accepted =
                    update.status == MultiPartMidiUpdateStatus::Applied ||
                    update.status == MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch;
            }
            break;
        }

        case Swp00MidiEventType::PanelControl:
            accepted = applyQueuedPanelControl(panel, event);
            break;
        }

        if (!accepted)
            ++result.rejectedEvents;
    }

    if (renderCursor < blockFrames)
        renderSegment(renderCursor, blockFrames - renderCursor);

    result.outputFrames = blockFrames;
    return result;
}

Swp00MidiBlockResult renderSwp00PanelMidiBlock(
    Swp00& swp,
    Swp00VoiceDispatcher& dispatcher,
    Swp00MidiEventQueue& queue,
    const DecodedPerformance& performance,
    Cs1xPanelBinding& panel,
    std::uint64_t blockStartFrame,
    float* left,
    float* right,
    std::size_t blockFrames,
    bool allowHypothesis) {
    return renderSwp00MidiBlockImpl(
        swp, dispatcher, queue, performance, blockStartFrame,
        left, right, blockFrames, allowHypothesis, &panel);
}

Swp00MidiBlockResult renderSwp00PanelMultiPartMidiBlock(
    Swp00& swp,
    Swp00VoiceDispatcher& dispatcher,
    Swp00MidiEventQueue& queue,
    MultiModeState& multi,
    Cs1xPanelBinding& panel,
    std::uint64_t blockStartFrame,
    float* left,
    float* right,
    std::size_t blockFrames,
    bool allowHypothesis) {
    return renderSwp00MultiPartMidiBlockImpl(
        swp, dispatcher, queue, multi, blockStartFrame,
        left, right, blockFrames, allowHypothesis, &panel);
}

} // namespace cs1x
