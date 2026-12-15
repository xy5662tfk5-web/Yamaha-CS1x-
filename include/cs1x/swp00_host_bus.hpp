#pragma once

#include "cs1x/swp00.hpp"

#include <cstdint>
#include <optional>

namespace cs1x {

// Host-side address windows are kept separate from SWP00's 11-bit register
// interface. The QS300 base comes from MAME's subCPU map. The CS1x base is
// an explicit research hypothesis from the service-manual CS2/decoder path;
// it is not enabled as a verified hardware fact.
enum class Swp00HostProfile : std::uint8_t {
    Qs300SubCpuMame,
    Cs1xMainCpuHypothesis
};

enum class Swp00HostMapEvidence : std::uint8_t {
    MameDriver,
    Cs1xHypothesis
};

struct Swp00HostWindow {
    std::uint32_t baseAddress{};
    std::uint32_t byteLength{};
    Swp00HostMapEvidence evidence{Swp00HostMapEvidence::Cs1xHypothesis};
};

class Swp00HostBus {
public:
    explicit Swp00HostBus(Swp00& device) noexcept : device_(device) {}

    static constexpr Swp00HostWindow windowFor(
        Swp00HostProfile profile) noexcept {
        switch (profile) {
        case Swp00HostProfile::Qs300SubCpuMame:
            return {0x00200000U, 0x800U, Swp00HostMapEvidence::MameDriver};
        case Swp00HostProfile::Cs1xMainCpuHypothesis:
            return {0x00400000U, 0x800U, Swp00HostMapEvidence::Cs1xHypothesis};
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
