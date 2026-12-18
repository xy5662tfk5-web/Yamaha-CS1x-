#include "cs1x/cs1x_ic21_pinout_candidate.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <string_view>

int main() {
    using Candidate = cs1x::Cs1xIc21Msm534021bPinoutCandidate;

    static_assert(Candidate::comparisonPackagePins == 32);
    static_assert(Candidate::comparisonAddressBits == 19);
    static_assert(Candidate::comparisonDataBits == 8);
    static_assert(Candidate::exactTargetOrganizationVerified);
    static_assert(Candidate::targetCapacityBytes == 0x080000);
    static_assert(Candidate::targetLogicalAddressBits == 19);
    static_assert(Candidate::targetLogicalDataBits == 8);
    static_assert(Candidate::targetSupplyMillivolts == 5000);
    static_assert(Candidate::targetTtlCompatible);
    static_assert(Candidate::targetAsynchronousIo);
    static_assert(Candidate::exactCs1xSchematicPinAssignmentsVerified);
    static_assert(Candidate::schematicTerminalCount == 32);
    static_assert(!Candidate::exactTargetPartDatasheetPinoutVerified);
    static_assert(!Candidate::targetPackagePinsVerified);
    static_assert(Candidate::targetPackagePinCount == 0);
    static_assert(!Candidate::exactTargetPartPinoutVerified);
    static_assert(!Candidate::boardNetConnectionsVerified);
    static_assert(Candidate::evidence ==
                  cs1x::Cs1xRomPinoutEvidence::ExactTargetSchematic);

    assert(Candidate::referenceDesignator == "IC21");
    assert(Candidate::targetPartMarking == "MSM534021B");
    assert(Candidate::targetYamahaPartNumber == "XS291A00");
    assert(Candidate::comparisonPartMarking == "MSM534001E");
    assert(Candidate::historicalRelatedPartMarking == "MSM534001A");
    assert(!Candidate::targetOrganizationSource.empty());
    assert(!Candidate::targetElectricalSource.empty());
    assert(!Candidate::historicalRelatedPartSource.empty());
    assert(Candidate::comparisonChipEnablePin == 22);
    assert(Candidate::comparisonOutputEnablePin == 24);
    assert(Candidate::comparisonGroundPin == 16);
    assert(Candidate::comparisonSupplyPin == 32);

    const std::array<std::string_view, 32> expectedSchematicSignals{{
        "NC", "A16", "A15", "A12", "A7", "A6", "A5", "A4",
        "A3", "A2", "A1", "A0", "D0", "D1", "D2", "VSS",
        "D3", "D4", "D5", "D6", "D7", "CE", "A10", "OE",
        "A11", "A9", "A8", "A13", "A14", "A17", "A18", "VCC"
    }};
    for (std::size_t i = 0; i < expectedSchematicSignals.size(); ++i) {
        assert(Candidate::cs1xSchematicPinsByNumber[i].signal == expectedSchematicSignals[i]);
        assert(Candidate::cs1xSchematicPinsByNumber[i].pin == i + 1);
    }

    const std::array<std::string_view, 19> expectedAddressNames{{
        "A0", "A1", "A2", "A3", "A4", "A5", "A6", "A7", "A8", "A9",
        "A10", "A11", "A12", "A13", "A14", "A15", "A16", "A17", "A18"
    }};
    const std::array<std::uint8_t, 19> expectedAddressNumbers{{
        12, 11, 10, 9, 8, 7, 6, 5, 27, 26, 23, 25, 4, 28, 29, 3, 2, 30, 31
    }};
    for (std::size_t i = 0; i < expectedAddressNames.size(); ++i) {
        assert(Candidate::comparisonAddressPins[i].signal == expectedAddressNames[i]);
        assert(Candidate::comparisonAddressPins[i].pin == expectedAddressNumbers[i]);
    }

    const std::array<std::string_view, 8> expectedDataNames{{
        "D0", "D1", "D2", "D3", "D4", "D5", "D6", "D7"
    }};
    const std::array<std::uint8_t, 8> expectedDataNumbers{{
        13, 14, 15, 17, 18, 19, 20, 21
    }};
    for (std::size_t i = 0; i < expectedDataNames.size(); ++i) {
        assert(Candidate::comparisonDataPins[i].signal == expectedDataNames[i]);
        assert(Candidate::comparisonDataPins[i].pin == expectedDataNumbers[i]);
    }

    return 0;
}
