#pragma once

#include "cs1x/swp00_wave_bus_map.hpp"

#include <cstdint>
#include <string>
#include <utility>

namespace cs1x {

// Deliberately non-production address-layout candidate. The consecutive
// placement (IC20 at zero, IC21 immediately after its 4-MiB extent) is
// capacity-compatible but is not yet proven by DM-board net tracing.
// Both windows remain Hypothesis and are rejected by normal runtime loading.
inline bool makeCs1xContiguousWaveRomHypothesisMap(
    Swp00WaveBusMap& output,
    std::string* error = nullptr) {
    Swp00WaveBusMap candidate;
    constexpr std::uint32_t wave1Base = 0x000000;
    constexpr std::uint32_t wave1Length = 0x400000;
    constexpr std::uint32_t wave2Base = wave1Base + wave1Length;
    constexpr std::uint32_t wave2Length = 0x080000;

    if (!candidate.addWindow({
            WaveRomChip::WaveRom1_32Mbit,
            wave1Base, 0, wave1Length,
            WaveMapEvidence::Hypothesis,
            "HYPOTHESIS ONLY: IC20 4-MiB Wave ROM at SWP00 bus base 0; "
            "contiguous placement inferred from capacity, not traced nets"
        }, error)) {
        return false;
    }

    if (!candidate.addWindow({
            WaveRomChip::WaveRom2_4Mbit,
            wave2Base, 0, wave2Length,
            WaveMapEvidence::Hypothesis,
            "HYPOTHESIS ONLY: IC21 512-KiB Wave ROM immediately follows IC20; "
            "base 0x400000 is not verified from the DM schematic"
        }, error)) {
        return false;
    }

    output = std::move(candidate);
    return true;
}

} // namespace cs1x
