#pragma once

#include "cs1x/performance.hpp"
#include "cs1x/panel_binding.hpp"
#include "cs1x/swp00.hpp"
#include "cs1x/swp00_midi_event_queue.hpp"
#include "cs1x/swp00_voice_dispatcher.hpp"

#include <cstddef>
#include <cstdint>

namespace cs1x {

enum class Swp00MidiBlockStatus : std::uint8_t {
    Rendered,
    InvalidBuffer,
    FrameRangeOverflow
};

struct Swp00MidiBlockResult {
    Swp00MidiBlockStatus status{Swp00MidiBlockStatus::Rendered};
    std::size_t outputFrames{};
    std::size_t eventsProcessed{};
    std::size_t lateEvents{};
    std::size_t rejectedEvents{};
    std::size_t ingressEventsTransferred{};
    bool ingressBackpressured{};
};

// Deterministic block renderer for a prepared Performance and its scheduled
// MIDI events. It splits SWP00 rendering at each event's exact sample offset
// and applies the Common Pitch Bend range to existing/future voices.
// The dispatcher currently allocates result/held-note containers, so this is
// a correctness/offline integration path, not an audio-callback RT guarantee.
Swp00MidiBlockResult renderSwp00MidiBlock(
    Swp00& swp,
    Swp00VoiceDispatcher& dispatcher,
    Swp00MidiEventQueue& queue,
    const DecodedPerformance& performance,
    std::uint64_t blockStartFrame,
    float* left,
    float* right,
    std::size_t blockFrames,
    bool allowHypothesis = false);

// XG Multi counterpart. Supports the same sample-frame event queue plus
// per-Part Pitch Bend and Channel/Key Aftertouch. Note Off/All Notes Off use
// 16-part release-speed arrays; this remains a serialized offline/reference
// path until the dispatcher is made allocation-free and RT safe.
Swp00MidiBlockResult renderSwp00MultiPartMidiBlock(
    Swp00& swp,
    Swp00VoiceDispatcher& dispatcher,
    Swp00MidiEventQueue& queue,
    MultiModeState& multi,
    std::uint64_t blockStartFrame,
    float* left,
    float* right,
    std::size_t blockFrames,
    bool allowHypothesis = false);


// Real-time ingress adapters: a non-audio producer writes to the SPSC queue;
// the audio thread transfers events into its private frame-sorted timeline.
// The SWP00 dispatcher is still not allocation-free, so these functions do not
// yet certify the complete render callback as real-time safe.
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
    bool allowHypothesis = false);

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
    bool allowHypothesis = false);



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
    bool allowHypothesis = false);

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
    bool allowHypothesis = false);

// Panel-aware wrappers apply Master Output Volume after the SWP00 float render.
// The binding and the passed Performance/Multi state must refer to the same
// live models. These retain the same non-real-time-safe dispatcher contract.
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
    bool allowHypothesis = false);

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
    bool allowHypothesis = false);

} // namespace cs1x
