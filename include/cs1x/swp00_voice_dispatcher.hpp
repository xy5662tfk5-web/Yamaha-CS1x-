#pragma once

#include "cs1x/awm2_voice_map.hpp"
#include "cs1x/fixed_capacity_vector.hpp"
#include "cs1x/fixed_string.hpp"
#include "cs1x/multi.hpp"
#include "cs1x/swp00_mixer_calibration.hpp"
#include "cs1x/swp00_portamento_calibration.hpp"
#include "cs1x/swp00_meg_effect_calibration.hpp"
#include "cs1x/swp00_performance_control_calibration.hpp"
#include "cs1x/swp00_multi_part_control_calibration.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace cs1x {

enum class Swp00LayerDispatchStatus : std::uint8_t {
    Started,
    NoIdleVoice,
    NoVoiceDueToElementReserve,
    VoiceMapRejected,
    MissingVoiceControlProfile,
    RegisterReadFailed,
    RegisterWriteFailed
};

struct Swp00LayerDispatchResult {
    std::uint8_t layerIndex{};
    Swp00LayerDispatchStatus status{Swp00LayerDispatchStatus::VoiceMapRejected};
    Awm2VoiceMapStatus voiceMapStatus{Awm2VoiceMapStatus::InvalidRequest};
    std::uint8_t channel{0xff}; // first element channel (legacy/single-element view)
    std::uint8_t elementCount{};
    std::array<std::uint8_t, kMaxAwm2ElementsPerVoice> elementChannels{{
        0xff, 0xff, 0xff, 0xff
    }};
    std::array<FixedString<96>, kMaxAwm2ElementsPerVoice> elementZoneIds{};
    std::uint8_t receivedVelocity{};
    std::uint8_t appliedVelocity{};
    std::uint8_t calibratedMixerRegisterCount{};
    std::uint8_t calibratedPerformanceControlRegisterCount{};
    std::uint8_t calibratedMultiPartControlRegisterCount{};
    std::uint8_t drumSetupIndex{0xff};
    FixedString<96> voiceZoneId;
    FixedString<112> message;
};

enum class Swp00NoteOnStatus : std::uint8_t {
    Started,
    PartiallyStarted,
    NoMatchingLayers,
    NoVoiceStarted,
    InvalidMidiChannel,
    InvalidNote,
    InvalidVelocity,
    CapacityExceeded
};

struct Swp00PerformanceControlUpdateResult {
    std::size_t updatedVoiceCount{};
    std::size_t updatedRegisterCount{};

    bool updated() const noexcept { return updatedRegisterCount != 0; }
};

struct Swp00PerformancePitchUpdateResult {
    bool accepted{};
    int bendCents{};
    std::size_t updatedVoiceCount{};
    std::size_t failedVoiceCount{};
};

struct Swp00NoteOnResult {
    Swp00NoteOnStatus status{Swp00NoteOnStatus::NoVoiceStarted};
    std::uint8_t midiChannel{};
    std::uint8_t note{};
    std::uint8_t velocity{};
    std::size_t startedVoiceCount{};
    std::size_t skippedUnsupportedParts{};
    std::size_t shiftedOutOfRangeParts{};
    std::size_t reserveBlockedPartCount{};
    FixedCapacityVector<Swp00LayerDispatchResult, 16> layers;
};

enum class Swp00LayerReleaseStatus : std::uint8_t {
    Released,
    AlreadyInactive,
    Failed
};

struct Swp00LayerReleaseResult {
    std::uint8_t layerIndex{};
    std::uint8_t channel{};
    Swp00LayerReleaseStatus status{Swp00LayerReleaseStatus::Failed};
    FixedString<112> message;
};

enum class Swp00NoteOffStatus : std::uint8_t {
    Released,
    DeferredBySustain,
    NoMatchingHeldNote,
    InvalidMidiChannel,
    InvalidReleaseSpeed
};

