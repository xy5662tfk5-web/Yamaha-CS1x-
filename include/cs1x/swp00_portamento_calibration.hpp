#pragma once

#include "cs1x/swp00_wave_bus_map.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace cs1x {

// Evidence-gated CS1x Portamento Time -> SWP00 output-frame mapping.
// Yamaha documents the 0..127 control range but does not give a universal
// millisecond transfer curve. A measured/firmware-derived table is required.
class Swp00PortamentoCalibration {
public:
    static constexpr std::size_t valueCount = 128;

    bool setFrameCurve(
        const std::array<std::uint32_t, valueCount>& outputFrames,
        WaveMapEvidence evidence,
        std::string sourceNote,
        std::string* error = nullptr);

    void clear() noexcept;
    std::optional<std::uint32_t> framesForTime(
        std::uint8_t portamentoTime) const noexcept;

    bool configured() const noexcept { return configured_; }
    std::string_view sourceNote() const noexcept { return sourceNote_; }

private:
    std::array<std::uint32_t, valueCount> outputFrames_{};
    WaveMapEvidence evidence_{WaveMapEvidence::Hypothesis};
    std::string sourceNote_;
    bool configured_{};
};

} // namespace cs1x
