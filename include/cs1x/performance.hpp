#pragma once

#include "cs1x/fixed_capacity_vector.hpp"

#include "cs1x/sysex.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace cs1x {

// Semantic view of Yamaha CS1x Data List tables 2-3 through 2-6.
// All source bytes are retained; centered fields expose decoded signed values
// only where the Data List explicitly defines a center of 0x40.
int decodeCs1xDetuneTenthsHz(const std::array<std::uint8_t, 2>& raw) noexcept;

struct PerformanceCommon {
    std::array<std::uint8_t, 8> name{};
    std::uint8_t category{};
    std::uint8_t volume{};

    std::array<std::uint8_t, 6> scene1{};
    std::array<std::uint8_t, 6> scene2{};
    std::array<std::uint8_t, 6> knobValues{};
    std::array<std::array<std::uint8_t, 2>, 4> knob6Parameters{};
    std::array<std::uint8_t, 4> knob6Sensitivity{};
    std::uint8_t knob3Parameter{};

    std::uint8_t arpeggiatorTempoMsb{};
    std::uint8_t arpeggiatorTempoLsb{};
    std::uint8_t arpeggiatorType{};
    std::uint8_t arpeggiatorSubdivision{};
    std::uint8_t arpeggiatorMode{};

    std::array<std::uint8_t, 2> reverbType{};
    std::array<std::uint8_t, 2> chorusType{};
    std::array<std::uint8_t, 2> variationType{};
    // The six pairs are Variation parameters 1-5 and 10.
    std::array<std::array<std::uint8_t, 2>, 6> variationParameters{};
    std::uint8_t variationReserved{};
    std::uint8_t footControllerVariationDepth{};
    std::uint8_t sendChorusToReverb{};
    std::uint8_t variationLayerReverbSend{};
    std::uint8_t variationLayerChorusSend{};
    bool hasCurrentEditBufferVariationSends{};

    std::uint8_t modulationWheelFilterControl{};
    std::uint8_t modulationWheelLfoPitchDepth{};
    std::uint8_t modulationWheelLfoFilterDepth{};
    std::uint8_t pitchBendControl{};
    std::uint8_t footControllerFilterControl{};
    std::uint8_t controlReserved{};
    std::uint8_t footControllerLfoFilterDepth{};
    std::uint8_t portamentoSwitch{};
    std::uint8_t portamentoTime{};
};

struct PerformanceLayerControlOffsets {
    std::int8_t ampEgAttack{};
    std::int8_t ampEgDecay{};
    std::int8_t ampEgRelease{};
    std::int8_t ampEgSustainLevel{};
    std::int8_t lfoSpeed{};
    std::int8_t lfoAmplitudeDepth{};
    std::int8_t lfoPitchDepth{};
    std::int8_t lfoFilterDepth{};
    std::int8_t filterEgAttack{};
    std::int8_t filterEgDecay{};
    std::int8_t filterEgSustainLevel{};
    std::int8_t filterEgRelease{};
    std::int8_t pitchEgInitialLevel{};
    std::int8_t pitchEgAttackTime{};
    std::int8_t pitchEgReleaseTime{};
    std::int8_t pitchEgReleaseLevel{};
    std::int8_t pitchEgAttackLevel{};
    std::int8_t pitchEgDecayTime{};
    bool lfoParametersInDocumentedRange{};
    std::int8_t filterCutoff{};
    std::int8_t filterResonance{};
};

struct PerformanceLayer {
    std::array<std::uint8_t, 0x29> raw{};

    std::uint8_t voiceBankMsb{};
    std::uint8_t voiceBankLsb{};
    std::uint8_t voiceNumberRaw{}; // SysEx value 0..127 (MIDI Program Change)
    std::uint8_t voiceNumber{};    // Data List/UI value 1..128
    std::uint8_t playModeRaw{};
    std::uint8_t noteShiftRaw{};
    std::array<std::uint8_t, 2> detuneRaw{{0x08, 0x00}};

    std::uint8_t volume{};
    std::uint8_t velocitySensitivityDepth{};
    std::uint8_t velocitySensitivityOffsetRaw{};
    std::uint8_t panRaw{};
    std::uint8_t noteLimitLow{};
    std::uint8_t noteLimitHigh{};
    std::uint8_t chorusSend{};
    std::uint8_t reverbSend{};
    std::uint8_t variationSend{};
    std::uint8_t lfoKeySync{};

    std::uint8_t filterCutoffRaw{};
    std::uint8_t filterResonanceRaw{};
    std::uint8_t ampEgAttackRaw{};
    std::uint8_t ampEgDecayRaw{};
    std::uint8_t ampEgReleaseRaw{};
    std::uint8_t receiveNoteMuteRaw{};

    std::uint8_t pitchEgInitialLevelRaw{};
    std::uint8_t pitchEgAttackTimeRaw{};
    std::uint8_t pitchEgReleaseTimeRaw{};
    std::uint8_t pitchEgReleaseLevelRaw{};
    std::uint8_t velocityLimitLow{};
    std::uint8_t velocityLimitHigh{};
    std::uint8_t ampEgSustainLevelRaw{};
    std::uint8_t lfoSpeedRaw{};
    std::uint8_t lfoWave{};
    std::uint8_t lfoAmplitudeDepthRaw{};
    std::uint8_t lfoPitchDepthRaw{};
    std::uint8_t lfoFilterDepthRaw{};
    std::uint8_t filterEgAttackRaw{};
    std::uint8_t filterEgDecayRaw{};
    std::uint8_t filterEgSustainRaw{};
    std::uint8_t filterEgReleaseRaw{};
    std::uint8_t pitchEgAttackLevelRaw{};
    std::uint8_t pitchEgDecayTimeRaw{};

