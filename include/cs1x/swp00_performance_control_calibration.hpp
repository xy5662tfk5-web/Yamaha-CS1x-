#pragma once

#include "cs1x/swp00_wave_bus_map.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace cs1x {

// Evidence-backed transfer curves from a CS1x Performance Layer Data List
// byte (0x00..0x28) to one SWP00 per-voice control register (0x20..0x2F).
//
// A curve contains 128 outputs indexed by the effective 7-bit source byte.
// No interpolation, default curve or inferred register destination is used.
// Only DumpVerified curves can be installed; unconfigured destinations keep
// the voice-zone's original SWP00 control-profile byte unchanged.
class Swp00PerformanceControlCalibration {
public:
    static constexpr std::size_t parameterCount = 0x29;
    static constexpr std::size_t valueCount = 128;
    static constexpr std::size_t controlRegisterCount = 16;

    bool setCurve(
        std::uint8_t layerParameterOffset,
        std::uint8_t swp00ControlRegisterIndex,
        const std::array<std::uint8_t, valueCount>& rawRegisterValues,
        WaveMapEvidence evidence,
        std::string sourceNote,
        std::string* error = nullptr);

    void clearCurve(std::uint8_t layerParameterOffset) noexcept;
    void clear() noexcept;

    // Applies configured curves to a copy of the voice-zone's 16-byte
    // baseline. Returns the number of mapped register positions.
    std::size_t apply(
        const std::array<std::uint8_t, parameterCount>& effectiveLayerParameters,
        std::array<std::uint8_t, controlRegisterCount>& controlRegisters) const noexcept;

    bool hasCurve(std::uint8_t layerParameterOffset) const noexcept;
    std::size_t calibratedParameterCount() const noexcept;
    std::string_view sourceNote(std::uint8_t layerParameterOffset) const noexcept;
    std::uint8_t targetRegister(std::uint8_t layerParameterOffset) const noexcept;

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
