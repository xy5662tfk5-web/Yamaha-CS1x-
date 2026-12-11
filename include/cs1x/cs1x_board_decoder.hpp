#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace cs1x {

enum class Cs1xDecoderKind : std::uint8_t {
    Dual2To4,
    ThreeTo8
};

struct Cs1xDecoderPowerPins {
    std::uint8_t vccPin{};
    std::uint8_t groundPin{};
};

inline constexpr Cs1xDecoderPowerPins kCs1xIc9PowerPins{16, 8};
inline constexpr Cs1xDecoderPowerPins kCs1xIc12PowerPins{16, 8};

struct Cs1xDemux2To4SectionPins {
    std::uint8_t activeLowEnablePin{};
    std::uint8_t selectAPin{};
    std::uint8_t selectBPin{};
    std::array<std::uint8_t, 4> activeLowOutputPins{};
};

// Standard TC74HC139AF / HC139 16-pin pinout. The section pin mapping comes
// from the device datasheet; it does not assert which nets the CS1x PCB wires
// to these pins.
inline constexpr std::array<Cs1xDemux2To4SectionPins, 2> kCs1xIc9SectionPins{{
    {1, 2, 3, {4, 5, 6, 7}},
    {15, 14, 13, {12, 11, 10, 9}}
}};

// Standard 16-pin SN74HC138NSR pinout. This models device pins only, not
// unverified DM-board net names or the IC12 output selected for a ROM.
struct Cs1xDemux3To8Pins {
    std::uint8_t selectAPin{};
    std::uint8_t selectBPin{};
    std::uint8_t selectCPin{};
    std::uint8_t activeLowEnable1Pin{};
    std::uint8_t activeLowEnable2Pin{};
    std::uint8_t activeHighEnablePin{};
    std::array<std::uint8_t, 8> activeLowOutputPins{};
};

inline constexpr Cs1xDemux3To8Pins kCs1xIc12Pins{
    1, 2, 3, 4, 5, 6, {15, 14, 13, 12, 11, 10, 9, 7}
};

// Returns an eight-bit HIGH-level mask (1 = HIGH). The SN74HC138 is enabled
// only when G1 is HIGH and both G2A/G2B are LOW. A, B, C are binary select
// inputs with A as the least-significant bit; the selected Y output goes LOW.
constexpr std::uint8_t sn74hc138HighOutputMask(
    bool enableG1High, bool enableG2ALow, bool enableG2BLow,
    bool selectA, bool selectB, bool selectC) noexcept {
    if (!enableG1High || !enableG2ALow || !enableG2BLow) return 0xff;
    const auto selected = static_cast<std::uint8_t>(
        (selectC ? 4u : 0u) | (selectB ? 2u : 0u) | (selectA ? 1u : 0u));
    return static_cast<std::uint8_t>(0xffu ^ (1u << selected));
}

// Returns a four-bit HIGH-level mask for one HC139 section. A set bit means
// that output is HIGH; the selected output bit is cleared when /G is active.
// selectB is the high-order address input, selectA is the low-order input.
constexpr std::uint8_t tc74hc139HighOutputMask(
    bool enableHigh, bool selectA, bool selectB) noexcept {
    if (enableHigh) return 0x0f;
    const auto selected = static_cast<std::uint8_t>(
        (selectB ? 2u : 0u) | (selectA ? 1u : 0u));
    return static_cast<std::uint8_t>(0x0fu ^ (1u << selected));
}

struct Cs1xBoardDecoderSpec {
    std::string_view referenceDesignator{};
    std::string_view partMarking{};
    std::string_view yamahaPartNumber{};
    Cs1xDecoderKind kind{Cs1xDecoderKind::ThreeTo8};
    std::uint8_t sections{};
    std::uint8_t selectInputsPerSection{};
    std::uint8_t outputsPerSection{};
    bool boardNetAssignmentsVerified{};
};

// Reference designators and device types transcribed from the CS1x DM
// component list. This records the IC identities only; it does not assert
// which decoder section/output selects either Wave ROM or any SWP00 address
// window.
inline constexpr std::array<Cs1xBoardDecoderSpec, 2> kCs1xBoardDecoders{{
    {"IC9", "TC74HC139AF-TP1", "XE462A00",
     Cs1xDecoderKind::Dual2To4, 2, 2, 4},
    {"IC12", "SN74HC138NSR", "XD835A00",
     Cs1xDecoderKind::ThreeTo8, 1, 3, 8}
}};

constexpr const Cs1xBoardDecoderSpec* findCs1xBoardDecoder(
    std::string_view referenceDesignator) noexcept {
    for (const auto& decoder : kCs1xBoardDecoders) {
        if (decoder.referenceDesignator == referenceDesignator)
            return &decoder;
    }
    return nullptr;
}

} // namespace cs1x
