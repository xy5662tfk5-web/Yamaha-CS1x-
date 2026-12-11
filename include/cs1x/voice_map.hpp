#pragma once

#include <cstdint>
#include <string_view>

namespace cs1x {

enum class VoiceBankKind : std::uint8_t {
    Unknown,
    PerformancePreset,
    PerformanceUser,
    PerformanceAddition,
    PerformanceDrumKit,
    XgNormal,
    XgSfx
};

enum class VoiceResolveStatus : std::uint8_t {
    ResolvedWithName,
    NoSound,
    ValidBankNameNotCatalogued,
    UnsupportedBank,
    ProgramOutOfRange
};

struct VoiceResolution {
    VoiceResolveStatus status{VoiceResolveStatus::UnsupportedBank};
    VoiceBankKind kind{VoiceBankKind::Unknown};
    std::uint8_t bankMsb{};
    std::uint8_t bankLsb{};
    std::uint8_t programNumber{};      // CS1x Data List convention: 1..128
    std::uint8_t programChange{};      // MIDI Program Change convention: 0..127
    std::uint8_t firstProgram{};
    std::uint8_t lastProgram{};
    std::string_view bankLabel{};
    std::string_view bankGroup{};
    std::string_view categoryCode{};
    std::string_view voiceName{};
    // Yamaha Data List EL field. Zero means no element count has been
    // transcribed for this selector; it is not a zero-element voice.
    std::uint8_t elementCount{};

    bool hasElementCount() const noexcept { return elementCount != 0; }
    bool bankKnown() const noexcept {
        return kind != VoiceBankKind::Unknown;
    }
    bool programValid() const noexcept {
        return status == VoiceResolveStatus::ResolvedWithName ||
               status == VoiceResolveStatus::NoSound ||
               status == VoiceResolveStatus::ValidBankNameNotCatalogued;
    }
    bool hasVoiceName() const noexcept {
        return status == VoiceResolveStatus::ResolvedWithName;
    }
    bool isKnownNoSound() const noexcept {
        return status == VoiceResolveStatus::NoSound;
    }
};

// Resolve a CS1x Layer's voice selectors. programNumber is the normalized
// Data List value (1..128), not the raw SysEx byte (0..127).
VoiceResolution resolveVoice(std::uint8_t bankMsb,
                             std::uint8_t bankLsb,
                             std::uint8_t programNumber) noexcept;

std::string_view voiceBankKindName(VoiceBankKind kind) noexcept;
std::string_view voiceResolveStatusName(VoiceResolveStatus status) noexcept;

// The documented XG normal-bank LSB values selectable on the CS1x in Multi mode.
bool isCs1xXgNormalBank(std::uint8_t bankLsb) noexcept;

} // namespace cs1x
