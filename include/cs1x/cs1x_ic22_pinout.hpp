#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace cs1x {

// The CS1x Service Manual's own IC block diagram is the controlling source
// for this model's terminal numbering. It identifies IC3 and IC22 as
// SC7SU04FEL (Yamaha X1348A00), a single inverter, and labels five terminals
// as 1,2,3,5,6. Pin 4 is not shown. Other Yamaha products depict a five-pin
// 1..5 variant for the same marking; do not substitute that product-specific
// map for the CS1x pin numbering.
struct Cs1xSc7su04felIc22Pinout {
    static constexpr std::string_view referenceDesignator = "IC22";
    static constexpr std::string_view sharedCs1xReferences = "IC3, IC22";
    static constexpr std::string_view partMarking = "SC7SU04FEL";
    static constexpr std::string_view yamahaPartNumber = "X1348A00";

    // The CS1x/S80 schematic symbol uses terminal numbers up to 6 and labels
    // 1,2,3,5,6; terminal 4 is omitted. Other Yamaha manuals show a five-pin
    // variant with different numbering for the same text marking, so this
    // diagram must not be treated as proof of the fitted physical package.
// Other Yamaha service manuals for the same SC7SU04FEL marking show the
// conventional five-pin assignment (OUT=4, VDD=5). Keep it as a comparison
// candidate until the fitted IC22 package and board revision are inspected.
    static constexpr std::uint8_t packagePinCount = 0; // not established
    static constexpr std::uint8_t highestNumberedTerminalShown = 6;
    static constexpr std::uint8_t cs1xManualLabelledTerminalCount = 5;
    static constexpr bool exactCs1xPinDiagramVerified = true;
    static constexpr bool pin4FunctionKnown = false;
    static constexpr bool packageGeometryVerified = false;
    static constexpr bool boardNetConnectionsVerified = false;

    static constexpr std::uint8_t ncPin = 1;
    static constexpr std::uint8_t inputPin = 2;
    static constexpr std::uint8_t groundPin = 3;
    // These two numbers reproduce the CS1x manual's IC-block symbol only;
    // do not interpret them as verified physical package pins.
    static constexpr std::uint8_t outputPin = 5; // CS1x schematic terminal
    static constexpr std::uint8_t supplyPin = 6; // CS1x schematic terminal

    // Alternative five-pin SOT-153/SOT-23 drawing found for the same device
    // marking in other Yamaha service manuals. This is a comparison candidate,
    // not a production pin map for the fitted CS1x IC22.
    static constexpr std::uint8_t comparisonPackagePinCount = 5;
    static constexpr std::uint8_t comparisonOutputPin = 4;
    static constexpr std::uint8_t comparisonSupplyPin = 5;
    static constexpr bool comparisonFivePinCandidateVerified = true;
    static constexpr bool fittedBoardPinoutVerified = false;

    static constexpr std::string_view function = "single inverter";
    static constexpr bool outputIsInvertedInput = true;

    struct Pin {
        std::string_view signal{};
        std::uint8_t number{};
    };

    // These are the signal pins explicitly labelled in the CS1x diagram.
    // Pin 4 is intentionally omitted because its function is not shown.
    inline static constexpr std::array<Pin, 5> identifiedPins{{
        {"NC", 1}, {"IN", 2}, {"VSS", 3}, {"OUT", 5}, {"VDD", 6}
    }};

    // Related Yamaha drawings' five-lead comparison pinout. This separate
    // array prevents the candidate mapping from being confused with the
    // CS1x schematic terminal labels above.
    inline static constexpr std::array<Pin, 5> comparisonPins{{
        {"NC", 1}, {"IN", 2}, {"VSS", 3}, {"OUT", 4}, {"VDD", 5}
    }};
};

constexpr bool cs1xIc22IdentifiedPinsAreUnique() noexcept {
    const auto& pins = Cs1xSc7su04felIc22Pinout::identifiedPins;
    for (std::size_t i = 0; i < pins.size(); ++i) {
        for (std::size_t j = i + 1; j < pins.size(); ++j) {
            if (pins[i].number == pins[j].number) return false;
        }
    }
    return true;
}

constexpr bool cs1xIc22ComparisonPinsAreUnique() noexcept {
    const auto& pins = Cs1xSc7su04felIc22Pinout::comparisonPins;
    for (std::size_t i = 0; i < pins.size(); ++i) {
        for (std::size_t j = i + 1; j < pins.size(); ++j) {
            if (pins[i].number == pins[j].number) return false;
        }
    }
    return true;
}

static_assert(Cs1xSc7su04felIc22Pinout::exactCs1xPinDiagramVerified);
static_assert(Cs1xSc7su04felIc22Pinout::packagePinCount == 0);
static_assert(Cs1xSc7su04felIc22Pinout::highestNumberedTerminalShown == 6);
static_assert(Cs1xSc7su04felIc22Pinout::cs1xManualLabelledTerminalCount == 5);
static_assert(Cs1xSc7su04felIc22Pinout::comparisonPackagePinCount == 5);
static_assert(Cs1xSc7su04felIc22Pinout::comparisonOutputPin == 4);
static_assert(Cs1xSc7su04felIc22Pinout::comparisonSupplyPin == 5);
static_assert(Cs1xSc7su04felIc22Pinout::comparisonFivePinCandidateVerified);
static_assert(!Cs1xSc7su04felIc22Pinout::fittedBoardPinoutVerified);
static_assert(!Cs1xSc7su04felIc22Pinout::pin4FunctionKnown);
static_assert(!Cs1xSc7su04felIc22Pinout::packageGeometryVerified);
static_assert(!Cs1xSc7su04felIc22Pinout::boardNetConnectionsVerified);
static_assert(cs1xIc22IdentifiedPinsAreUnique(),
              "CS1x IC22 identified schematic terminals must be unique");
static_assert(cs1xIc22ComparisonPinsAreUnique(),
              "IC22 comparison package pins must be unique");

} // namespace cs1x
