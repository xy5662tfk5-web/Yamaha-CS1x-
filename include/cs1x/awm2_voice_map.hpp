#pragma once

#include "cs1x/awm2_sample_map.hpp"
#include "cs1x/fixed_string.hpp"
#include "cs1x/fixed_capacity_vector.hpp"
#include "cs1x/swp00_pitch.hpp"
#include "cs1x/performance.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace cs1x {

enum class Awm2VoiceMapStatus : std::uint8_t {
    Prepared,
    InvalidRequest,
    InvalidZone,
    DuplicateZoneId,
    OverlappingZones,
    MultipleMatchingElements,
    TooManyElements,
    NoMatchingZone,
    MissingSample,
    InvalidSample,
    EvidenceNotVerified,
    MissingVoiceControlProfile
};

struct Awm2VoiceControlBlock {
    std::array<std::uint8_t, 16> registers{};
    WaveMapEvidence evidence{WaveMapEvidence::Hypothesis};
    FixedString<255> sourceNote;
};

enum class Awm2VoiceZoneKind : std::uint8_t {
    Melodic,
    DrumSetup
};

struct Awm2VoiceZone {
    Awm2VoiceZoneKind kind{Awm2VoiceZoneKind::Melodic};
    std::uint8_t drumSetupIndex{0xff}; // 0/1 only for DrumSetup zones
    std::string id;
    std::uint8_t bankMsb{};
    std::uint8_t bankLsb{};
    std::uint8_t programNumber{}; // CS1x Data List convention: 1..128
    std::uint8_t elementIndex{}; // zero-based AWM2 element within this Program

    std::uint8_t keyLow{};
    std::uint8_t keyHigh{127};
    std::uint8_t velocityLow{1};
    std::uint8_t velocityHigh{127};

    std::uint8_t rootKey{60};
    std::int16_t fineTuneCents{};
    std::uint16_t rootPitchWord{}; // calibrated SWP00 pitch word for the root key
    std::string sampleId;

    WaveMapEvidence evidence{WaveMapEvidence::Hypothesis};
    std::string sourceNote;
    std::optional<Awm2VoiceControlBlock> swp00Controls;
};

struct Awm2VoicePlaybackPlan {
    FixedString<96> zoneId;
    FixedString<255> sampleId;
    Awm2VoiceZoneKind kind{Awm2VoiceZoneKind::Melodic};
    std::uint8_t drumSetupIndex{0xff};

    std::uint8_t channel{};
    std::uint8_t layerIndex{};
    std::uint8_t bankMsb{};
    std::uint8_t bankLsb{};
    std::uint8_t programNumber{};
    std::uint8_t elementIndex{};

    std::uint8_t inputNote{};
    std::uint8_t outputNote{};
    std::uint8_t velocity{};
    std::uint8_t rootKey{};
    std::int16_t semitoneOffset{};
    std::int16_t fineTuneCents{};
    std::uint16_t rootPitchWord{};
    std::uint16_t pitchBaseRegisterWord{}; // transposition + fine tune + Detune, before live modulation
    std::int16_t pitchModulationCents{};
    std::int16_t pitchBendCents{}; // current MIDI Pitch Bend contribution, composed with live modulation
    std::int32_t rpnFineTuneDelta{};
    std::int16_t rpnCoarseTuneSemitones{};
    std::uint16_t pitchRegisterWord{};

    // Canonical source values used to build and validate sampleRegisterWrites.
    std::uint32_t sampleAddress{};
    std::uint16_t preLoopSamples{};
    std::uint16_t loopSamples{};
    std::uint8_t sampleFormatControl{};

    std::uint8_t volume{};
    std::uint8_t panRaw{};
    std::uint8_t chorusSend{};
    std::uint8_t reverbSend{};
    std::uint8_t variationSend{};
    std::array<std::uint8_t, 2> detuneRaw{{0x08, 0x00}};
    std::int16_t detuneTenthsHz{}; // 0.1 Hz units; requires sample-rate context for pitch conversion
    // Exact source bytes are retained for future CS1x-specific control mapping.
    std::array<std::uint8_t, 0x29> rawLayerParameterBytes{};
    std::array<std::uint8_t, 0x29> effectiveLayerParameterBytes{};
    std::array<std::uint8_t, 0x29> effectiveMultiPartParameterBytes{};
    PerformanceLayerControlOffsets controlOffsets{};
    PerformanceCommon commonParameters{};
    std::optional<Awm2VoiceControlBlock> swp00Controls;

