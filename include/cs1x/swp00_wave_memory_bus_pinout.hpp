#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace cs1x {

// Physical SWP00 pin numbers from the Yamaha CS1x Service Manual LSI pin
// description (printed page 17, ManualSLib page 15/61).
// MD is sampled into SWP00; MA is driven out by SWP00.
struct Swp00WaveBusPin {
    std::uint8_t pin{};
    std::uint8_t bit{};
};

inline constexpr std::array<Swp00WaveBusPin, 8>
    kSwp00WaveMemoryDataPins{{
        {49, 0}, {51, 1}, {52, 2}, {53, 3},
        {54, 4}, {55, 5}, {56, 6}, {57, 7}
    }};

inline constexpr std::array<Swp00WaveBusPin, 24>
    kSwp00WaveMemoryAddressPins{{
        {59, 0}, {60, 1}, {61, 2}, {62, 3}, {63, 4}, {64, 5},
        {65, 6}, {67, 7}, {68, 8}, {69, 9}, {70, 10}, {71, 11},
        {72, 12}, {74, 13}, {75, 14}, {76, 15}, {77, 16}, {78, 17},
        {79, 18}, {81, 19}, {82, 20}, {83, 21}, {84, 22}, {85, 23}
    }};

constexpr bool swp00WaveBusPinsAreUnique(
    const std::array<Swp00WaveBusPin, 8>& dataPins,
    const std::array<Swp00WaveBusPin, 24>& addressPins) noexcept {
    for (std::size_t i = 0; i < dataPins.size(); ++i) {
        for (std::size_t j = i + 1; j < dataPins.size(); ++j) {
            if (dataPins[i].pin == dataPins[j].pin) return false;
        }
        for (const auto& address : addressPins) {
            if (dataPins[i].pin == address.pin) return false;
        }
    }
    for (std::size_t i = 0; i < addressPins.size(); ++i) {
        for (std::size_t j = i + 1; j < addressPins.size(); ++j) {
            if (addressPins[i].pin == addressPins[j].pin) return false;
        }
    }
    return true;
}

static_assert(kSwp00WaveMemoryDataPins.size() == 8,
              "SWP00 wave memory data bus must be 8 bits");
static_assert(kSwp00WaveMemoryAddressPins.size() == 24,
              "SWP00 wave memory address bus must be 24 bits");
static_assert(swp00WaveBusPinsAreUnique(
                  kSwp00WaveMemoryDataPins,
                  kSwp00WaveMemoryAddressPins),
              "SWP00 wave bus pin assignments must be unique");

} // namespace cs1x
