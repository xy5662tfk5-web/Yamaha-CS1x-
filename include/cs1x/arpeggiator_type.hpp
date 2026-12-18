#pragma once

#include <cstdint>
#include <string_view>

namespace cs1x {

enum class Cs1xArpeggiatorPatternFamily : std::uint8_t {
    Ascending,
    Descending,
    AscendingDescendingA,
    AscendingDescendingB,
    Random,
    SpecialSequence
};

struct Cs1xArpeggiatorTypeInfo {
    std::uint8_t selectorValue{};
    std::uint8_t dataListNumber{}; // The printed Data List rows are 1-based.
    std::string_view name{};
    Cs1xArpeggiatorPatternFamily family{Cs1xArpeggiatorPatternFamily::SpecialSequence};
    std::uint8_t octaveRange{}; // 0 for the phrase-based/special patterns.
};

// Returns metadata for the 30 named Type List entries. The native selector is
// zero-based: selector 0 maps to printed row 1. Values 30 and 31 are accepted
// by the documented 5-bit field but have no named Type List entry.
const Cs1xArpeggiatorTypeInfo* findCs1xArpeggiatorTypeInfo(
    std::uint8_t selectorValue) noexcept;

// The MIDI parameter table exposes a 5-bit selector (0..31). This range check
// is separate from catalog lookup so unknown in-range codes remain preserved.
bool isCs1xArpeggiatorSelectorInRange(std::uint8_t selectorValue) noexcept;

} // namespace cs1x