    // Sample-stream writes are prepared separately from the pitch pair.
    // rootPitchWord must come from a calibrated voice/sample record; it is
    // never guessed from MIDI note number or the CS1x bank/program selector.
    std::array<Swp00SampleRegisterWrite, 8> sampleRegisterWrites{};
};

struct Awm2VoiceMapResult {
    Awm2VoiceMapStatus status{Awm2VoiceMapStatus::InvalidRequest};
    FixedString<255> message;
    Awm2VoicePlaybackPlan plan;

    bool prepared() const noexcept { return status == Awm2VoiceMapStatus::Prepared; }
};

inline constexpr std::size_t kMaxAwm2ElementsPerVoice = 4;

// Fixed-capacity multielement result. Each plan is one simultaneous AWM2
// element and carries its own SWP00 channel and elementIndex.
struct Awm2VoiceMapMultiResult {
    Awm2VoiceMapStatus status{Awm2VoiceMapStatus::InvalidRequest};
    FixedString<255> message;
    FixedCapacityVector<Awm2VoicePlaybackPlan, kMaxAwm2ElementsPerVoice> plans;

    bool prepared() const noexcept { return status == Awm2VoiceMapStatus::Prepared; }
};

class Awm2VoiceMap {
public:
    Awm2VoiceMapStatus addZone(const Awm2VoiceZone& zone,
                               std::string* error = nullptr);

    Awm2VoiceMapResult prepareLayerNote(
        const LayerNoteRequest& request,
        std::uint8_t channel,
        const Awm2SampleMap& samples,
        const Swp00WaveBusMap& busMap,
        bool allowHypothesis = false) const;
    Awm2VoiceMapResult prepareDrumNote(
        const LayerNoteRequest& request,
        std::uint8_t drumSetupIndex,
        std::uint8_t channel,
        const Awm2SampleMap& samples,
        const Swp00WaveBusMap& busMap,
        bool allowHypothesis = false) const;

    // Prepares every zone/element that matches this note. channels[elementIndex]
    // assigns the physical SWP00 channel for each simultaneous element.
    Awm2VoiceMapMultiResult prepareLayerNotes(
        const LayerNoteRequest& request,
        const std::array<std::uint8_t, kMaxAwm2ElementsPerVoice>& channels,
        const Awm2SampleMap& samples,
        const Swp00WaveBusMap& busMap,
        bool allowHypothesis = false) const;
    Awm2VoiceMapMultiResult prepareDrumNotes(
        const LayerNoteRequest& request,
        std::uint8_t drumSetupIndex,
        const std::array<std::uint8_t, kMaxAwm2ElementsPerVoice>& channels,
        const Awm2SampleMap& samples,
        const Swp00WaveBusMap& busMap,
        bool allowHypothesis = false) const;

    const std::vector<Awm2VoiceZone>& zones() const noexcept { return zones_; }
    void clear() noexcept { zones_.clear(); }

private:
    Awm2VoiceMapResult prepareNote(
        const LayerNoteRequest& request,
        std::uint8_t channel,
        const Awm2SampleMap& samples,
        const Swp00WaveBusMap& busMap,
        Awm2VoiceZoneKind kind,
        std::uint8_t drumSetupIndex,
        bool allowHypothesis) const;

    Awm2VoiceMapMultiResult prepareNotes(
        const LayerNoteRequest& request,
        const std::array<std::uint8_t, kMaxAwm2ElementsPerVoice>& channels,
        const Awm2SampleMap& samples,
        const Swp00WaveBusMap& busMap,
        Awm2VoiceZoneKind kind,
        std::uint8_t drumSetupIndex,
        bool allowHypothesis) const;

