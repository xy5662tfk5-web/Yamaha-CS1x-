#pragma once

#include "cs1x/cs1x_wave_rom_pinout.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace cs1x {

// The CS1x DM circuit sheet itself shows IC21 as a 32-terminal ROM symbol
// and prints its signal names beside the numbered terminals. That gives an
// exact CS1x schematic-terminal map, but not a verified physical package
// outline or PCB net trace. The separate MSM534001E table below remains a
// related-device comparison only and must not be used as the evidence source
// for the CS1x pin map.
enum class Cs1xRomPinoutEvidence : std::uint8_t {
    ExactTargetPartDatasheet,
    ExactTargetSchematic,
    RelatedPartOnly
};

struct Cs1xIc21Msm534021bPinoutCandidate {
    static constexpr std::string_view referenceDesignator = "IC21";
    static constexpr std::string_view targetPartMarking = "MSM534021B";
    static constexpr std::string_view targetYamahaPartNumber = "XS291A00";
    static constexpr std::string_view comparisonPartMarking = "MSM534001E";
    static constexpr std::string_view comparisonSource =
        "OKI MSM534001E datasheet, page 2, 32-pin DIP/SOP drawing";
    static constexpr std::string_view historicalRelatedPartMarking =
        "MSM534001A";
    static constexpr std::string_view historicalRelatedPartSource =
        "OKI 1990/1991 Memory Data Book, printed page 463";

    // Exact-target organization is supported by the CS1x parts list plus
    // the indexed OKI description for MSM534021B. This does not establish
    // the target package pin numbers or the DM-board net connections.
    static constexpr std::string_view targetOrganizationSource =
        "CS1x Service Manual IC21 parts list; OKI MSM534021B indexed description";
    static constexpr std::string_view targetElectricalSource =
        "Exact-marking OKI MSM534021B indexed datasheet excerpt";
    static constexpr bool exactTargetOrganizationVerified = true;
    static constexpr std::uint32_t targetCapacityBytes = 512u * 1024u;
    static constexpr std::uint8_t targetLogicalAddressBits = 19;
    static constexpr std::uint8_t targetLogicalDataBits = 8;
    static constexpr std::uint16_t targetSupplyMillivolts = 5000;
    static constexpr bool targetTtlCompatible = true;
    static constexpr bool targetAsynchronousIo = true;
    static constexpr bool exactCs1xSchematicPinAssignmentsVerified = true;
    static constexpr std::uint8_t schematicTerminalCount = 32;
    static constexpr bool exactTargetPartDatasheetPinoutVerified = false;
    static constexpr bool targetPackagePinsVerified = false;
    // Zero is an explicit unknown sentinel: the schematic shows 32 numbered
    // terminals, but the fitted physical package outline/lead geometry has
    // not been confirmed from a board photograph or exact-target datasheet.
    static constexpr std::uint8_t targetPackagePinCount = 0;
    static constexpr Cs1xRomPinoutEvidence evidence =
        Cs1xRomPinoutEvidence::ExactTargetSchematic;
    static constexpr bool exactTargetPartPinoutVerified = false;
    static constexpr bool boardNetConnectionsVerified = false;
    static constexpr std::uint8_t comparisonPackagePins = 32;
    static constexpr std::uint8_t comparisonAddressBits = 19;
    static constexpr std::uint8_t comparisonDataBits = 8;
    static constexpr std::uint8_t comparisonChipEnablePin = 22;
    static constexpr bool comparisonChipEnableActiveLow = true;
    static constexpr std::uint8_t comparisonOutputEnablePin = 24;
    static constexpr bool comparisonOutputEnableActiveLow = true;
    static constexpr std::uint8_t comparisonGroundPin = 16;
    static constexpr std::uint8_t comparisonSupplyPin = 32;

    // Directly transcribed from the IC21 symbol on CS1x Service Manual,
    // DM Circuit Diagram 1/2 (printed p.62 / PDF p.52). These are exact
    // schematic terminal assignments for the CS1x design. They do not
    // prove the fitted package outline or the PCB net beyond each terminal.
    inline static constexpr std::array<Cs1xRomPin, 32> cs1xSchematicPinsByNumber{{
        {"NC", 1}, {"A16", 2}, {"A15", 3}, {"A12", 4},
        {"A7", 5}, {"A6", 6}, {"A5", 7}, {"A4", 8},
        {"A3", 9}, {"A2", 10}, {"A1", 11}, {"A0", 12},
        {"D0", 13}, {"D1", 14}, {"D2", 15}, {"VSS", 16},
        {"D3", 17}, {"D4", 18}, {"D5", 19}, {"D6", 20},
        {"D7", 21}, {"CE", 22}, {"A10", 23}, {"OE", 24},
        {"A11", 25}, {"A9", 26}, {"A8", 27}, {"A13", 28},
        {"A14", 29}, {"A17", 30}, {"A18", 31}, {"VCC", 32}
    }};

