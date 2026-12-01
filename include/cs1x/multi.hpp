#pragma once

#include "cs1x/sysex.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace cs1x {

enum class MultiPartUpdateStatus : std::uint8_t {
    Applied,
    NotXgParameterChange,
    UnsupportedAddress,
    InvalidPart,
    InvalidParameter,
    InvalidLength,
    InvalidValue,
    NotXgBulkDump,
    InvalidChecksum
};

struct MultiPartUpdateResult {
    MultiPartUpdateStatus status{MultiPartUpdateStatus::InvalidParameter};
    std::uint8_t partIndex{0xff};
    std::uint8_t parameterOffset{0xff};
    std::uint8_t bytesWritten{};
    constexpr bool applied() const noexcept {
        return status == MultiPartUpdateStatus::Applied;
    }
};

enum class XgEffectSlot : std::uint8_t {
    Reverb,
    Chorus,
    Variation
};

// Returns a published CS1x Effect Type List name for the exact MSB/LSB pair.
// An empty view means the pair is not a named CS1x effect entry.
std::string_view xgEffectTypeName(
    XgEffectSlot slot, std::uint8_t typeMsb, std::uint8_t typeLsb) noexcept;

// XG EFFECT1 is a global address family at 02 01 xx. Unknown defaults that
// depend on the selected effect type remain absent until explicit SysEx data
// supplies them; this prevents fabricated parameter values entering the DSP.
class XgEffect1State {
public:
    static constexpr std::size_t rawSize = 0x76;

    XgEffect1State() noexcept { resetToDataListDefaults(); }
    void resetToDataListDefaults() noexcept;
    std::string_view typeName(XgEffectSlot slot) const noexcept;

    MultiPartUpdateResult applyParameterChange(
        std::uint8_t offset, const std::uint8_t* data,
        std::size_t dataSize) noexcept;

    const std::array<std::uint8_t, rawSize>& raw() const noexcept { return raw_; }
    bool hasValue(std::uint8_t offset) const noexcept {
        return offset < rawSize && present_[offset];
    }
    std::uint8_t value(std::uint8_t offset) const noexcept {
        return offset < rawSize ? raw_[offset] : 0;
    }
    // CS1x Variation Depth (CC94) is effective only in System-effect mode.
    // 0x5A is the published Variation connection parameter; factory default
    // 0x00 is Insertion, 0x01 is System.
    bool variationIsSystemEffect() const noexcept {
        return hasValue(0x5a) && value(0x5a) == 0x01;
    }

private:
    static std::uint8_t parameterSizeAt(std::uint8_t offset) noexcept;
    static bool validValueAt(std::uint8_t offset, std::uint8_t value) noexcept;

    std::array<std::uint8_t, rawSize> raw_{};
    std::array<bool, rawSize> present_{};
};

// Two documented CS1x XG Drum Setups. Each setup contains per-note
// 16-byte records for MIDI note numbers 00..5B. Factory XG Drum1 values are
// intentionally not fabricated here; hasValue() distinguishes received
// overrides from the missing base drum-kit defaults.
class XgDrumSetupState {
public:
    static constexpr std::size_t setupCount = 2;
    static constexpr std::uint8_t minNoteNumber = 0x0d;
    static constexpr std::uint8_t maxNoteNumber = 0x5b;
    static constexpr std::size_t noteCount = maxNoteNumber + 1;
    static constexpr std::size_t parameterCount = 0x10;

    XgDrumSetupState() noexcept { resetAll(); }
    void resetAll() noexcept;
    bool resetSetup(std::uint8_t setupIndex) noexcept;

    MultiPartUpdateResult applyParameterChange(
        std::uint8_t setupIndex, std::uint8_t noteNumber,
        std::uint8_t parameterOffset, const std::uint8_t* data,
        std::size_t dataSize) noexcept;
    MultiPartUpdateResult replaceFromBulkData(
        std::uint8_t setupIndex, std::uint8_t noteNumber,
        const std::uint8_t* data, std::size_t dataSize) noexcept;

    bool hasValue(std::uint8_t setupIndex, std::uint8_t noteNumber,
                  std::uint8_t parameterOffset) const noexcept;
    std::uint8_t value(std::uint8_t setupIndex, std::uint8_t noteNumber,
                       std::uint8_t parameterOffset) const noexcept;
    const std::array<std::uint8_t, parameterCount>* noteData(
        std::uint8_t setupIndex, std::uint8_t noteNumber) const noexcept;

private:
    struct NoteRecord {
        std::array<std::uint8_t, parameterCount> raw{};
        std::array<bool, parameterCount> present{};
    };

    static bool validValueAt(std::uint8_t parameterOffset,
                             std::uint8_t value) noexcept;