struct Swp00NoteOffResult {
    Swp00NoteOffStatus status{Swp00NoteOffStatus::NoMatchingHeldNote};
    std::uint8_t midiChannel{};
    std::uint8_t note{};
    std::size_t releasedVoiceCount{};
    std::size_t alreadyInactiveVoiceCount{};
    std::size_t ignoredByDrumNoteOffVoiceCount{};
    std::size_t deferredVoiceCount{};
    std::size_t resumedMonophonicVoiceCount{};
    FixedCapacityVector<Swp00LayerReleaseResult, 16> layers;
};


struct Swp00MidiNoteDispatchResult {
    // MIDI 1.0 Note On with velocity zero is routed as Note Off.
    bool interpretedAsNoteOff{};
    Swp00NoteOnResult noteOn{};
    Swp00NoteOffResult noteOff{};
};

struct Swp00MultiPartControlChangeResult {
    MultiPartMidiUpdateResult midiState{};
    std::size_t releasedVoiceCount{};
    std::size_t releasedNoteGroups{};
    std::size_t deferredVoiceCount{};
    std::size_t failedVoiceCount{};
    std::size_t updatedVoiceCount{};
    FixedString<255> message;

    bool accepted() const noexcept {
        return midiState.status == MultiPartMidiUpdateStatus::Applied ||
               midiState.status == MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch ||
               midiState.status == MultiPartMidiUpdateStatus::IgnoredByEffectMode ||
               midiState.status == MultiPartMidiUpdateStatus::IgnoredNoParameterSelected;
    }
};

struct Swp00MultiPartMixerUpdateResult {
    std::size_t updatedVoiceCount{};
    std::size_t updatedRegisterCount{};
    std::size_t failedVoiceCount{};
    FixedString<255> message;

    bool updated() const noexcept { return updatedRegisterCount != 0; }
};

struct Swp00MultiPartPitchUpdateResult {
    MultiPartMidiUpdateResult midiState{};
    std::size_t updatedVoiceCount{};
    std::size_t failedVoiceCount{};
    FixedString<255> message;

    bool accepted() const noexcept {
        return midiState.status == MultiPartMidiUpdateStatus::Applied ||
               midiState.status == MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch;
    }
};

enum class Swp00SustainStatus : std::uint8_t {
    Updated,
    Unchanged,
    InvalidMidiChannel
};

struct Swp00SustainResult {
    Swp00SustainStatus status{Swp00SustainStatus::Unchanged};
    std::uint8_t midiChannel{};
    bool pedalDown{};
    std::size_t releasedNoteGroups{};
    std::size_t releasedVoiceCount{};
    std::vector<Swp00NoteOffResult> releasedNotes;
};

struct Swp00SustainRealtimeResult {
    Swp00SustainStatus status{Swp00SustainStatus::Unchanged};
    std::uint8_t midiChannel{};
    bool pedalDown{};
    std::size_t releasedNoteGroups{};
    std::size_t releasedVoiceCount{};
};

enum class Swp00AllNotesOffStatus : std::uint8_t {
    Completed,
    InvalidMidiChannel,
    InvalidReleaseSpeed
};

struct Swp00AllNotesOffResult {
    Swp00AllNotesOffStatus status{Swp00AllNotesOffStatus::Completed};
    std::uint8_t midiChannel{};
    std::size_t noteGroupsReleased{};
    std::size_t releasedVoiceCount{};
    std::vector<Swp00NoteOffResult> notes;
};

// Small summary variants for event processing. These intentionally omit the
// per-group detail vector used by the diagnostic/legacy APIs.
struct Swp00AllNotesOffRealtimeResult {
    Swp00AllNotesOffStatus status{Swp00AllNotesOffStatus::Completed};
    std::uint8_t midiChannel{};
    std::size_t noteGroupsReleased{};
    std::size_t releasedVoiceCount{};
};

