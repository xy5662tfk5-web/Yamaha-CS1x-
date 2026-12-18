#include "cs1x/arpeggiator_type.hpp"

#include <array>
#include <cstddef>

namespace cs1x {
namespace {

constexpr std::array<Cs1xArpeggiatorTypeInfo, 30> kTypes{{
    {0,  1, "UpOct1",       Cs1xArpeggiatorPatternFamily::Ascending,             1},
    {1,  2, "UpOct2",       Cs1xArpeggiatorPatternFamily::Ascending,             2},
    {2,  3, "UpOct4",       Cs1xArpeggiatorPatternFamily::Ascending,             4},
    {3,  4, "DwOct1",       Cs1xArpeggiatorPatternFamily::Descending,            1},
    {4,  5, "DwOct2",       Cs1xArpeggiatorPatternFamily::Descending,            2},
    {5,  6, "DwOct4",       Cs1xArpeggiatorPatternFamily::Descending,            4},
    {6,  7, "UpDwAOct1",    Cs1xArpeggiatorPatternFamily::AscendingDescendingA,  1},
    {7,  8, "UpDwAOct2",    Cs1xArpeggiatorPatternFamily::AscendingDescendingA,  2},
    {8,  9, "UpDwAOct4",    Cs1xArpeggiatorPatternFamily::AscendingDescendingA,  4},
    {9, 10, "UpDwBOct1",    Cs1xArpeggiatorPatternFamily::AscendingDescendingB,  1},
    {10,11, "UpDwBOct2",    Cs1xArpeggiatorPatternFamily::AscendingDescendingB,  2},
    {11,12, "UpDwBOct4",    Cs1xArpeggiatorPatternFamily::AscendingDescendingB,  4},
    {12,13, "RandmOct1",    Cs1xArpeggiatorPatternFamily::Random,                 1},
    {13,14, "RandmOct2",    Cs1xArpeggiatorPatternFamily::Random,                 2},
    {14,15, "RandmOct4",    Cs1xArpeggiatorPatternFamily::Random,                 4},
    {15,16, "Techno-A",     Cs1xArpeggiatorPatternFamily::SpecialSequence,        0},
    {16,17, "Techno-B",     Cs1xArpeggiatorPatternFamily::SpecialSequence,        0},
    {17,18, "Techno-C",     Cs1xArpeggiatorPatternFamily::SpecialSequence,        0},
    {18,19, "Techno-D",     Cs1xArpeggiatorPatternFamily::SpecialSequence,        0},
    {19,20, "DAHouse",      Cs1xArpeggiatorPatternFamily::SpecialSequence,        0},
    {20,21, "SyncopaA",     Cs1xArpeggiatorPatternFamily::SpecialSequence,        0},
    {21,22, "SyncopaB",     Cs1xArpeggiatorPatternFamily::SpecialSequence,        0},
    {22,23, "Echo&Pan",     Cs1xArpeggiatorPatternFamily::SpecialSequence,        0},
    {23,24, "TekkEcho",     Cs1xArpeggiatorPatternFamily::SpecialSequence,        0},
    {24,25, "SweepLine",    Cs1xArpeggiatorPatternFamily::SpecialSequence,        0},
    {25,26, "PulseLine",    Cs1xArpeggiatorPatternFamily::SpecialSequence,        0},
    {26,27, "BassLineA",    Cs1xArpeggiatorPatternFamily::SpecialSequence,        0},
    {27,28, "BassLineB",    Cs1xArpeggiatorPatternFamily::SpecialSequence,        0},
    {28,29, "BassLineC",    Cs1xArpeggiatorPatternFamily::SpecialSequence,        0},
    {29,30, "BassLineD",    Cs1xArpeggiatorPatternFamily::SpecialSequence,        0}
}};

} // namespace

const Cs1xArpeggiatorTypeInfo* findCs1xArpeggiatorTypeInfo(
    std::uint8_t selectorValue) noexcept {
    if (selectorValue >= kTypes.size())
        return nullptr;
    return &kTypes[selectorValue];
}

bool isCs1xArpeggiatorSelectorInRange(std::uint8_t selectorValue) noexcept {
    return selectorValue <= 0x1f;
}

} // namespace cs1x
