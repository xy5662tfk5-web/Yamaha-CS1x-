#include "cs1x/swp00_wave_memory_bus_pinout.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>

int main() {
    using namespace cs1x;

    constexpr std::array<std::uint8_t, 8> expectedDataPins{{
        49, 51, 52, 53, 54, 55, 56, 57
    }};
    constexpr std::array<std::uint8_t, 24> expectedAddressPins{{
        59, 60, 61, 62, 63, 64, 65, 67, 68, 69, 70, 71,
        72, 74, 75, 76, 77, 78, 79, 81, 82, 83, 84, 85
    }};

    for (std::size_t bit = 0; bit < expectedDataPins.size(); ++bit) {
        assert(kSwp00WaveMemoryDataPins[bit].bit == bit);
        assert(kSwp00WaveMemoryDataPins[bit].pin == expectedDataPins[bit]);
    }
    for (std::size_t bit = 0; bit < expectedAddressPins.size(); ++bit) {
        assert(kSwp00WaveMemoryAddressPins[bit].bit == bit);
        assert(kSwp00WaveMemoryAddressPins[bit].pin == expectedAddressPins[bit]);
    }

    assert(swp00WaveBusPinsAreUnique(
        kSwp00WaveMemoryDataPins, kSwp00WaveMemoryAddressPins));

    std::cout << "SWP00 wave-memory bus pinout tests passed.\n";
    return 0;
}