enum class Swp00AllSoundOffStatus : std::uint8_t {
    Completed,
    InvalidMidiChannel,
    RegisterReadFailed,
    RegisterWriteFailed
};

struct Swp00AllSoundOffResult {
    Swp00AllSoundOffStatus status{Swp00AllSoundOffStatus::Completed};
    std::uint8_t midiChannel{};
    std::size_t silencedVoiceCount{};
    std::size_t alreadyInactiveVoiceCount{};
    FixedString<255> message;
};

// Connects both the four-layer Performance router and the 16-part XG Multi
// router to explicit AWM2 zone/sample maps and the same 32-channel SWP00 pool.
// The dispatcher only uses envelope-inactive channels for new Poly voices;
// it never steals an active voice. Multi Part Element Reserve is enforced
// against physical SWP00 element channels. Poly/Same-Note Multi Parts and
// Drum Setup keys can start grouped AWM2 elements. Multi-element
// Mono/Same-Note Single is explicitly rejected until per-element priority
// and fallback handling are ready.
//
// Note Off requires caller-supplied SWP00 release-speed bytes: four entries
// for Performance layers or sixteen for Multi Parts. The CS1x/XG envelope
// release-to-SWP00 speed conversion is not established and is not guessed.
// Sample-zone root pitch and the 16-register control profile must also be
// populated explicitly before a routed note can start.
//
// Repeated equal notes are matched FIFO on each MIDI input channel. This is a
// deterministic host-side policy, not a claim about the original CS1x firmware.
// Calls that access SWP00 must be serialized against rendering/register access.
class Swp00VoiceDispatcher {
public:
    Swp00VoiceDispatcher(
        Swp00& swp,
        const Awm2VoiceMap& voices,
        const Awm2SampleMap& samples,
        const Swp00WaveBusMap& busMap) noexcept;

    Swp00NoteOnResult noteOn(
        const DecodedPerformance& performance,
        std::uint8_t midiChannel,
        std::uint8_t note,
        std::uint8_t velocity,
        bool allowHypothesis = false);
    // Caller-owned result storage. Reuse the same result object across events;
    // FixedCapacityVector::clear() retains its per-slot string capacities.
    void noteOnInto(
        const DecodedPerformance& performance,
        std::uint8_t midiChannel,
        std::uint8_t note,
        std::uint8_t velocity,
        Swp00NoteOnResult& result,
        bool allowHypothesis = false);

    // Multi Mode adapter: routes each normal XG Part to the same 32-voice pool.
    // Part index is retained in layerIndex for diagnostics and release-speed lookup.
    Swp00NoteOnResult noteOnDrumSetup(
        const MultiModeState& multi,
        std::uint8_t midiChannel,
        std::uint8_t note,
        std::uint8_t velocity,
        bool allowHypothesis = false,
        bool mergeWithPreviousGroup = false);
    void noteOnDrumSetupInto(
        const MultiModeState& multi,
        std::uint8_t midiChannel,
        std::uint8_t note,
        std::uint8_t velocity,
        Swp00NoteOnResult& result,
        bool allowHypothesis = false,
        bool mergeWithPreviousGroup = false);

    Swp00NoteOnResult noteOnMultiPart(
        const MultiModeState& multi,
        std::uint8_t midiChannel,
        std::uint8_t note,
        std::uint8_t velocity,
        bool allowHypothesis = false);
    void noteOnMultiPartInto(
        const MultiModeState& multi,
        std::uint8_t midiChannel,
        std::uint8_t note,
        std::uint8_t velocity,
        Swp00NoteOnResult& result,
        bool allowHypothesis = false);

    Swp00NoteOffResult noteOff(
        std::uint8_t midiChannel,
        std::uint8_t note,
        const std::array<std::uint8_t, 4>& releaseSpeedByLayer);
    // Caller-owned Performance Note Off storage; reuse this object per host.
    void noteOffInto(
        std::uint8_t midiChannel,
        std::uint8_t note,
        const std::array<std::uint8_t, 4>& releaseSpeedByLayer,
        Swp00NoteOffResult& result);

