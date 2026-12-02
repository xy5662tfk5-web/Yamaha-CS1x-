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
// Call prepareRealtimeCapacity() before rendering. The prepared Note On/Off,
// Sustain and All Notes Off success paths use caller-owned fixed results and
// preallocated held-note slots; tests assert zero heap allocations for these
// paths. The complete renderer is not yet certified RT-safe: all controller,
// failure and SWP00 core paths still require a full callback audit.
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
// 16-part release-speed arrays. Prepared melodic and Drum Setup note
// lifecycle, Sustain and All Notes Off success paths have zero-heap tests;
// other controller/error branches and the full SWP00 render callback remain
// outside the current real-time certification.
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
// The MIDI ingress/timeline transport is fixed-capacity and lock-free on the
// SPSC handoff. Prepared Note On/Off and channel-mode success paths have
// zero-heap tests, but these adapters do not certify every controller/error
// path or the full SWP00 renderer as production real-time safe.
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

// Unified panel/audio path. Panel Mode events change the target renderer at
// their exact sample boundary; later events in the same block are routed to
// the selected Performance or Multi engine. Note Off falls back to the other
// engine when it closes a note held across a mode transition.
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
    bool allowHypothesis = false);

// Panel-aware wrappers apply Master Output Volume after the SWP00 float render.
// The binding and the passed Performance/Multi state must refer to the same
// live models. These retain the same partial real-time certification boundary
// as the underlying renderers: prepared common MIDI paths are allocation-
// bounded; all callback-reachable controller/error branches remain to audit.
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
