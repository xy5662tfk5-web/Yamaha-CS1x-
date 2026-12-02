#pragma once

#include "cs1x/swp00_wave_bus_map.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace cs1x {

// Evidence-gated XG Multi Part parameter -> SWP00 per-voice control mapping.
// The source byte is the XG Multi Part Data List offset in 0x00..0x28.
// Each source offset has a 128-value lookup table for one SWP00 0x20..0x2F
// control byte. No interpolation or default conversion is inferred.
class Swp00MultiPartControlCalibration {
public:
    static constexpr std::size_t parameterCount = 0x29;
    static constexpr std::size_t valueCount = 128;
    static constexpr std::size_t controlRegisterCount = 16;

    bool setCurve(
        std::uint8_t partParameterOffset,
        std::uint8_t swp00ControlRegisterIndex,
        const std::array<std::uint8_t, valueCount>& rawRegisterValues,
        WaveMapEvidence evidence,
        std::string sourceNote,
        std::string* error = nullptr);

    void clearCurve(std::uint8_t partParameterOffset) noexcept;
    void clear() noexcept;

    std::size_t apply(
        const std::array<std::uint8_t, parameterCount>& effectivePartParameters,
        std::array<std::uint8_t, controlRegisterCount>& controlRegisters) const noexcept;

    bool hasCurve(std::uint8_t partParameterOffset) const noexcept;
    std::size_t calibratedParameterCount() const noexcept;
    std::string_view sourceNote(std::uint8_t partParameterOffset) const noexcept;
    std::uint8_t targetRegister(std::uint8_t partParameterOffset) const noexcept;

private:
    struct Curve {
        std::array<std::uint8_t, valueCount> values{};
        std::uint8_t targetRegister{};
        WaveMapEvidence evidence{WaveMapEvidence::Hypothesis};
        std::string source;
        bool configured{};
    };
    std::array<Curve, parameterCount> curves_{};
};

} // namespace cs1x