    Swp00NoteOffResult noteOffMultiPart(
        std::uint8_t midiChannel,
        std::uint8_t note,
        const std::array<std::uint8_t, 16>& releaseSpeedByPart);
    void noteOffMultiPartInto(
        std::uint8_t midiChannel,
        std::uint8_t note,
        const std::array<std::uint8_t, 16>& releaseSpeedByPart,
        Swp00NoteOffResult& result);

    // Cross-mode FIFO Note Off. The oldest matching held key wins regardless
    // of whether it was started in Performance or XG Multi before a panel switch.
    void noteOffEitherModeInto(
        std::uint8_t midiChannel,
        std::uint8_t note,
        const std::array<std::uint8_t, 4>& releaseSpeedByLayer,
        const std::array<std::uint8_t, 16>& releaseSpeedByPart,
        Swp00NoteOffResult& result);

    // MIDI 1.0 note input adapter: velocity 0 is interpreted as Note Off.
    Swp00MidiNoteDispatchResult dispatchMidiNoteOn(
        const DecodedPerformance& performance,
        std::uint8_t midiChannel,
        std::uint8_t note,
        std::uint8_t velocity,
        const std::array<std::uint8_t, 4>& releaseSpeedByLayer,
        bool allowHypothesis = false);

    Swp00MidiNoteDispatchResult dispatchMidiNoteOnMultiPart(
        const MultiModeState& multi,
        std::uint8_t midiChannel,
        std::uint8_t note,
        std::uint8_t velocity,
        const std::array<std::uint8_t, 16>& releaseSpeedByPart,
        bool allowHypothesis = false);

    // Apply live MIDI pitch/aftertouch changes to a MultiModeState and to
    // every already-held SWP00 voice owned by the affected Part(s).
    Swp00MultiPartPitchUpdateResult dispatchMultiPartPitchBend(
        MultiModeState& multi, std::uint8_t midiChannel,
        std::uint8_t lsb, std::uint8_t msb);
    Swp00MultiPartPitchUpdateResult dispatchMultiPartChannelAftertouch(
        MultiModeState& multi, std::uint8_t midiChannel, std::uint8_t pressure);
    Swp00MultiPartPitchUpdateResult dispatchMultiPartKeyAftertouch(
        MultiModeState& multi, std::uint8_t midiChannel,
        std::uint8_t note, std::uint8_t pressure);
    // Call after an XG SysEx edit that changes Bend/Aftertouch receive switches,
    // pitch depths, Receive Hold1 or Receive Sostenuto; refreshes active Multi Parts.
    Swp00MultiPartPitchUpdateResult refreshMultiPartPitch(
        const MultiModeState& multi, std::uint8_t midiChannel);