    std::array<std::array<NoteRecord, noteCount>, setupCount> setups_{};
};

struct MultiPartLiveControllerState {
    std::uint16_t pitchBend{8192}; // 14-bit center
    std::uint8_t channelAftertouch{};
    std::array<std::uint8_t, 128> keyAftertouch{};
    std::uint8_t modulation{};
    std::uint8_t footController{};
    std::uint8_t expression{127};
    std::uint8_t hold1{};
    std::uint8_t portamento{};
    std::uint8_t portamentoTime{};
    std::uint8_t portamentoSourceNote{0xff}; // no source key latched
    bool portamentoSwitchReceived{};
    bool portamentoTimeReceived{};
    std::uint8_t sostenuto{};
    std::uint8_t softPedal{};
    // RPN/NRPN selectors are per Part because XG has independent receive
    // switches for each Part. 7F/7F means no parameter is currently selected.
    std::uint8_t rpnMsb{0x7f};
    std::uint8_t rpnLsb{0x7f};
    std::uint8_t nrpnMsb{0x7f};
    std::uint8_t nrpnLsb{0x7f};
    // RPN 00/01 Fine Tune: packed 14-bit MSB:LSB, center 0x2000.
    std::uint16_t rpnFineTune14{0x2000};
    // RPN 00/02 Coarse Tune: -24..+24 semitones relative to 0.
    std::int8_t rpnCoarseTuneSemitones{};
};

// Raw Data List 1-5 record for one XG Multi Part. The 0x29-byte payload is
// retained verbatim; only fields whose encodings are documented are decoded.
// Live MIDI controller state is kept separately from the two SysEx data blocks.
// No SWP00 register conversion occurs in this layer.
class MultiPartState {
public:
    static constexpr std::size_t rawSize = 0x29;
    static constexpr std::uint8_t extendedOffset = 0x30;
    static constexpr std::size_t extendedRawSize = 0x3f;

    MultiPartState() noexcept;
    void resetToDataListDefaults(std::uint8_t partIndex) noexcept;

    MultiPartUpdateResult applyParameterChange(
        std::uint8_t parameterOffset,
        const std::uint8_t* data,
        std::size_t dataSize) noexcept;
    MultiPartUpdateResult replaceFromBulkData(
        const std::uint8_t* data, std::size_t dataSize) noexcept;
    MultiPartUpdateResult replaceExtendedFromBulkData(
        const std::uint8_t* data, std::size_t dataSize) noexcept;

    const std::array<std::uint8_t, rawSize>& raw() const noexcept { return raw_; }
    const std::array<std::uint8_t, extendedRawSize>& extendedRaw() const noexcept {
        return extendedRaw_;
    }

    std::uint8_t elementReserve() const noexcept { return raw_[0x00]; }
    std::uint8_t bankMsb() const noexcept { return raw_[0x01]; }
    std::uint8_t bankLsb() const noexcept { return raw_[0x02]; }
    std::uint8_t programNumberRaw() const noexcept { return raw_[0x03]; }
    std::uint8_t monoPolyRaw() const noexcept { return raw_[0x05]; }
    bool isMonoMode() const noexcept { return raw_[0x05] == 0x00; }
    std::uint16_t programNumberOneBased() const noexcept {
        return static_cast<std::uint16_t>(raw_[0x03]) + 1U;
    }
    std::uint8_t receiveChannelRaw() const noexcept { return raw_[0x04]; }
    std::uint8_t partModeRaw() const noexcept { return raw_[0x07]; }
    std::uint8_t volume() const noexcept { return raw_[0x0b]; }
    std::uint8_t panRaw() const noexcept { return raw_[0x0e]; }
    std::uint8_t noteLimitLow() const noexcept { return raw_[0x0f]; }
    std::uint8_t noteLimitHigh() const noexcept { return raw_[0x10]; }
    std::uint8_t velocityLimitLow() const noexcept { return extendedRaw_[0x6d - extendedOffset]; }
    std::uint8_t velocityLimitHigh() const noexcept { return extendedRaw_[0x6e - extendedOffset]; }
    // XG velocity curve: depth scales the 1..127 input; offset shifts the
    // curve by two velocity units per parameter step. The result is clamped
    // to the MIDI Note On range and is applied after raw Velocity Limit tests.
    std::uint8_t applyVelocitySensitivity(std::uint8_t receivedVelocity) const noexcept;
    bool receivesPitchBend() const noexcept { return extendedRaw_[0x30 - extendedOffset] != 0; }
    bool receivesRpn() const noexcept { return extendedRaw_[0x36 - extendedOffset] != 0; }
    bool receivesNrpn() const noexcept { return extendedRaw_[0x37 - extendedOffset] != 0; }
    bool receivesChannelAftertouch() const noexcept { return extendedRaw_[0x31 - extendedOffset] != 0; }
    bool receivesNoteMessages() const noexcept { return extendedRaw_[0x35 - extendedOffset] != 0; }
    bool receivesProgramChange() const noexcept { return extendedRaw_[0x32 - extendedOffset] != 0; }
    bool receivesKeyAftertouch() const noexcept { return extendedRaw_[0x34 - extendedOffset] != 0; }
    bool receivesControlChange() const noexcept { return extendedRaw_[0x33 - extendedOffset] != 0; }
    bool receivesHold1() const noexcept { return extendedRaw_[0x3c - extendedOffset] != 0; }
    bool receivesSostenuto() const noexcept { return extendedRaw_[0x3e - extendedOffset] != 0; }
    bool receivesBankSelect() const noexcept { return extendedRaw_[0x40 - extendedOffset] != 0; }
    const MultiPartLiveControllerState& liveControllers() const noexcept {
        return liveControllers_;
    }
    std::int16_t pitchModulationCentsForNote(std::uint8_t note) const noexcept;
    std::int32_t rpnFineTuneDelta() const noexcept {
        return static_cast<std::int32_t>(liveControllers_.rpnFineTune14) - 0x2000;
    }
    std::int16_t rpnCoarseTuneSemitones() const noexcept {
        return liveControllers_.rpnCoarseTuneSemitones;
    }

