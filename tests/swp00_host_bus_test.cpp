#include "cs1x/swp00_host_bus.hpp"

#include <cassert>
#include <cstdint>

int main() {
    using namespace cs1x;

    const auto qs300 = Swp00HostBus::windowFor(
        Swp00HostProfile::Qs300SubCpuMame);
    assert(qs300.baseAddress == 0x00200000U);
    assert(qs300.byteLength == 0x800U);
    assert(qs300.evidence == Swp00HostMapEvidence::MameDriver);

    assert(Swp00HostBus::decodeAddress(qs300, 0x00200000U) == 0x000U);
    assert(Swp00HostBus::decodeAddress(qs300, 0x00200001U) == 0x001U);
    assert(Swp00HostBus::decodeAddress(qs300, 0x002007ffU) == 0x7ffU);
    assert(!Swp00HostBus::decodeAddress(qs300, 0x001fffffU));
    assert(!Swp00HostBus::decodeAddress(qs300, 0x00200800U));

    const auto cs1x = Swp00HostBus::windowFor(
        Swp00HostProfile::Cs1xMainCpuHypothesis);
    assert(cs1x.baseAddress == 0x00400000U);
    assert(cs1x.evidence == Swp00HostMapEvidence::Cs1xHypothesis);
    assert(!Swp00HostBus::decodeAddress(cs1x, 0x00400000U));
    assert(Swp00HostBus::decodeAddress(
        cs1x, 0x00400000U, true) == 0x000U);
    assert(Swp00HostBus::decodeAddress(
        cs1x, 0x004007ffU, true) == 0x7ffU);

    Swp00 swp;
    Swp00HostBus bus(swp);
    // The QS300 host window is usable without relaxing evidence gates.
    assert(!bus.write8(Swp00HostProfile::Qs300SubCpuMame,
                       0x00200000U, 0x00U, false) == false);
    // The CS1x candidate remains opt-in until physical decode is confirmed.
    assert(!bus.write8(Swp00HostProfile::Cs1xMainCpuHypothesis,
                       0x00400000U, 0x00U, false));
    assert(bus.write8(Swp00HostProfile::Cs1xMainCpuHypothesis,
                      0x00400000U, 0x00U, true));
    return 0;
}