    // Mixer transfer laws are accepted only from DumpVerified captures/firmware
    // tables. A null pointer disables XG-to-SWP00 mixer translation.
    void setMultiPartMixerCalibration(
        const Swp00MultiPartMixerCalibration* calibration) noexcept;
    // Performance Layer transfer curves are accepted only from DumpVerified
    // captures/firmware tables. Null disables the per-voice overlay.
    void setPerformanceControlCalibration(
        const Swp00PerformanceControlCalibration* calibration) noexcept;
    void setMultiPartControlCalibration(
        const Swp00MultiPartControlCalibration* calibration) noexcept;
    // Apply the Common P Bend Control range to already-held Performance
    // notes and retain the current wheel value for subsequent Note Ons.
    Swp00PerformancePitchUpdateResult dispatchPerformancePitchBend(
        const DecodedPerformance& performance, std::uint8_t midiChannel,
        std::uint8_t lsb, std::uint8_t msb) noexcept;
    // Reapply configured curves to currently held Performance voices after
    // panel edits; only changed calibrated control bytes are rewritten.
    Swp00PerformanceControlUpdateResult refreshHeldPerformanceControls(
        const DecodedPerformance& performance) noexcept;
    Swp00PerformanceControlUpdateResult refreshHeldMultiPartToneControls(
        const MultiModeState& multi, std::uint8_t midiChannel) noexcept;
    // Portamento times are frame-based only when a DumpVerified transfer
    // curve is installed. Without calibration, notes start at their target pitch.
    void setPortamentoCalibration(
        const Swp00PortamentoCalibration* calibration) noexcept;
    bool hasActiveMultiPartPortamento() const noexcept;
    std::size_t advanceMultiPartPortamentoFrames(std::uint32_t frames) noexcept;
    // Applies a full verified native MEG image for the current global XG
    // Effect1 snapshot. No matching profile means no SWP00 registers are changed.
    bool applyMultiPartSystemEffect1(
        const MultiModeState& multi,
        const Swp00MegEffectCalibration& calibration,
        std::string* error = nullptr);
    bool applyMultiPartSystemEffect1(
        const MultiModeState& multi,
        const Swp00MegEffectCalibration& calibration,
        FixedString<255>* error);
    Swp00MultiPartMixerUpdateResult refreshMultiPartMixer(
        const MultiModeState& multi, std::uint8_t midiChannel);

    Swp00MultiPartControlChangeResult dispatchMultiPartControlChange(
        MultiModeState& multi, std::uint8_t midiChannel,
        std::uint8_t controller, std::uint8_t value,
        const std::array<std::uint8_t, 16>& releaseSpeedByPart);
    Swp00MultiPartControlChangeResult refreshMultiPartHold1(
        const MultiModeState& multi, std::uint8_t midiChannel);

    // Soft-release every held key on one MIDI input channel (MIDI CC 123 semantics).
    Swp00AllNotesOffResult allNotesOff(
        std::uint8_t midiChannel,
        const std::array<std::uint8_t, 4>& releaseSpeedByLayer);
    Swp00AllNotesOffRealtimeResult allNotesOffRealtime(
        std::uint8_t midiChannel,
        const std::array<std::uint8_t, 4>& releaseSpeedByLayer);

    Swp00AllNotesOffResult allNotesOffMultiPart(
        std::uint8_t midiChannel,
        const std::array<std::uint8_t, 16>& releaseSpeedByPart);
    Swp00AllNotesOffRealtimeResult allNotesOffMultiPartRealtime(
        std::uint8_t midiChannel,
        const std::array<std::uint8_t, 16>& releaseSpeedByPart);

    // Immediate CC120 semantics: silence current Multi Part voices without
    // synthesizing Note Off, clearing held-note groups or resetting pedals.
    Swp00AllSoundOffResult allSoundsOff(
        std::uint8_t midiChannel);
    Swp00AllSoundOffResult allSoundsOffMultiPart(
        std::uint8_t midiChannel);

    // CC64 adapter: values >= 64 mean pedal down; values 0..63 mean pedal up.
    Swp00SustainResult setSustainPedal(std::uint8_t midiChannel, std::uint8_t value);
    Swp00SustainRealtimeResult setSustainPedalRealtime(
        std::uint8_t midiChannel, std::uint8_t value);

    std::size_t heldNoteCount() const noexcept { return heldNotes_.size(); }
    std::uint64_t stolenReleaseTailCount() const noexcept {
        return stolenReleaseTailCount_.load(std::memory_order_relaxed);
    }
    // Call only while the audio host is stopped, immediately before replacing
    // or resetting the SWP00 runtime. Prepared storage remains reserved.
    void resetForRuntimeReplacement() noexcept;

