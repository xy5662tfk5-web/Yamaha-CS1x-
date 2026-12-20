#pragma once

#include "cs1x/swp00.hpp"

#include <cstdint>
#include <optional>

namespace cs1x {

// Host-side address windows are kept separate from SWP00's 11-bit register
// interface. The QS300 base comes from MAME's SubCPU map. CS1x uses CS2,
// whose Modes 3/4 area begins at 0x400000, but the fitted H8 mode and ABWCR
// Area-2 width have not been measured on a physical board.
enum class Swp00HostProfile : std::uint8_t {
    Qs300SubCpuMame,
    // Strong CS1x candidate: ABWCR Area 2 = 8-bit. H8/3002 8-bit areas
    // use D15-D8 for every byte address, so SWP00 register offsets stride 1.
    Cs1xMainCpu8BitAreaHypothesis,
    // Alternate CS1x candidate: ABWCR Area 2 = 16-bit while SWP00 is
    // attached to the upper byte lane. Upper-lane byte accesses use even
    // CPU addresses, so the SWP00 register offset strides by 2.
    Cs1xMainCpu16BitUpperLaneHypothesis,

    // Backwards-compatible name for the previously assumed 8-bit-area case.
    Cs1xMainCpuHypothesis = Cs1xMainCpu8BitAreaHypothesis
};

enum class Swp00HostMapEvidence : std::uint8_t {
    MameDriver,
    Cs1xHypothesis
};

struct Swp00HostWindow {
    std::uint32_t baseAddress{};
    // Number of logical SWP00 register bytes, not CPU byte-address span.
    std::uint32_t byteLength{};
    Swp00HostMapEvidence evidence{Swp00HostMapEvidence::Cs1xHypothesis};
    // Difference between consecutive CPU byte addresses for consecutive
    // SWP00 register bytes: 1 for an 8-bit area, 2 for upper-lane 16-bit area.
    std::uint8_t cpuAddressStride{1};
};

class Swp00HostBus {
public:
    explicit Swp00HostBus(Swp00& device) noexcept : device_(device) {}

    static constexpr Swp00HostWindow windowFor(
        Swp00HostProfile profile) noexcept {
        switch (profile) {
        case Swp00HostProfile::Qs300SubCpuMame:
            return {0x00200000U, 0x800U, Swp00HostMapEvidence::MameDriver, 1};
        case Swp00HostProfile::Cs1xMainCpu8BitAreaHypothesis:
            return {0x00400000U, 0x800U, Swp00HostMapEvidence::Cs1xHypothesis, 1};
        case Swp00HostProfile::Cs1xMainCpu16BitUpperLaneHypothesis:
            return {0x00400000U, 0x800U, Swp00HostMapEvidence::Cs1xHypothesis, 2};
        }
        return {};
    }

    // Returns the SWP00's 11-bit register offset when the address falls in
    // the selected window. Hypothesis windows require explicit opt-in.
    static std::optional<std::uint16_t> decodeAddress(
        Swp00HostWindow window,
        std::uint32_t cpuAddress,
        bool allowHypothesis = false) noexcept;

    bool write8(Swp00HostProfile profile,
                std::uint32_t cpuAddress,
                std::uint8_t data,
                bool allowHypothesis = false) noexcept;

    bool read8(Swp00HostProfile profile,
               std::uint32_t cpuAddress,
               std::uint8_t& data,
               bool allowHypothesis = false) noexcept;

private:
    Swp00& device_;
};

} // namespace cs1x
