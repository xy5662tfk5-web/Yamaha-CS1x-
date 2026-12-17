#include "cs1x/cs1x_wave1_qy700_comparison.hpp"
#include "cs1x/swp00_wave_memory_bus_pinout.hpp"

#include <cassert>

int main() {
    using Reference = cs1x::Cs1xWave1Qy700Comparison;
    static_assert(Reference::waveRomCapacityBytes == 0x400000U);
    static_assert(Reference::swp00WaveAddressBits == 24);
    static_assert(Reference::swp00WaveDataBits == 8);
    static_assert(cs1x::kSwp00WaveMemoryAddressPins.size() ==
                  Reference::swp00WaveAddressBits);
    static_assert(cs1x::kSwp00WaveMemoryDataPins.size() ==
                  Reference::swp00WaveDataBits);
    static_assert(Reference::sameSwp00MarkingAsCs1x);
    static_assert(Reference::sameWaveRomPartAsCs1xIc20);
    static_assert(Reference::waveRomMarking == "MX23C3210MC-12");
    static_assert(Reference::waveRomYamahaPartNumber == "XR709A00");
    static_assert(Reference::qy700SchematicCallsWaveRom8or16);
    static_assert(!Reference::qy700ByteStrapMeasured);
    static_assert(Reference::waveRomChipCount == 1);
    static_assert(!Reference::qy700HasCs1xIc21Wave2);
    static_assert(!Reference::qy700BoardNetsTransferableToCs1x);
    static_assert(!Reference::qy700CanAuthenticateCs1xIc20PhysicalDump);
    static_assert(!Reference::qy700CanSupplyCs1xIc21Data);

    assert(Reference::model == "Yamaha QY700");
    assert(Reference::swp00Reference == "IC30");
    assert(Reference::waveRomReference == "IC32");
    assert(Reference::dmBoardRevision == "XR922B0");
    assert(Reference::sourceUrl.find("qy700-service-manual") !=
           std::string_view::npos);
    return 0;
}