    // Call on the control/setup thread before starting the audio callback.
    // This reserves the active-group vector and prepares reusable HeldNote
    // slots (each with voice/snapshot vector capacity). One extra scratch slot
    // supports Drum Setup groups merged into the last active group.
    // Result vectors, playback plans and dynamic strings can still allocate.
    bool prepareRealtimeCapacity(
        std::size_t maxHeldNoteGroups,
        std::size_t maxVoicesPerGroup) noexcept;
    bool hasPreparedRealtimeCapacity() const noexcept {
        return preparedHeldNoteGroups_ != 0;
    }
    std::size_t preparedHeldNoteGroupCapacity() const noexcept {
        return preparedHeldNoteGroups_;
    }
    std::size_t preparedVoicesPerGroupCapacity() const noexcept {
        return preparedVoicesPerGroup_;
    }
    std::size_t availablePreparedHeldNoteSlots() const noexcept {
        return freeHeldNoteSlots_.size();
    }

private:
    enum class VoiceOwnerKind : std::uint8_t {
        None,
        Performance,
        MultiPart
    };

    struct VoiceOwner {
        VoiceOwnerKind kind{VoiceOwnerKind::None};
        std::uint8_t partIndex{0xff};
        std::uint8_t midiChannel{0xff};
        std::uint64_t releaseOrder{};
        bool releaseTail{};
    };

    struct PortamentoRamp {
        std::uint16_t startPitchWord{};
        std::uint16_t targetPitchWord{};
        std::uint32_t totalFrames{};
        std::uint32_t elapsedFrames{};
        bool active{};
    };

    struct VoiceLease {
        std::uint8_t layerIndex{};
        std::uint8_t channel{};
        std::uint16_t pitchBaseRegisterWord{};
        bool receivesHold1{};
        bool hold1Down{};
        bool sostenutoCaptured{};
        bool pendingRelease{};
        std::uint8_t releaseSpeed{};
        bool drumSetupVoice{};
        bool receivesDrumNoteOff{true};
        std::uint8_t drumSetupIndex{0xff};
        bool keyAssignEnabled{true};
        std::uint8_t alternateGroup{};
        // Current single voice due to Mono mode or Single same-note assignment.
        bool monophonicPartVoice{};
        bool sameNoteSingleVoice{};
        PortamentoRamp portamento{};
        Awm2VoicePlaybackPlan performancePlaybackPlan{};
        bool hasPerformancePlaybackPlan{};
        Awm2VoicePlaybackPlan multiPartPlaybackPlan{};
        bool hasMultiPartPlaybackPlan{};
    };

    struct MonoPartVoiceSnapshot {
        std::uint8_t partIndex{};
        VoiceLease lease{};
        Awm2VoicePlaybackPlan plan{};
        bool allowHypothesis{};
    };

    struct HeldNote {
        std::uint8_t midiChannel{};
        std::uint8_t note{};
        std::vector<VoiceLease> voices;
        std::vector<MonoPartVoiceSnapshot> monoPartVoices;
        bool multiPart{};
        bool pendingRelease{};
        std::array<std::uint8_t, 16> releaseSpeedByOwner{};
    };

    struct EnvelopeBaseline {
        std::uint8_t decaySpeed{};
        std::uint8_t decayLevel{};
        bool valid{};
    };

    Swp00& swp_;
    const Awm2VoiceMap& voices_;
    const Awm2SampleMap& samples_;
    const Swp00WaveBusMap& busMap_;
    const Swp00MultiPartMixerCalibration* mixerCalibration_{};
    const Swp00PerformanceControlCalibration* performanceControlCalibration_{};
    const Swp00MultiPartControlCalibration* multiPartControlCalibration_{};
    const Swp00PortamentoCalibration* portamentoCalibration_{};
    std::vector<HeldNote> heldNotes_;
    // Prepared inactive slots retain their inner vector buffers across Note
    // On/Off cycles. Both outer vectors are reserved during setup.
    std::vector<HeldNote> freeHeldNoteSlots_;
    std::size_t preparedHeldNoteGroups_{};
    std::size_t preparedVoicesPerGroup_{};
    std::array<EnvelopeBaseline, 32> envelopeBaselines_{};
    // Ownership remains until the SWP00 envelope becomes inactive, including
    // after MIDI Note Off, so Element Reserve counts voices in release tails.
    std::array<VoiceOwner, 32> voiceOwners_{};
    std::uint64_t nextReleaseOrder_{1};
    std::atomic<std::uint64_t> stolenReleaseTailCount_{0};
    std::array<bool, 16> sustainPedalDown_{};
    // MIDI Pitch Bend is shared per input channel in Performance mode.
    std::array<std::uint16_t, 16> performancePitchBend_{};

