#pragma once

#include "cs1x/swp00_wave_bus_map.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace cs1x {

// XG Multi Part parameters that are translated into the six native SWP00
// per-channel mixer registers. The calibration table maps each 7-bit XG
// parameter value to the exact raw 8-bit SWP00 register byte.
enum class Swp00MixerParameter : std::uint8_t {
    Volume,       // XG Part 0B -> SWP00 GLO 2E
    Pan,          // XG Part 0E -> SWP00 PAN 2F (packed L/R attenuation)
    DryLevel,     // XG Part 11 -> SWP00 DRY 2B
    ChorusSend,   // XG Part 12 -> SWP00 CHO 2C
    ReverbSend,   // XG Part 13 -> SWP00 REV 2A
    VariationSend // XG Part 14 -> SWP00 VAR 2D
};

struct Swp00MixerRegisterValues {
    std::uint8_t glo{};
    std::uint8_t pan{};
    std::uint8_t dry{};
    std::uint8_t chorus{};
    std::uint8_t reverb{};
    std::uint8_t variation{};
};

class Swp00MultiPartMixerCalibration {
public:
    static constexpr std::size_t valueCount = 128;
    static constexpr std::size_t parameterCount = 6;

    // Only dump/firmware-verified tables are accepted. Schematic evidence can
    // establish the register addresses, but not the XG-to-register transfer law.
    bool setCurve(
        Swp00MixerParameter parameter,
        const std::array<std::uint8_t, valueCount>& rawRegisterValues,
        WaveMapEvidence evidence,
        std::string sourceNote,
        std::string* error = nullptr);

    void clearCurve(Swp00MixerParameter parameter) noexcept;
    void clear() noexcept;

    std::optional<std::uint8_t> map(
        Swp00MixerParameter parameter, std::uint8_t xgValue) const noexcept;

    bool hasCurve(Swp00MixerParameter parameter) const noexcept;
    std::size_t calibratedParameterCount() const noexcept;
    std::string_view sourceNote(Swp00MixerParameter parameter) const noexcept;

private:
    struct Curve {
        std::array<std::uint8_t, valueCount> values{};
        WaveMapEvidence evidence{WaveMapEvidence::Hypothesis};
        std::string source;
        bool configured{};
    };

    static std::optional<std::size_t> indexOf(
        Swp00MixerParameter parameter) noexcept;

    std::array<Curve, parameterCount> curves_{};
};

} // namespace cs1x