    std::vector<Awm2VoiceZone> zones_;
};

// Applies the validated sample-stream registers for a prepared plan. It does
// not set pitch/envelopes, allocate a voice or trigger Key On.
bool applySwp00SampleRegisterWrites(
    Swp00& swp,
    const Awm2VoicePlaybackPlan& plan,
    std::string* error = nullptr);

// Applies the prepared pitch word to the channel's SWP00 0x34/0x35 pair.
// Validates it against the calibrated root word and note/fine-tune offset;
// does not issue Key On.
bool applySwp00PitchRegisterWrite(
    Swp00& swp,
    const Awm2VoicePlaybackPlan& plan,
    std::string* error = nullptr);

// Validate the whole prepared stream + pitch setup, then apply all ten
// register writes atomically with respect to validation. No Key On is issued.
bool applySwp00PlaybackRegisters(
    Swp00& swp,
    const Awm2VoicePlaybackPlan& plan,
    std::string* error = nullptr);


// SWP00 has one key-on control register per group of eight channels:
// CH 0..7 -> 0x0B, 8..15 -> 0x0A, 16..23 -> 0x09, 24..31 -> 0x08.
struct Swp00KeyOnCommand {
    std::uint16_t registerAddress{};
    std::uint8_t voiceMask{};
};
std::optional<Swp00KeyOnCommand> swp00KeyOnCommand(std::uint8_t channel) noexcept;
bool triggerSwp00VoiceKeyOn(
    Swp00& swp, std::uint8_t channel, std::string* error = nullptr);
bool triggerSwp00VoiceKeyOn(
    Swp00& swp, std::uint8_t channel, FixedString<255>* error);

// SWP00 releases a voice through its per-channel envelope: write target 0xFF
// to 0x29, then write 0x80 | releaseSpeed to 0x28. releaseSpeed is raw 7-bit.

struct Swp00EnvelopeStatus {
    std::uint8_t mode{};
    std::uint8_t levelCode{};
    bool active{};
};

// Read internal SWP00 envelope status for one channel using state selector 2.
bool readSwp00VoiceEnvelopeStatus(
    Swp00& swp, std::uint8_t channel, Swp00EnvelopeStatus& status,
    std::string* error = nullptr);
bool readSwp00VoiceEnvelopeStatus(
    Swp00& swp, std::uint8_t channel, Swp00EnvelopeStatus& status,
    FixedString<255>* error);

// Returns the first envelope-inactive channel in ascending order.
// Returns nullopt when all 32 envelopes are active; no voice is stolen.
std::optional<std::uint8_t> findFirstInactiveSwp00Voice(
    Swp00& swp, std::string* error = nullptr);
std::optional<std::uint8_t> findFirstInactiveSwp00Voice(
    Swp00& swp, FixedString<255>* error);

bool triggerSwp00VoiceRelease(
    Swp00& swp, std::uint8_t channel, std::uint8_t releaseSpeed,
    std::string* error = nullptr);
bool triggerSwp00VoiceRelease(
    Swp00& swp, std::uint8_t channel, std::uint8_t releaseSpeed,
    FixedString<255>* error);

// Validate and program sample-stream + pitch registers, then issue Key On.
// Envelope/filter/LFO/mixer programming remains a separate control path.
bool applySwp00PlaybackAndKeyOn(
    Swp00& swp, const Awm2VoicePlaybackPlan& plan, std::string* error = nullptr);

bool applySwp00VoiceControlRegisters(
    Swp00& swp, const Awm2VoicePlaybackPlan& plan,
    bool allowHypothesis = false, std::string* error = nullptr);
bool applySwp00CompletePlaybackAndKeyOn(
    Swp00& swp, const Awm2VoicePlaybackPlan& plan,
    bool allowHypothesis = false, std::string* error = nullptr);
bool applySwp00CompletePlaybackAndKeyOn(
    Swp00& swp, const Awm2VoicePlaybackPlan& plan,
    bool allowHypothesis, FixedString<255>* error);

std::string_view awm2VoiceMapStatusName(Awm2VoiceMapStatus status) noexcept;

} // namespace cs1x
