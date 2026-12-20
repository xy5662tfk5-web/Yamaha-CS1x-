#include "cs1x/cs1x_wave_bus_hypothesis.hpp"

#include <cassert>
#include <cstdint>
#include <string>

int main() {
    using namespace cs1x;

    Swp00WaveBusMap map;
    std::string error;
    assert(makeCs1xContiguousWaveRomHypothesisMap(map, &error));
    assert(error.empty());
    assert(map.windows().size() == 2);

    const auto& wave1 = map.windows()[0];
    const auto& wave2 = map.windows()[1];

    assert(wave1.chip == WaveRomChip::WaveRom1_32Mbit);
    assert(wave1.busBase == 0x000000);
    assert(wave1.chipOffset == 0);
    assert(wave1.length == 0x400000);
    assert(wave1.evidence == WaveMapEvidence::Hypothesis);

    assert(wave2.chip == WaveRomChip::WaveRom2_4Mbit);
    assert(wave2.busBase == 0x400000);
    assert(wave2.chipOffset == 0);
    assert(wave2.length == 0x080000);
    assert(wave2.evidence == WaveMapEvidence::Hypothesis);

    // The candidate is intentionally unusable under the production evidence
    // policy, and only becomes eligible under an explicit test override.
    assert(!map.covers(0x000000, 1, false));
    assert(!map.covers(0x400000, 1, false));
    assert(map.covers(0x000000, 1, true));
    assert(map.covers(0x400000, 1, true));
    assert(map.covers(0x47ffff, 1, true));
    assert(!map.covers(0x480000, 1, true));

    return 0;
}
