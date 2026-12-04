#include "cs1x/cs1x_ic21_pinout_candidate.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <string_view>

int main() {
    using Candidate = cs1x::Cs1xIc21Msm534021bPinoutCandidate;

    static_assert(Candidate::packagePins == 32);
    static_assert(Candidate::addressBits == 19);
    static_assert(Candidate::dataBits == 8);
    static_assert(Candidate::exactTargetOrganizationVerified);
    static_assert(Candidate::targetCapacityBytes == 0x080000);
    static_assert(Candidate::targetLogicalAddressBits == 19);
    static_assert(Candidate::targetLogicalDataBits == 8);
    static_assert(!Candidate::exactTargetPartPinoutVerified);
    static_assert(!Candidate::boardNetConnectionsVerified);
    static_assert(Candidate::evidence ==
                  cs1x::Cs1xRomPinoutEvidence::RelatedPartOnly);
    static_assert(!Candidate::exactTargetPartPinoutVerified);
    static_assert(!Candidate::boardNetConnectionsVerified);

    assert(Candidate::referenceDesignator == "IC21");
    assert(Candidate::targetPartMarking == "MSM534021B");
    assert(Candidate::targetYamahaPartNumber == "XS291A00");
    assert(Candidate::comparisonPartMarking == "MSM534001E");
    assert(!Candidate::targetOrganizationSource.empty());
    assert(Candidate::chipEnablePin == 22);
    assert(Candidate::outputEnablePin == 24);
    assert(Candidate::groundPin == 16);
    assert(Candidate::supplyPin == 32);

    const std::array<std::string_view, 19> expectedAddressNames{{
        "A0", "A1", "A2", "A3", "A4", "A5", "A6", "A7", "A8", "A9",
        "A10", "A11", "A12", "A13", "A14", "A15", "A16", "A17", "A18"
    }};
    const std::array<std::uint8_t, 19> expectedAddressNumbers{{
        12, 11, 10, 9, 8, 7, 6, 5, 27, 26, 23, 25, 4, 28, 29, 3, 2, 30, 31
    }};
    for (std::size_t i = 0; i < expectedAddressNames.size(); ++i) {
        assert(Candidate::addressPins[i].signal == expectedAddressNames[i]);
        assert(Candidate::addressPins[i].pin == expectedAddressNumbers[i]);
    }

    const std::array<std::string_view, 8> expectedDataNames{{
        "D0", "D1", "D2", "D3", "D4", "D5", "D6", "D7"
    }};
    const std::array<std::uint8_t, 8> expectedDataNumbers{{
        13, 14, 15, 17, 18, 19, 20, 21
    }};
    for (std::size_t i = 0; i < expectedDataNames.size(); ++i) {
        assert(Candidate::dataPins[i].signal == expectedDataNames[i]);
        assert(Candidate::dataPins[i].pin == expectedDataNumbers[i]);
    }

    return 0;
}
