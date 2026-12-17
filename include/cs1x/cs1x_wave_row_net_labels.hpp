#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace cs1x {

// Local net labels transcribed from the CS1x DM circuit diagram, printed
// page 62 / PDF page 52, WAVE ROW area. These are schematic labels only;
// they are intentionally NOT equated to SWP00 MA/MD pins or ROM package
// pins until the wire paths are legibly traced or measured on the board.
struct Cs1xWaveRowSchematicLabels {
    static constexpr std::string_view source =
        "CS1x Service Manual, DM Circuit Diagram 1/2, printed p.62";
    static constexpr std::string_view sourceUrl =
        "https://analogpolyphonic.com/public/files/yamaha-cs1x-service-manual.pdf#page=52";
    static constexpr bool labelsTranscribedFromCs1xSchematic = true;
    static constexpr bool pcbRevisionMatched = false;
    static constexpr bool swp00AddressEndpointsVerified = false;
    static constexpr bool swp00DataEndpointsVerified = false;
    static constexpr bool ic20AddressEndpointsVerified = false;
    static constexpr bool ic20DataLaneSelectionVerified = false;
    static constexpr bool ic21AddressEndpointsVerified = false;
    static constexpr bool ic21DataEndpointsVerified = false;
    static constexpr bool ic20CeOeNetsVerified = false;
    static constexpr bool ic21CeOeNetsVerified = false;
    static constexpr bool ic22InputOutputNetsVerified = false;
    static constexpr bool decoderOutputAssignmentsVerified = false;

    // These names are visibly grouped under WAVE ROW in the schematic.
    // The count mismatch with SWP00's 24 MA / 8 MD terminals is a trace
    // constraint; it is not evidence of a particular mux or bank equation.
    inline static constexpr std::array<std::string_view, 23> addressLabels{{
        "WA0", "WA1", "WA2", "WA3", "WA4", "WA5", "WA6", "WA7",
        "WA8", "WA9", "WA10", "WA11", "WA12", "WA13", "WA14",
        "WA15", "WA16", "WA17", "WA18", "WA19", "WA20", "WA21",
        "WA22"
    }};

    inline static constexpr std::array<std::string_view, 16> dataLabels{{
        "WD0", "WD1", "WD2", "WD3", "WD4", "WD5", "WD6", "WD7",
        "WD8", "WD9", "WD10", "WD11", "WD12", "WD13", "WD14",
        "WD15"
    }};
};

constexpr bool cs1xWaveRowLabelsAreUnique() noexcept {
    const auto& addresses = Cs1xWaveRowSchematicLabels::addressLabels;
    const auto& data = Cs1xWaveRowSchematicLabels::dataLabels;
    for (std::size_t i = 0; i < addresses.size(); ++i) {
        for (std::size_t j = i + 1; j < addresses.size(); ++j)
            if (addresses[i] == addresses[j]) return false;
    }
    for (std::size_t i = 0; i < data.size(); ++i) {
        for (std::size_t j = i + 1; j < data.size(); ++j)
            if (data[i] == data[j]) return false;
    }
    return true;
}

static_assert(Cs1xWaveRowSchematicLabels::addressLabels.size() == 23);
static_assert(Cs1xWaveRowSchematicLabels::dataLabels.size() == 16);
static_assert(Cs1xWaveRowSchematicLabels::labelsTranscribedFromCs1xSchematic);
static_assert(!Cs1xWaveRowSchematicLabels::swp00AddressEndpointsVerified);
static_assert(!Cs1xWaveRowSchematicLabels::swp00DataEndpointsVerified);
static_assert(!Cs1xWaveRowSchematicLabels::ic20DataLaneSelectionVerified);
static_assert(!Cs1xWaveRowSchematicLabels::ic22InputOutputNetsVerified);
static_assert(!Cs1xWaveRowSchematicLabels::decoderOutputAssignmentsVerified);
static_assert(cs1xWaveRowLabelsAreUnique(),
              "CS1x WAVE ROW schematic net labels must be unique");

} // namespace cs1x
