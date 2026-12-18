#include "cs1x/swp00_host_bus.hpp"
#include "cs1x/swp00_wave_rom_read_port.hpp"

#include <cassert>
#include <cstdint>
#include <utility>
#include <vector>

namespace {

std::uint32_t cpu_address(std::uint32_t base,
                          std::uint16_t register_offset,
                          std::uint8_t stride) {
    return base + static_cast<std::uint32_t>(register_offset) * stride;
}

void program_read_address(cs1x::Swp00HostBus& bus,
                          cs1x::Swp00HostProfile profile,
                          std::uint32_t base,
                          std::uint8_t stride,
                          std::uint32_t address) {
    using Port = cs1x::Swp00WaveRomReadPort;
    const auto bytes = Port::encodeAddress(address);
    assert(bus.write8(profile,
        cpu_address(base, Port::addressHighOffset(), stride), bytes.high, true));
    assert(bus.write8(profile,
        cpu_address(base, Port::addressMiddleOffset(), stride), bytes.middle, true));
    assert(bus.write8(profile,
        cpu_address(base, Port::addressLowOffset(), stride), bytes.low, true));

    std::uint8_t value = 0;
    assert(bus.read8(profile,
        cpu_address(base, Port::addressHighOffset(), stride), value, true));
    assert(value == bytes.high);
    assert(bus.read8(profile,
        cpu_address(base, Port::addressMiddleOffset(), stride), value, true));
    assert(value == bytes.middle);
    assert(bus.read8(profile,
        cpu_address(base, Port::addressLowOffset(), stride), value, true));
    assert(value == bytes.low);
}

void exercise_probe_profile(cs1x::Swp00HostProfile profile,
                            std::uint8_t stride) {
    using namespace cs1x;
    constexpr std::uint32_t base = 0x00400000U;

    Swp00 swp;
    std::vector<std::uint8_t> wave1(0x400000U);
    for (std::size_t i = 0; i < wave1.size(); ++i)
        wave1[i] = static_cast<std::uint8_t>(
            (i * 73U + (i >> 8U) * 19U + 0x35U) & 0xffU);
    const auto first = wave1.front();
    const auto last = wave1.back();
    swp.set_wave_rom(std::move(wave1));

    Swp00HostBus bus(swp);
    std::uint8_t data = 0;

    // Do not modify the undocumented access-control latch. Read its raw
    // status only; MAME reports ready (0), but physical timing still needs
    // a bench capture before a hardware busy mask/delay can be frozen.
    assert(bus.read8(profile, cpu_address(base, 0x002, stride), data, true));
    assert(data == 0x00);

    program_read_address(bus, profile, base, stride, 0x000000U);
    assert(bus.read8(profile, cpu_address(base, 0x003, stride), data, true));
    assert(data == first);
    assert(bus.read8(profile, cpu_address(base, 0x003, stride), data, true));
    const auto expectedSecond = static_cast<std::uint8_t>(
        (1U * 73U + 0U * 19U + 0x35U) & 0xffU);
    assert(data == expectedSecond);

    // Read the final byte of the known 4-MiB reference. A subsequent read
    // advances to 0x400000, but because this simulated image contains no
    // Wave2 data the read must return the core's out-of-range 0xFF value.
    program_read_address(bus, profile, base, stride, 0x3fffffU);
    assert(bus.read8(profile, cpu_address(base, 0x003, stride), data, true));
    assert(data == last);
    assert(bus.read8(profile, cpu_address(base, 0x003, stride), data, true));
    assert(data == 0xffU);

    // The candidate CS1x window cannot be used without explicit opt-in.
    assert(!bus.read8(profile, cpu_address(base, 0x003, stride), data, false));
}

} // namespace

int main() {
    using namespace cs1x;

    const auto qs300 = Swp00HostBus::windowFor(
        Swp00HostProfile::Qs300SubCpuMame);
    assert(qs300.baseAddress == 0x00200000U);
    assert(qs300.byteLength == 0x800U);
    assert(qs300.cpuAddressStride == 1U);
    assert(qs300.evidence == Swp00HostMapEvidence::MameDriver);

    assert(Swp00HostBus::decodeAddress(qs300, 0x00200000U) == 0x000U);
    assert(Swp00HostBus::decodeAddress(qs300, 0x00200001U) == 0x001U);
    assert(Swp00HostBus::decodeAddress(qs300, 0x002007ffU) == 0x7ffU);
    assert(!Swp00HostBus::decodeAddress(qs300, 0x001fffffU));
    assert(!Swp00HostBus::decodeAddress(qs300, 0x00200800U));

    const auto cs1x8 = Swp00HostBus::windowFor(
        Swp00HostProfile::Cs1xMainCpu8BitAreaHypothesis);
    assert(cs1x8.baseAddress == 0x00400000U);
    assert(cs1x8.cpuAddressStride == 1U);
    assert(cs1x8.evidence == Swp00HostMapEvidence::Cs1xHypothesis);
    assert(!Swp00HostBus::decodeAddress(cs1x8, 0x00400000U));
    assert(Swp00HostBus::decodeAddress(cs1x8, 0x00400000U, true) == 0x000U);
    assert(Swp00HostBus::decodeAddress(cs1x8, 0x004007ffU, true) == 0x7ffU);

    const auto cs1x16 = Swp00HostBus::windowFor(
        Swp00HostProfile::Cs1xMainCpu16BitUpperLaneHypothesis);
    assert(cs1x16.baseAddress == 0x00400000U);
    assert(cs1x16.byteLength == 0x800U);
    assert(cs1x16.cpuAddressStride == 2U);
    assert(!Swp00HostBus::decodeAddress(cs1x16, 0x00400000U));
    assert(Swp00HostBus::decodeAddress(cs1x16, 0x00400000U, true) == 0x000U);
    assert(Swp00HostBus::decodeAddress(cs1x16, 0x00400002U, true) == 0x001U);
    assert(Swp00HostBus::decodeAddress(cs1x16, 0x00400ffeU, true) == 0x7ffU);
    assert(!Swp00HostBus::decodeAddress(cs1x16, 0x00400001U, true));
    assert(!Swp00HostBus::decodeAddress(cs1x16, 0x00401000U, true));

    // The 8-bit and 16-bit upper-lane hypotheses are mutually exclusive
    // translations of the same SWP00 register offsets.
    exercise_probe_profile(
        Swp00HostProfile::Cs1xMainCpu8BitAreaHypothesis, 1U);
    exercise_probe_profile(
        Swp00HostProfile::Cs1xMainCpu16BitUpperLaneHypothesis, 2U);

    return 0;
}
