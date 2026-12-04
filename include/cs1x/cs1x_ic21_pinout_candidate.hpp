#pragma once

#include "cs1x/cs1x_wave_rom_pinout.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace cs1x {

// This is a *related-part candidate*, not a confirmed pinout for the
// CS1x's MSM534021B. The table is transcribed from the 32-pin DIP/SOP
// drawing for OKI MSM534001E (5 V, 512K x 8), a related 4-Mbit ROM whose
// datasheet documents 32-pin EPROM pin compatibility. Do not use this
// candidate to activate a production Wave ROM bus map.
enum class Cs1xRomPinoutEvidence : std::uint8_t {
    ExactTargetPartDatasheet,
    RelatedPartOnly
};

struct Cs1xIc21Msm534021bPinoutCandidate {
    static constexpr std::string_view referenceDesignator = "IC21";
    static constexpr std::string_view targetPartMarking = "MSM534021B";
    static constexpr std::string_view targetYamahaPartNumber = "XS291A00";
    static constexpr std::string_view comparisonPartMarking = "MSM534001E";
    static constexpr std::string_view comparisonSource =
        "OKI MSM534001E datasheet, page 2, 32-pin DIP/SOP drawing";

    // Exact-target organization is supported by the CS1x parts list plus
    // the indexed OKI description for MSM534021B. This does not establish
    // the target package pin numbers or the DM-board net connections.
    static constexpr std::string_view targetOrganizationSource =
        "CS1x Service Manual IC21 parts list; OKI MSM534021B indexed description";
    static constexpr bool exactTargetOrganizationVerified = true;
    static constexpr std::uint32_t targetCapacityBytes = 512u * 1024u;
    static constexpr std::uint8_t targetLogicalAddressBits = 19;
    static constexpr std::uint8_t targetLogicalDataBits = 8;
    static constexpr Cs1xRomPinoutEvidence evidence =
        Cs1xRomPinoutEvidence::RelatedPartOnly;
    static constexpr bool exactTargetPartPinoutVerified = false;
    static constexpr bool boardNetConnectionsVerified = false;
    static constexpr std::uint8_t packagePins = 32;
    static constexpr std::uint8_t addressBits = 19;
    static constexpr std::uint8_t dataBits = 8;
    static constexpr std::uint8_t chipEnablePin = 22;
    static constexpr bool comparisonPartChipEnableActiveLow = true;
    static constexpr std::uint8_t outputEnablePin = 24;
    static constexpr bool comparisonPartOutputEnableActiveLow = true;
    static constexpr std::uint8_t groundPin = 16;
    static constexpr std::uint8_t supplyPin = 32;

    // Full comparison-part pin table, numbered in physical package order.
    inline static constexpr std::array<Cs1xRomPin, 32> packagePinsByNumber{{
        {"NC", 1}, {"A16", 2}, {"A15", 3}, {"A12", 4},
        {"A7", 5}, {"A6", 6}, {"A5", 7}, {"A4", 8},
        {"A3", 9}, {"A2", 10}, {"A1", 11}, {"A0", 12},
        {"D0", 13}, {"D1", 14}, {"D2", 15}, {"VSS", 16},
        {"D3", 17}, {"D4", 18}, {"D5", 19}, {"D6", 20},
        {"D7", 21}, {"CE", 22}, {"A10", 23}, {"OE", 24},
        {"A11", 25}, {"A9", 26}, {"A8", 27}, {"A13", 28},
        {"A14", 29}, {"A17", 30}, {"A18", 31}, {"VCC", 32}
    }};

    inline static constexpr std::array<Cs1xRomPin, 19> addressPins{{
        {"A0", 12}, {"A1", 11}, {"A2", 10}, {"A3", 9},
        {"A4", 8}, {"A5", 7}, {"A6", 6}, {"A7", 5},
        {"A8", 27}, {"A9", 26}, {"A10", 23}, {"A11", 25},
        {"A12", 4}, {"A13", 28}, {"A14", 29}, {"A15", 3},
        {"A16", 2}, {"A17", 30}, {"A18", 31}
    }};

    inline static constexpr std::array<Cs1xRomPin, 8> dataPins{{
        {"D0", 13}, {"D1", 14}, {"D2", 15}, {"D3", 17},
        {"D4", 18}, {"D5", 19}, {"D6", 20}, {"D7", 21}
    }};
};

constexpr bool cs1xIc21CandidatePinsAreUnique() noexcept {
    const auto& pins =
        Cs1xIc21Msm534021bPinoutCandidate::packagePinsByNumber;
    for (std::size_t i = 0; i < pins.size(); ++i) {
        if (pins[i].pin != i + 1) return false;
        for (std::size_t j = i + 1; j < pins.size(); ++j) {
            if (pins[i].pin == pins[j].pin) return false;
        }
    }
    return true;
}

static_assert(Cs1xIc21Msm534021bPinoutCandidate::addressPins.size() == 19);
static_assert(Cs1xIc21Msm534021bPinoutCandidate::dataPins.size() == 8);
static_assert(cs1xIc21CandidatePinsAreUnique(),
              "IC21 related-part pin table must cover pins 1..32 exactly once");

} // namespace cs1x
