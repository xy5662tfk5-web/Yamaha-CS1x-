#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace cs1x {

// The CS1x parts list identifies IC3 and IC22 as SC7SU04FEL (Yamaha
// X1348A00), inverter gates. A Yamaha service-manual pin/block diagram for
// the exact SC7SU04FEL marking gives the five-terminal pin assignment below.
// This is component-level evidence only: it does not say which IC22 board
// net reaches WA/WD, a ROM control, or any other destination.
struct Cs1xSc7su04felIc22Pinout {
    static constexpr std::string_view referenceDesignator = "IC22";
    static constexpr std::string_view sharedCs1xReferences = "IC3, IC22";
    static constexpr std::string_view partMarking = "SC7SU04FEL";
    static constexpr std::string_view yamahaPartNumber = "X1348A00";
    static constexpr std::uint8_t packagePinCount = 5;
    static constexpr bool exactMarkingComponentPinoutVerified = true;
    static constexpr bool boardNetConnectionsVerified = false;

    static constexpr std::uint8_t ncPin = 1;
    static constexpr std::uint8_t inputPin = 2;
    static constexpr std::uint8_t groundPin = 3;
    static constexpr std::uint8_t outputPin = 4;
    static constexpr std::uint8_t supplyPin = 5;

    static constexpr std::string_view function = "single inverter";
    static constexpr bool outputIsInvertedInput = true;

    // Physical package pin numbers from the exact-marking SC7SU04FEL
    // component diagram. No DM net names or destinations are inferred.
    struct Pin {
        std::string_view signal{};
        std::uint8_t number{};
    };
    inline static constexpr std::array<Pin, 5> pinsByNumber{{
        {"NC", 1}, {"IN", 2}, {"VSS", 3}, {"OUT", 4}, {"VDD", 5}
    }};
};

constexpr bool cs1xIc22PinNumbersAreUnique() noexcept {
    const auto& pins = Cs1xSc7su04felIc22Pinout::pinsByNumber;
    for (std::size_t i = 0; i < pins.size(); ++i) {
        if (pins[i].number != i + 1) return false;
        for (std::size_t j = i + 1; j < pins.size(); ++j) {
            if (pins[i].number == pins[j].number) return false;
        }
    }
    return true;
}

static_assert(Cs1xSc7su04felIc22Pinout::packagePinCount == 5);
static_assert(Cs1xSc7su04felIc22Pinout::exactMarkingComponentPinoutVerified);
static_assert(!Cs1xSc7su04felIc22Pinout::boardNetConnectionsVerified);
static_assert(cs1xIc22PinNumbersAreUnique(),
              "IC22 pin diagram must cover pins 1..5 exactly once");

} // namespace cs1x