    inline static constexpr std::array<Cs1xRomPin, 19> cs1xSchematicAddressPins{{
        {"A0", 12}, {"A1", 11}, {"A2", 10}, {"A3", 9},
        {"A4", 8}, {"A5", 7}, {"A6", 6}, {"A7", 5},
        {"A8", 27}, {"A9", 26}, {"A10", 23}, {"A11", 25},
        {"A12", 4}, {"A13", 28}, {"A14", 29}, {"A15", 3},
        {"A16", 2}, {"A17", 30}, {"A18", 31}
    }};

    inline static constexpr std::array<Cs1xRomPin, 8> cs1xSchematicDataPins{{
        {"D0", 13}, {"D1", 14}, {"D2", 15}, {"D3", 17},
        {"D4", 18}, {"D5", 19}, {"D6", 20}, {"D7", 21}
    }};

    // Full MSM534001E comparison-part pin table in physical package order.
    inline static constexpr std::array<Cs1xRomPin, 32> comparisonPackagePinsByNumber{{
        {"NC", 1}, {"A16", 2}, {"A15", 3}, {"A12", 4},
        {"A7", 5}, {"A6", 6}, {"A5", 7}, {"A4", 8},
        {"A3", 9}, {"A2", 10}, {"A1", 11}, {"A0", 12},
        {"D0", 13}, {"D1", 14}, {"D2", 15}, {"VSS", 16},
        {"D3", 17}, {"D4", 18}, {"D5", 19}, {"D6", 20},
        {"D7", 21}, {"CE", 22}, {"A10", 23}, {"OE", 24},
        {"A11", 25}, {"A9", 26}, {"A8", 27}, {"A13", 28},
        {"A14", 29}, {"A17", 30}, {"A18", 31}, {"VCC", 32}
    }};

    inline static constexpr std::array<Cs1xRomPin, 19> comparisonAddressPins{{
        {"A0", 12}, {"A1", 11}, {"A2", 10}, {"A3", 9},
        {"A4", 8}, {"A5", 7}, {"A6", 6}, {"A7", 5},
        {"A8", 27}, {"A9", 26}, {"A10", 23}, {"A11", 25},
        {"A12", 4}, {"A13", 28}, {"A14", 29}, {"A15", 3},
        {"A16", 2}, {"A17", 30}, {"A18", 31}
    }};

    inline static constexpr std::array<Cs1xRomPin, 8> comparisonDataPins{{
        {"D0", 13}, {"D1", 14}, {"D2", 15}, {"D3", 17},
        {"D4", 18}, {"D5", 19}, {"D6", 20}, {"D7", 21}
    }};
};

constexpr bool cs1xIc21CandidatePinsAreUnique() noexcept {
    const auto& pins =
        Cs1xIc21Msm534021bPinoutCandidate::comparisonPackagePinsByNumber;
    for (std::size_t i = 0; i < pins.size(); ++i) {
        if (pins[i].pin != i + 1) return false;
        for (std::size_t j = i + 1; j < pins.size(); ++j) {
            if (pins[i].pin == pins[j].pin) return false;
        }
    }
    return true;
}

constexpr bool cs1xIc21SchematicPinsAreUnique() noexcept {
    const auto& pins =
        Cs1xIc21Msm534021bPinoutCandidate::cs1xSchematicPinsByNumber;
    for (std::size_t i = 0; i < pins.size(); ++i) {
        if (pins[i].pin != i + 1) return false;
        for (std::size_t j = i + 1; j < pins.size(); ++j) {
            if (pins[i].pin == pins[j].pin) return false;
        }
    }
    return true;
}

static_assert(Cs1xIc21Msm534021bPinoutCandidate::comparisonAddressPins.size() == 19);
static_assert(Cs1xIc21Msm534021bPinoutCandidate::comparisonDataPins.size() == 8);
static_assert(Cs1xIc21Msm534021bPinoutCandidate::exactCs1xSchematicPinAssignmentsVerified);
static_assert(Cs1xIc21Msm534021bPinoutCandidate::schematicTerminalCount == 32);
static_assert(!Cs1xIc21Msm534021bPinoutCandidate::exactTargetPartDatasheetPinoutVerified);
static_assert(!Cs1xIc21Msm534021bPinoutCandidate::targetPackagePinsVerified);
static_assert(Cs1xIc21Msm534021bPinoutCandidate::targetPackagePinCount == 0);
static_assert(cs1xIc21SchematicPinsAreUnique(),
              "IC21 CS1x schematic pin table must cover terminals 1..32 exactly once");
static_assert(cs1xIc21CandidatePinsAreUnique(),
              "IC21 related-part pin table must cover pins 1..32 exactly once");

} // namespace cs1x
