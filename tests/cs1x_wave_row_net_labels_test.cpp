#include "cs1x/cs1x_wave_row_net_labels.hpp"
#include "cs1x/swp00_wave_memory_bus_pinout.hpp"

#include <array>
#include <cassert>
#include <string_view>

int main() {
    using Labels = cs1x::Cs1xWaveRowSchematicLabels;
    static_assert(Labels::addressLabels.size() == 23);
    static_assert(Labels::dataLabels.size() == 16);
    static_assert(cs1x::kSwp00WaveMemoryAddressPins.size() == 24);
    static_assert(cs1x::kSwp00WaveMemoryDataPins.size() == 8);
    static_assert(!Labels::pcbRevisionMatched);
    static_assert(!Labels::swp00AddressEndpointsVerified);
    static_assert(!Labels::swp00DataEndpointsVerified);
    static_assert(!Labels::ic20AddressEndpointsVerified);
    static_assert(!Labels::ic20DataLaneSelectionVerified);
    static_assert(!Labels::ic21AddressEndpointsVerified);
    static_assert(!Labels::ic21DataEndpointsVerified);
    static_assert(!Labels::ic20CeOeNetsVerified);
    static_assert(!Labels::ic21CeOeNetsVerified);
    static_assert(!Labels::ic22InputOutputNetsVerified);
    static_assert(!Labels::decoderOutputAssignmentsVerified);
    static_assert(cs1x::cs1xWaveRowLabelsAreUnique());

    assert(Labels::source.find("printed p.62") != std::string_view::npos);
    assert(Labels::addressLabels.front() == "WA0");
    assert(Labels::addressLabels.back() == "WA22");
    assert(Labels::dataLabels.front() == "WD0");
    assert(Labels::dataLabels.back() == "WD15");
    assert(Labels::addressLabels.size() !=
           cs1x::kSwp00WaveMemoryAddressPins.size());
    assert(Labels::dataLabels.size() !=
           cs1x::kSwp00WaveMemoryDataPins.size());
    return 0;
}
