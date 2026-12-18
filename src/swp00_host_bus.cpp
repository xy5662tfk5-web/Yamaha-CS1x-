#include "cs1x/swp00_host_bus.hpp"

namespace cs1x {

std::optional<std::uint16_t> Swp00HostBus::decodeAddress(
    Swp00HostWindow window,
    std::uint32_t cpuAddress,
    bool allowHypothesis) noexcept {
    if (window.byteLength != 0x800U)
        return std::nullopt;
    if (window.cpuAddressStride != 1U && window.cpuAddressStride != 2U)
        return std::nullopt;
    if (window.evidence == Swp00HostMapEvidence::Cs1xHypothesis &&
        !allowHypothesis)
        return std::nullopt;
    if (cpuAddress < window.baseAddress)
        return std::nullopt;

    const auto cpuDelta = cpuAddress - window.baseAddress;
    if ((cpuDelta % window.cpuAddressStride) != 0U)
        return std::nullopt;

    const auto registerOffset = cpuDelta / window.cpuAddressStride;
    if (registerOffset >= window.byteLength)
        return std::nullopt;
    return static_cast<std::uint16_t>(registerOffset);
}

bool Swp00HostBus::write8(Swp00HostProfile profile,
                          std::uint32_t cpuAddress,
                          std::uint8_t data,
                          bool allowHypothesis) noexcept {
    const auto offset = decodeAddress(
        windowFor(profile), cpuAddress, allowHypothesis);
    if (!offset)
        return false;
    device_.write_register(*offset, data);
    return true;
}

bool Swp00HostBus::read8(Swp00HostProfile profile,
                         std::uint32_t cpuAddress,
                         std::uint8_t& data,
                         bool allowHypothesis) noexcept {
    const auto offset = decodeAddress(
        windowFor(profile), cpuAddress, allowHypothesis);
    if (!offset)
        return false;
    data = device_.read_register(*offset);
    return true;
}

} // namespace cs1x
