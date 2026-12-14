#include "cs1x/cs1x_ic22_pinout.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <string_view>

int main() {
    using Pinout = cs1x::Cs1xSc7su04felIc22Pinout;

    static_assert(Pinout::packagePinCount == 5);
    static_assert(Pinout::exactMarkingComponentPinoutVerified);
    static_assert(!Pinout::boardNetConnectionsVerified);
    static_assert(Pinout::outputIsInvertedInput);
    static_assert(Pinout::ncPin == 1);
    static_assert(Pinout::inputPin == 2);
    static_assert(Pinout::groundPin == 3);
    static_assert(Pinout::outputPin == 4);
    static_assert(Pinout::supplyPin == 5);

    assert(Pinout::referenceDesignator == "IC22");
    assert(Pinout::sharedCs1xReferences == "IC3, IC22");
    assert(Pinout::partMarking == "SC7SU04FEL");
    assert(Pinout::yamahaPartNumber == "X1348A00");
    assert(Pinout::function == "single inverter");

    const std::array<std::string_view, 5> expectedSignals{{
        "NC", "IN", "VSS", "OUT", "VDD"
    }};
    for (std::size_t i = 0; i < expectedSignals.size(); ++i) {
        assert(Pinout::pinsByNumber[i].signal == expectedSignals[i]);
        assert(Pinout::pinsByNumber[i].number == i + 1);
    }

    return 0;
}