    // Returns raw-0x40 only for parameters that the Data List documents as
    // signed/centered around 0x40. False means the offset is not centered.
    bool centeredOffset(std::uint8_t parameterOffset, int& value) const noexcept;

private:
    friend class MultiModeState;
    void setLiveController(std::uint8_t controller, std::uint8_t value) noexcept;

    std::array<std::uint8_t, rawSize> raw_{};
    std::array<std::uint8_t, extendedRawSize> extendedRaw_{};
    MultiPartLiveControllerState liveControllers_{};
};

enum class MultiPartNoteRouteStatus : std::uint8_t {
    Routed,
    NoMatchingParts,
    InvalidMidiChannel,
    InvalidNote,
    InvalidVelocity
};

struct MultiPartNoteRequest {
    std::uint8_t partIndex{};
    std::uint8_t midiChannel{};
    std::uint8_t inputNote{};
    std::uint8_t outputNote{};
    std::uint8_t velocity{}; // received MIDI velocity before Part sensitivity
    std::uint8_t outputVelocity{}; // XG Part depth/offset result used by voice-zone selection
    std::int16_t pitchModulationCents{};
    std::int32_t rpnFineTuneDelta{};
    std::int16_t rpnCoarseTuneSemitones{};
    bool portamentoEnabled{};
    std::uint8_t portamentoTime{};
    std::uint8_t portamentoSourceNote{0xff};
    std::uint8_t bankMsb{};
    std::uint8_t bankLsb{};
    std::uint8_t programNumberRaw{};
    std::uint16_t programNumberOneBased{};
    std::uint8_t elementReserve{};
    std::uint8_t volume{};
    std::uint8_t panRaw{};
    MultiPartLiveControllerState liveControllers{};
    bool receivesHold1{};
    bool hold1Down{};
    std::array<std::uint8_t, 2> detuneRaw{{0x08, 0x00}};
    std::int16_t detuneTenthsHz{};
    std::array<std::uint8_t, MultiPartState::rawSize> rawParameters{};
    std::array<std::uint8_t, MultiPartState::extendedRawSize> extendedParameters{};
};

struct MultiPartNoteRouteResult {
    MultiPartNoteRouteStatus status{MultiPartNoteRouteStatus::NoMatchingParts};
    std::uint8_t midiChannel{};
    std::uint8_t note{};
    std::uint8_t velocity{};
    std::size_t unsupportedPartModeCount{};
    std::size_t shiftedOutOfRangeCount{};
    std::array<MultiPartNoteRequest, 16> requests{};
    std::size_t requestCount{};

    bool routed() const noexcept { return status == MultiPartNoteRouteStatus::Routed; }
};

struct XgDrumNoteRequest {
    std::uint8_t partIndex{};
    std::uint8_t midiChannel{};
    std::uint8_t setupIndex{};
    std::uint8_t inputNote{};
    std::uint8_t bankMsb{};
    std::uint8_t bankLsb{};
    std::uint8_t programNumberRaw{};
    std::uint16_t programNumberOneBased{};
    std::uint8_t partVolume{};
    std::uint8_t partPanRaw{};
    std::uint8_t receivedVelocity{};
    std::uint8_t outputVelocity{};
    std::array<std::uint8_t, XgDrumSetupState::parameterCount> parameterOverrides{};
    std::array<bool, XgDrumSetupState::parameterCount> parameterPresent{};