    int noteShiftSemitones() const noexcept;
    int detuneTenthsHz() const noexcept;
    int velocitySensitivityOffset() const noexcept;
    int panOffset() const noexcept;
    int filterCutoffOffset() const noexcept;
    int filterResonanceOffset() const noexcept;

    // Yamaha Data List signed Performance controls: raw 0x40 is neutral.
    // These expose the documented control offsets only, not SWP00 register codes.
    int ampEgAttackOffset() const noexcept;
    int ampEgDecayOffset() const noexcept;
    int ampEgReleaseOffset() const noexcept;
    int ampEgSustainLevelOffset() const noexcept;
    int lfoSpeedOffset() const noexcept;
    int lfoAmplitudeDepthOffset() const noexcept;
    int lfoPitchDepthOffset() const noexcept;
    int lfoFilterDepthOffset() const noexcept;
    int filterEgAttackOffset() const noexcept;
    int filterEgDecayOffset() const noexcept;
    int filterEgSustainLevelOffset() const noexcept;
    int filterEgReleaseOffset() const noexcept;
    int pitchEgInitialLevelOffset() const noexcept;
    int pitchEgAttackTimeOffset() const noexcept;
    int pitchEgReleaseTimeOffset() const noexcept;
    int pitchEgReleaseLevelOffset() const noexcept;
    int pitchEgAttackLevelOffset() const noexcept;
    int pitchEgDecayTimeOffset() const noexcept;
    PerformanceLayerControlOffsets controlOffsets() const noexcept;
    // Original SysEx bytes remain in raw; this snapshot overlays typed fields
    // so panel edits can be calibrated without losing source-byte provenance.
    std::array<std::uint8_t, 0x29> effectiveParameterBytes() const noexcept;

    // Checks the restricted Data List ranges for LFO depth/wave/key-sync fields.
    bool lfoParametersInDocumentedRange() const noexcept;
    bool panIsRandom() const noexcept;
    bool receivesNotes() const noexcept;
};

struct DecodedPerformance {
    std::uint8_t slot{};
    std::uint8_t addressPage{};
    bool currentEditBuffer{};
    PerformanceCommon common;
    std::array<PerformanceLayer, 4> layers;
};

struct LayerNoteRequest {
    std::uint8_t layerIndex{}; // 0..3
    std::uint8_t voiceBankMsb{};
    std::uint8_t voiceBankLsb{};
    std::uint8_t voiceNumberRaw{}; // original one-byte Program Change value 0..127
    std::uint8_t voiceNumber{};    // Data List/UI value 1..128
    std::uint8_t inputNote{};
    std::uint8_t outputNote{};
    std::uint8_t inputVelocity{};
    std::int16_t pitchModulationCents{};
    std::int32_t rpnFineTuneDelta{};
    std::int16_t rpnCoarseTuneSemitones{};
    std::uint8_t volume{};
    std::uint8_t panRaw{};
    std::uint8_t velocitySensitivityDepth{};
    std::uint8_t velocitySensitivityOffsetRaw{};
    std::uint8_t chorusSend{};
    std::uint8_t reverbSend{};
    std::uint8_t variationSend{};
    std::array<std::uint8_t, 2> detuneRaw{{0x08, 0x00}};
    std::int16_t detuneTenthsHz{}; // decoded offset in 0.1 Hz units; not yet converted to SWP00 pitch
    // Exact 41-byte Yamaha SysEx layer payload, including unknown controls.
    std::array<std::uint8_t, 0x29> rawLayerParameterBytes{};
    std::array<std::uint8_t, 0x29> effectiveLayerParameterBytes{};
    std::array<std::uint8_t, 0x29> effectiveMultiPartParameterBytes{};
    PerformanceLayerControlOffsets controlOffsets{};
    // Effective Common block after panel-knob assignments; the raw layer bytes
    // above remain the exact source payload for provenance and later mapping.
    PerformanceCommon commonParameters{};
};

// Decodes the seven native CS1x data packets into named Data List parameters.
// Returns false rather than guessing when packet addresses, byte counts or
// checksums do not match the documented Current/User Performance layouts.
bool decodePerformance(const Performance& source,
                       DecodedPerformance& decoded,
                       bool requireValidChecksums = true,
                       std::string* error = nullptr);

// One-time in-memory compatibility repair for RuntimeBundles generated by the
// early MU50 XG Bank 0 builder. That builder left every layer's key window at
// 64..64; the repaired builder writes 0..127. The exact 128-slot bank
// signature is required so genuine CS1x split-key Performances are untouched.
// Returns true only when the complete legacy bank was recognized and fixed.
bool normalizeLegacyMu50XgBank0PerformanceNoteRanges(
    PerformanceBank& bank, std::string* diagnostic = nullptr);

// Routes a MIDI note-on through the four layer note/velocity windows and
// Note Shift. It does not invent AWM2 sample addresses or translate CS1x
// envelope/filter curves into SWP00-native register codes.
std::vector<LayerNoteRequest> routePerformanceNoteOn(
    const DecodedPerformance& performance,
    std::uint8_t note,
    std::uint8_t velocity);
void routePerformanceNoteOnInto(
    const DecodedPerformance& performance,
    std::uint8_t note,
    std::uint8_t velocity,
    FixedCapacityVector<LayerNoteRequest, 4>& requests);

} // namespace cs1x
