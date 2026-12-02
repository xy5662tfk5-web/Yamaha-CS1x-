#include "cs1x/swp00_audio_host.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>

namespace cs1x {

Cs1xSwp00AudioHost::Cs1xSwp00AudioHost(
    Swp00& swp,
    Swp00VoiceDispatcher& dispatcher,
    const DecodedPerformance& performance,
    MultiModeState& multi,
    Cs1xPanelBinding& panel,
    const std::array<std::uint8_t, 4>& releaseSpeedByLayer,
    const std::array<std::uint8_t, 16>& releaseSpeedByPart,
    bool allowHypothesis) noexcept
    : swp_(swp),
      dispatcher_(dispatcher),
      performance_(performance),
      multi_(multi),
      panel_(panel),
      releaseSpeedByLayer_(releaseSpeedByLayer),
      releaseSpeedByPart_(releaseSpeedByPart),
      allowHypothesis_(allowHypothesis) {
}

bool Cs1xSwp00AudioHost::prepare(
    std::size_t heldNoteGroups,
    std::size_t voicesPerHeldGroup) noexcept {
    if (prepared_)
        return true;
    prepared_ = dispatcher_.prepareRealtimeCapacity(
        heldNoteGroups, voicesPerHeldGroup);
    return prepared_;
}

Swp00HostInputStatus Cs1xSwp00AudioHost::enqueueEvent(
    const Swp00ScheduledMidiEvent& event,
    std::uint32_t frameOffset,
    bool nonBlocking) noexcept {
    if (nonBlocking) {
        if (producerLock_.test_and_set(std::memory_order_acquire))
            return Swp00HostInputStatus::ProducerBusy;
    } else {
        while (producerLock_.test_and_set(std::memory_order_acquire)) {
        }
    }

    const auto blockFrame = frameCursor_.load(std::memory_order_acquire);
    if (frameOffset > std::numeric_limits<std::uint64_t>::max() - blockFrame) {
        producerLock_.clear(std::memory_order_release);
        return Swp00HostInputStatus::FrameRangeOverflow;
    }
    auto timestamped = event;
    timestamped.absoluteFrame = blockFrame + frameOffset;
    const bool accepted = ingress_.enqueue(timestamped);
    producerLock_.clear(std::memory_order_release);
    return accepted ? Swp00HostInputStatus::Accepted
                    : Swp00HostInputStatus::QueueFull;
}

Swp00HostInputStatus Cs1xSwp00AudioHost::enqueueMidi(
    std::uint8_t status,
    std::uint8_t data1,
    std::uint8_t data2) noexcept {
    return enqueueMidiAtFrameOffset(status, data1, data2, 0);
}

Swp00HostInputStatus Cs1xSwp00AudioHost::enqueueMidiAtFrameOffset(
    std::uint8_t status,
    std::uint8_t data1,
    std::uint8_t data2,
    std::uint32_t frameOffset) noexcept {
    return enqueueMidiInternal(status, data1, data2, frameOffset, false);
}

Swp00HostInputStatus Cs1xSwp00AudioHost::enqueueMidiAtFrameOffsetNonBlocking(
    std::uint8_t status,
    std::uint8_t data1,
    std::uint8_t data2,
    std::uint32_t frameOffset) noexcept {
    return enqueueMidiInternal(status, data1, data2, frameOffset, true);
}

Swp00HostInputStatus Cs1xSwp00AudioHost::enqueueMidiInternal(
    std::uint8_t status,
    std::uint8_t data1,
    std::uint8_t data2,
    std::uint32_t frameOffset,
    bool nonBlocking) noexcept {
    if ((status & 0x80U) == 0 || data1 > 0x7f || data2 > 0x7f)
        return Swp00HostInputStatus::InvalidMessage;

    const auto command = static_cast<std::uint8_t>(status & 0xf0U);
    const auto channel = static_cast<std::uint8_t>(status & 0x0fU);
    Swp00ScheduledMidiEvent event{};
    event.midiChannel = channel;
    event.releaseSpeedByLayer = releaseSpeedByLayer_;
    event.releaseSpeedByPart = releaseSpeedByPart_;

    switch (command) {
    case 0x80:
        event.type = Swp00MidiEventType::NoteOff;
        event.note = data1;
        break;
    case 0x90:
        event.type = Swp00MidiEventType::NoteOn;
        event.note = data1;
        event.value = data2;
        break;
    case 0xa0:
        event.type = Swp00MidiEventType::KeyAftertouch;
        event.note = data1;
        event.value = data2;
        break;
    case 0xb0:
        event.controller = data1;
        event.value = data2;
        event.type = data1 == 64
            ? Swp00MidiEventType::SustainPedal
            : Swp00MidiEventType::ControlChange;
        break;
    case 0xc0:
        event.type = Swp00MidiEventType::ProgramChange;
        event.value = data1;
        break;
    case 0xd0:
        event.type = Swp00MidiEventType::ChannelAftertouch;
        event.value = data1;
        break;
    case 0xe0:
        event.type = Swp00MidiEventType::PitchBend;
        event.valueLsb = data1;
        event.value = data2;
        break;
    default:
        return Swp00HostInputStatus::InvalidMessage;
    }

    return enqueueEvent(event, frameOffset, nonBlocking);
}
Swp00HostInputStatus Cs1xSwp00AudioHost::enqueuePanelControl(
    const char* control,
    std::uint8_t value) noexcept {
    return enqueuePanelControlInternal(control, value, 0, false);
}

Swp00HostInputStatus Cs1xSwp00AudioHost::enqueuePanelControlAtFrameOffset(
    const char* control,
    std::uint8_t value,
    std::uint32_t frameOffset) noexcept {
    return enqueuePanelControlInternal(control, value, frameOffset, false);
}

Swp00HostInputStatus Cs1xSwp00AudioHost::enqueuePanelControlAtFrameOffsetNonBlocking(
    const char* control,
    std::uint8_t value,
    std::uint32_t frameOffset) noexcept {
    return enqueuePanelControlInternal(control, value, frameOffset, true);
}

Swp00HostInputStatus Cs1xSwp00AudioHost::enqueuePanelControlInternal(
    const char* control,
    std::uint8_t value,
    std::uint32_t frameOffset,
    bool nonBlocking) noexcept {
    if (control == nullptr || value > 127)
        return Swp00HostInputStatus::InvalidMessage;

    if (nonBlocking) {
        if (producerLock_.test_and_set(std::memory_order_acquire))
            return Swp00HostInputStatus::ProducerBusy;
    } else {
        while (producerLock_.test_and_set(std::memory_order_acquire)) {
        }
    }

    const auto frame = frameCursor_.load(std::memory_order_acquire);
    if (frameOffset > std::numeric_limits<std::uint64_t>::max() - frame) {
        producerLock_.clear(std::memory_order_release);
        return Swp00HostInputStatus::FrameRangeOverflow;
    }
    const bool accepted = panel_.queuePanelControl(
        ingress_, frame + frameOffset, control, value);
    producerLock_.clear(std::memory_order_release);
    return accepted ? Swp00HostInputStatus::Accepted
                    : Swp00HostInputStatus::QueueFull;
}

Swp00HostInputStatus Cs1xSwp00AudioHost::enqueuePanelNote(
    std::uint8_t note,
    bool pressed,
    std::uint8_t velocity) noexcept {
    if (note > 127 || velocity > 127)
        return Swp00HostInputStatus::InvalidMessage;

    while (producerLock_.test_and_set(std::memory_order_acquire)) {
    }
    const auto frame = frameCursor_.load(std::memory_order_acquire);
    const bool accepted = panel_.queuePanelNote(
        ingress_, frame, note, pressed, velocity,
        releaseSpeedByLayer_, releaseSpeedByPart_);
    producerLock_.clear(std::memory_order_release);
    return accepted ? Swp00HostInputStatus::Accepted
                    : Swp00HostInputStatus::QueueFull;
}

Swp00MidiBlockResult Cs1xSwp00AudioHost::renderInterleaved(
    float* output,
    std::size_t frameCount) noexcept {
    Swp00MidiBlockResult total;
    if (frameCount == 0)
        return total;
    if (output == nullptr) {
        total.status = Swp00MidiBlockStatus::InvalidBuffer;
        return total;
    }
    if (frameCount > std::numeric_limits<std::size_t>::max() / 2) {
        total.status = Swp00MidiBlockStatus::FrameRangeOverflow;
        return total;
    }
    if (!prepared_) {
        std::fill_n(output, frameCount * 2, 0.0f);
        total.status = Swp00MidiBlockStatus::InvalidBuffer;
        return total;
    }

    std::array<float, maxRenderChunkFrames> left{};
    std::array<float, maxRenderChunkFrames> right{};
    std::size_t rendered = 0;

    while (rendered < frameCount) {
        const auto chunk = std::min(
            maxRenderChunkFrames, frameCount - rendered);
        const auto blockStart = frameCursor_.load(std::memory_order_relaxed);
        if (chunk > std::numeric_limits<std::uint64_t>::max() - blockStart) {
            std::fill_n(output + rendered * 2,
                        (frameCount - rendered) * 2, 0.0f);
            total.status = Swp00MidiBlockStatus::FrameRangeOverflow;
            return total;
        }

        // Publish the next safe event boundary before entering the render
        // callback. Producers which arrive during this block are timestamped
        // at its end and consumed by the next block, never backdated into a
        // block whose ingress transfer has already run.
        frameCursor_.store(blockStart + chunk, std::memory_order_release);

        const auto result = renderSwp00RealtimePanelModeBlock(
            swp_, dispatcher_, ingress_, audioTimeline_,
            performance_, multi_, panel_, blockStart,
            left.data(), right.data(), chunk, allowHypothesis_);

        if (result.status != Swp00MidiBlockStatus::Rendered) {
            std::fill_n(output + rendered * 2,
                        (frameCount - rendered) * 2, 0.0f);
            total.status = result.status;
            return total;
        }

        for (std::size_t frame = 0; frame < chunk; ++frame) {
            output[(rendered + frame) * 2] = left[frame];
            output[(rendered + frame) * 2 + 1] = right[frame];
        }

        total.eventsProcessed += result.eventsProcessed;
        total.lateEvents += result.lateEvents;
        total.rejectedEvents += result.rejectedEvents;
        total.ingressEventsTransferred += result.ingressEventsTransferred;
        total.ingressBackpressured =
            total.ingressBackpressured || result.ingressBackpressured;
        rendered += chunk;
        total.outputFrames += chunk;
    }

    return total;
}

} // namespace cs1x