    bool receivesNoteOn() const noexcept {
        return !parameterPresent[0x0a] || parameterOverrides[0x0a] != 0;
    }
    bool receivesNoteOff() const noexcept {
        return !parameterPresent[0x09] || parameterOverrides[0x09] != 0;
    }
    bool keyAssignEnabled() const noexcept {
        return !parameterPresent[0x08] || parameterOverrides[0x08] != 0;
    }
};

enum class XgDrumNoteRouteStatus : std::uint8_t {
    Routed,
    NoMatchingParts,
    InvalidMidiChannel,
    InvalidNote,
    InvalidVelocity
};

struct XgDrumNoteRouteResult {
    XgDrumNoteRouteStatus status{XgDrumNoteRouteStatus::NoMatchingParts};
    std::uint8_t midiChannel{};
    std::uint8_t note{};
    std::uint8_t velocity{};
    std::size_t skippedNonDrumParts{};
    std::size_t skippedByReceiveNoteMessage{};
    std::size_t skippedByDrumReceiveSwitch{};
    std::array<XgDrumNoteRequest, 16> requests{};
    std::size_t requestCount{};

    bool routed() const noexcept { return status == XgDrumNoteRouteStatus::Routed; }
};


enum class MultiPartMidiUpdateStatus : std::uint8_t {
    Applied,
    NoMatchingParts,
    IgnoredByReceiveSwitch,
    IgnoredByEffectMode,
    IgnoredNoParameterSelected,
    UnsupportedController,
    InvalidMidiChannel,
    InvalidValue
};

struct MultiPartMidiUpdateResult {
    MultiPartMidiUpdateStatus status{MultiPartMidiUpdateStatus::NoMatchingParts};
    std::uint8_t midiChannel{};
    std::uint8_t controller{0xff};
    std::uint8_t value{};
    std::uint8_t valueLsb{};
    std::uint16_t value14{};
    std::size_t updatedPartCount{};
    std::size_t updatedDrumNoteCount{};
    std::size_t updatedDrumMixerNoteCount{};
    bool pitchStateChanged{};
    bool programChange{};
    bool pitchBend{};
    bool aftertouch{};

    bool applied() const noexcept { return status == MultiPartMidiUpdateStatus::Applied; }
};

// 16-part XG Multi state. The XG Parameter Change wire format is
// F0 43 1n 4C aa bb cc data... F7. The Multi Part address family is 08 pp xx,
// where pp is the zero-based part number and xx is the Data List 1-5 offset.
class MultiModeState {
public:
    static constexpr std::size_t partCount = 16;

    MultiModeState() noexcept;
    void resetToDataListDefaults() noexcept;

    const XgEffect1State& effect1() const noexcept { return effect1_; }
    XgEffect1State& effect1() noexcept { return effect1_; }
    const XgDrumSetupState& drumSetups() const noexcept { return drumSetups_; }
    XgDrumSetupState& drumSetups() noexcept { return drumSetups_; }

    MultiPartUpdateResult applyXgParameterChange(const SysExMessage& message) noexcept;
    MultiPartUpdateResult applyXgBulkDump(const SysExMessage& message) noexcept;
    MultiPartMidiUpdateResult applyMidiControlChange(
        std::uint8_t midiChannel, std::uint8_t controller, std::uint8_t value) noexcept;
    MultiPartMidiUpdateResult applyMidiProgramChange(
        std::uint8_t midiChannel, std::uint8_t program) noexcept;
    MultiPartMidiUpdateResult applyMidiPitchBend(
        std::uint8_t midiChannel, std::uint8_t lsb, std::uint8_t msb) noexcept;
    MultiPartMidiUpdateResult applyMidiChannelAftertouch(
        std::uint8_t midiChannel, std::uint8_t pressure) noexcept;
    MultiPartMidiUpdateResult applyMidiKeyAftertouch(
        std::uint8_t midiChannel, std::uint8_t note, std::uint8_t pressure) noexcept;
    MultiPartNoteRouteResult routeNoteOn(
        std::uint8_t midiChannel, std::uint8_t note, std::uint8_t velocity) const noexcept;
    XgDrumNoteRouteResult routeDrumNoteOn(
        std::uint8_t midiChannel, std::uint8_t note,
        std::uint8_t velocity) const noexcept;
    XgDrumNoteRouteResult routeDrumNoteOff(
        std::uint8_t midiChannel, std::uint8_t note) const noexcept;

    const MultiPartState* findPart(std::size_t index) const noexcept;
    MultiPartState* findPart(std::size_t index) noexcept;

private:
    XgEffect1State effect1_{};
    XgDrumSetupState drumSetups_{};
    std::array<MultiPartState, partCount> parts_{};
};

} // namespace cs1x
