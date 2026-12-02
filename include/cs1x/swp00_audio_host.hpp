#pragma once

#include "cs1x/panel_binding.hpp"
#include "cs1x/performance.hpp"
#include "cs1x/swp00.hpp"
#include "cs1x/swp00_midi_block_processor.hpp"
#include "cs1x/swp00_midi_event_queue.hpp"
#include "cs1x/swp00_voice_dispatcher.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace cs1x {

enum class Swp00HostInputStatus : std::uint8_t {
    Accepted,
    InvalidMessage,
    QueueFull,
    ProducerBusy,
    FrameRangeOverflow
};

// Shared host adapter for macOS AU and Standalone. All sample synthesis stays
// in the portable SWP00 core; this class only translates host MIDI/UI input,
// drains the single-producer ingress timeline and interleaves stereo float
// output for CoreAudio/AU.
//
// Construct and call prepare() before starting the audio device. The caller
// must keep all referenced core objects alive and must serialize map/model
// replacement against audio rendering. MIDI producers are serialized inside
// this adapter; the audio consumer never takes the producer lock.
//
// Release-speed bytes are not guessed. The host receives explicit values from
// its caller (which must obtain them from a verified CS1x/XG transfer profile).
// Hypothesis-only ROM/sample/voice fixtures are blocked by default; the test
// fixture may opt in explicitly.
class Cs1xSwp00AudioHost {
public:
    static constexpr std::size_t maxRenderChunkFrames = 512;

    Cs1xSwp00AudioHost(
        Swp00& swp,
        Swp00VoiceDispatcher& dispatcher,
        const DecodedPerformance& performance,
        MultiModeState& multi,
        Cs1xPanelBinding& panel,
        const std::array<std::uint8_t, 4>& releaseSpeedByLayer,
        const std::array<std::uint8_t, 16>& releaseSpeedByPart,
        bool allowHypothesis = false) noexcept;

    Cs1xSwp00AudioHost(const Cs1xSwp00AudioHost&) = delete;
    Cs1xSwp00AudioHost& operator=(const Cs1xSwp00AudioHost&) = delete;

    // Setup-time only: reserves dispatcher held-note/result storage before
    // the host starts the callback. Returns false when requested capacity
    // cannot be reserved or conflicts with an earlier preparation.
    bool prepare(std::size_t heldNoteGroups,
                 std::size_t voicesPerHeldGroup) noexcept;

    bool isPrepared() const noexcept { return prepared_; }
    std::uint64_t renderedFrameCount() const noexcept {
        return frameCursor_.load(std::memory_order_acquire);
    }

    // MIDI 1.0 channel voice input. Well-formed events are timestamped and
    // accepted into ingress; the audio-thread renderer validates support for
    // the active Performance/Multi mode and reports rejectedEvents per block.
    Swp00HostInputStatus enqueueMidi(
        std::uint8_t status,
        std::uint8_t data1,
        std::uint8_t data2) noexcept;

    // AU event callbacks provide a sample offset relative to the next render
    // block. Preserve that offset when enqueueing so Note On/Off and MIDI
    // controllers are applied at the same sample boundary inside SWP00.
    Swp00HostInputStatus enqueueMidiAtFrameOffset(
        std::uint8_t status,
        std::uint8_t data1,
        std::uint8_t data2,
        std::uint32_t frameOffset) noexcept;

    // Non-blocking producer variant for AU event callbacks that may execute
    // on the host's real-time render thread. Returns ProducerBusy rather than
    // spinning when a UI/CoreMIDI producer is currently holding the SPSC gate.
    Swp00HostInputStatus enqueueMidiAtFrameOffsetNonBlocking(
        std::uint8_t status,
        std::uint8_t data1,
        std::uint8_t data2,
        std::uint32_t frameOffset) noexcept;

    // Panel actions use the same audio-frame timeline as external MIDI.
    Swp00HostInputStatus enqueuePanelControl(
        const char* control, std::uint8_t value) noexcept;

    Swp00HostInputStatus enqueuePanelControlAtFrameOffset(
        const char* control, std::uint8_t value,
        std::uint32_t frameOffset) noexcept;
    Swp00HostInputStatus enqueuePanelControlAtFrameOffsetNonBlocking(
        const char* control, std::uint8_t value,
        std::uint32_t frameOffset) noexcept;

    Swp00HostInputStatus enqueuePanelNote(
        std::uint8_t note, bool pressed, std::uint8_t velocity) noexcept;

    // Writes interleaved stereo float samples, the format used by the current
    // macOS wrappers. Large host buffers are split into fixed 512-frame chunks;
    // no callback-time output buffers are allocated.
    Swp00MidiBlockResult renderInterleaved(
        float* output,
        std::size_t frameCount) noexcept;

private:
    Swp00HostInputStatus enqueueEvent(
        const Swp00ScheduledMidiEvent& event,
        std::uint32_t frameOffset,
        bool nonBlocking) noexcept;
    Swp00HostInputStatus enqueueMidiInternal(
        std::uint8_t status, std::uint8_t data1, std::uint8_t data2,
        std::uint32_t frameOffset, bool nonBlocking) noexcept;
    Swp00HostInputStatus enqueuePanelControlInternal(
        const char* control, std::uint8_t value,
        std::uint32_t frameOffset, bool nonBlocking) noexcept;

    Swp00& swp_;
    Swp00VoiceDispatcher& dispatcher_;
    const DecodedPerformance& performance_;
    MultiModeState& multi_;
    Cs1xPanelBinding& panel_;
    const std::array<std::uint8_t, 4> releaseSpeedByLayer_;
    const std::array<std::uint8_t, 16> releaseSpeedByPart_;
    const bool allowHypothesis_;

    Swp00MidiEventSpscQueue ingress_;
    Swp00MidiEventQueue audioTimeline_;
    std::atomic_flag producerLock_ = ATOMIC_FLAG_INIT;
    std::atomic<std::uint64_t> frameCursor_{0};
    bool prepared_{};
};

} // namespace cs1x
