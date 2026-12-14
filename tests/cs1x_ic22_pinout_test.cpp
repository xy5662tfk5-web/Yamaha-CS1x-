#include "cs1x/cs1x_ic22_pinout.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <string_view>

int main() {
    using Pinout = cs1x::Cs1xSc7su04felIc22Pinout;

    static_assert(Pinout::exactCs1xPinDiagramVerified);
    static_assert(Pinout::packagePinCount == 0);
    static_assert(Pinout::highestNumberedTerminalShown == 6);
    static_assert(Pinout::cs1xManualLabelledTerminalCount == 5);
    static_assert(!Pinout::pin4FunctionKnown);
    static_assert(!Pinout::packageGeometryVerified);
    static_assert(!Pinout::boardNetConnectionsVerified);
    static_assert(Pinout::outputIsInvertedInput);
    static_assert(Pinout::ncPin == 1);
    static_assert(Pinout::inputPin == 2);
    static_assert(Pinout::groundPin == 3);
    static_assert(Pinout::outputPin == 5);
    static_assert(Pinout::supplyPin == 6);
    static_assert(Pinout::comparisonPackagePinCount == 5);
    static_assert(Pinout::comparisonOutputPin == 4);
    static_assert(Pinout::comparisonSupplyPin == 5);
    static_assert(Pinout::comparisonFivePinCandidateVerified);
    static_assert(!Pinout::fittedBoardPinoutVerified);

    assert(Pinout::referenceDesignator == "IC22");
    assert(Pinout::sharedCs1xReferences == "IC3, IC22");
    assert(Pinout::partMarking == "SC7SU04FEL");
    assert(Pinout::yamahaPartNumber == "X1348A00");
    assert(Pinout::function == "single inverter");

    const std::array<std::string_view, 5> expectedSignals{{
        "NC", "IN", "VSS", "OUT", "VDD"
    }};
    const std::array<std::uint8_t, 5> expectedPins{{1, 2, 3, 5, 6}};
    for (std::size_t i = 0; i < expectedSignals.size(); ++i) {
        assert(Pinout::identifiedPins[i].signal == expectedSignals[i]);
        assert(Pinout::identifiedPins[i].number == expectedPins[i]);
    }

    const std::array<std::string_view, 5> expectedComparisonSignals{{
        "NC", "IN", "VSS", "OUT", "VDD"
    }};
    const std::array<std::uint8_t, 5> expectedComparisonPins{{1, 2, 3, 4, 5}};
    for (std::size_t i = 0; i < expectedComparisonSignals.size(); ++i) {
        assert(Pinout::comparisonPins[i].signal == expectedComparisonSignals[i]);
        assert(Pinout::comparisonPins[i].number == expectedComparisonPins[i]);
    }

    return 0;
}