    bool canAddHeldNoteGroup(std::size_t voiceCount) const noexcept;
    bool canAppendToLastHeldNoteGroup(std::size_t additionalVoiceCount) const noexcept;
    void reserveHeldNoteStorage(HeldNote& held, std::size_t minimumVoices);
    bool acquireHeldNoteStorage(HeldNote& held, std::size_t minimumVoices);
    void recycleUnusedHeldNote(HeldNote&& held) noexcept;
    void recycleAndEraseHeldNote(std::vector<HeldNote>::iterator held);

    std::uint8_t findInactiveVoiceForMultiPart(
        const MultiModeState& multi, std::uint8_t requestedPart,
        FixedString<255>& error, bool& blockedByElementReserve);
    std::size_t findInactiveVoiceChannelsForMultiPart(
        const MultiModeState& multi, std::uint8_t requestedPart,
        std::uint8_t requiredCount,
        std::array<std::uint8_t, kMaxAwm2ElementsPerVoice>& channels,
        FixedString<255>& error, bool& blockedByElementReserve);
    Swp00NoteOffResult noteOffInternal(
        std::uint8_t midiChannel, std::uint8_t note,
        bool multiPart, const std::array<std::uint8_t, 16>& releaseSpeedByOwner);
    void noteOffInternalInto(
        std::uint8_t midiChannel, std::uint8_t note, bool multiPart,
        const std::array<std::uint8_t, 16>& releaseSpeedByOwner,
        Swp00NoteOffResult& result);
    Swp00NoteOffResult releaseHeldNote(
        std::vector<HeldNote>::iterator held,
        const std::array<std::uint8_t, 16>& releaseSpeedByOwner);
    void releaseHeldNoteInto(
        std::vector<HeldNote>::iterator held,
        const std::array<std::uint8_t, 16>& releaseSpeedByOwner,
        Swp00NoteOffResult& result);
    Swp00LayerReleaseResult releaseHeldVoice(const VoiceLease& lease,
                                             std::uint8_t releaseSpeed);
    Swp00NoteOffResult releasePendingMultiPartVoices(
        std::vector<HeldNote>::iterator held);
    bool restoreMonophonicPartFallback(
        std::vector<HeldNote>::iterator current,
        const VoiceLease& activeLease);
    Swp00MultiPartControlChangeResult refreshMultiPartHold1Internal(
        const MultiModeState& multi, std::uint8_t midiChannel);
    Swp00MultiPartPitchUpdateResult updateHeldMultiPartPitch(
        const MultiModeState& multi, std::uint8_t midiChannel,
        const MultiPartMidiUpdateResult& midiState);
    std::size_t applyMultiPartMixerValues(
        const MultiPartNoteRequest& part,
        std::array<std::uint8_t, 16>& controlRegisters) const noexcept;
    std::size_t applyMultiPartMixerValues(
        const MultiPartState& part, std::uint8_t channel) noexcept;
    std::size_t applyMultiPartMixerValues(
        const MultiPartState& part, const XgDrumSetupState& drumSetups,
        std::uint8_t setupIndex, std::uint8_t note,
        std::uint8_t channel) noexcept;

};

} // namespace cs1x
