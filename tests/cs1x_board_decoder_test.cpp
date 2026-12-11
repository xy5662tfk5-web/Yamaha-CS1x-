#include "cs1x/cs1x_board_decoder.hpp"

#include <array>
#include <cassert>
#include <cstdint>

int main() {
    const auto* ic9 = cs1x::findCs1xBoardDecoder("IC9");
    assert(ic9 != nullptr);
    assert(ic9->partMarking == "TC74HC139AF-TP1");
    assert(ic9->yamahaPartNumber == "XE462A00");
    assert(ic9->kind == cs1x::Cs1xDecoderKind::Dual2To4);
    assert(ic9->sections == 2 && ic9->selectInputsPerSection == 2 &&
           ic9->outputsPerSection == 4);
    assert(!ic9->boardNetAssignmentsVerified);

    assert(cs1x::kCs1xIc9PowerPins.vccPin == 16);
    assert(cs1x::kCs1xIc9PowerPins.groundPin == 8);

    const auto& ic9Section1 = cs1x::kCs1xIc9SectionPins[0];
    assert(ic9Section1.activeLowEnablePin == 1);
    assert(ic9Section1.selectAPin == 2 && ic9Section1.selectBPin == 3);
    assert((ic9Section1.activeLowOutputPins ==
            std::array<std::uint8_t, 4>{{4, 5, 6, 7}}));

    const auto& ic9Section2 = cs1x::kCs1xIc9SectionPins[1];
    assert(ic9Section2.activeLowEnablePin == 15);
    assert(ic9Section2.selectAPin == 14 && ic9Section2.selectBPin == 13);
    assert((ic9Section2.activeLowOutputPins ==
            std::array<std::uint8_t, 4>{{12, 11, 10, 9}}));

    const auto* ic12 = cs1x::findCs1xBoardDecoder("IC12");
    assert(ic12 != nullptr);
    assert(ic12->partMarking == "SN74HC138NSR");
    assert(ic12->yamahaPartNumber == "XD835A00");
    assert(ic12->kind == cs1x::Cs1xDecoderKind::ThreeTo8);
    assert(ic12->sections == 1 && ic12->selectInputsPerSection == 3 &&
           ic12->outputsPerSection == 8);
    assert(!ic12->boardNetAssignmentsVerified);

    assert(cs1x::kCs1xIc12PowerPins.vccPin == 16);
    assert(cs1x::kCs1xIc12PowerPins.groundPin == 8);
    assert(cs1x::kCs1xIc12Pins.selectAPin == 1);
    assert(cs1x::kCs1xIc12Pins.selectBPin == 2);
    assert(cs1x::kCs1xIc12Pins.selectCPin == 3);
    assert(cs1x::kCs1xIc12Pins.activeLowEnable1Pin == 4);
    assert(cs1x::kCs1xIc12Pins.activeLowEnable2Pin == 5);
    assert(cs1x::kCs1xIc12Pins.activeHighEnablePin == 6);
    assert((cs1x::kCs1xIc12Pins.activeLowOutputPins ==
            std::array<std::uint8_t, 8>{{15, 14, 13, 12, 11, 10, 9, 7}}));

    assert(cs1x::findCs1xBoardDecoder("IC10") == nullptr);

    static_assert(cs1x::tc74hc139HighOutputMask(true, false, false) == 0x0f);
    static_assert(cs1x::tc74hc139HighOutputMask(false, false, false) == 0x0e);
    static_assert(cs1x::tc74hc139HighOutputMask(false, true,  false) == 0x0d);
    static_assert(cs1x::tc74hc139HighOutputMask(false, false, true ) == 0x0b);
    static_assert(cs1x::tc74hc139HighOutputMask(false, true,  true ) == 0x07);

    static_assert(cs1x::sn74hc138HighOutputMask(false, true, true, false, false, false) == 0xff);
    static_assert(cs1x::sn74hc138HighOutputMask(true, false, true, false, false, false) == 0xff);
    static_assert(cs1x::sn74hc138HighOutputMask(true, true, false, false, false, false) == 0xff);
    static_assert(cs1x::sn74hc138HighOutputMask(true, true, true, false, false, false) == 0xfe);
    static_assert(cs1x::sn74hc138HighOutputMask(true, true, true, true,  false, false) == 0xfd);
    static_assert(cs1x::sn74hc138HighOutputMask(true, true, true, false, true,  false) == 0xfb);
    static_assert(cs1x::sn74hc138HighOutputMask(true, true, true, true,  true,  false) == 0xf7);
    static_assert(cs1x::sn74hc138HighOutputMask(true, true, true, false, false, true ) == 0xef);
    static_assert(cs1x::sn74hc138HighOutputMask(true, true, true, true,  false, true ) == 0xdf);
    static_assert(cs1x::sn74hc138HighOutputMask(true, true, true, false, true,  true ) == 0xbf);
    static_assert(cs1x::sn74hc138HighOutputMask(true, true, true, true,  true,  true ) == 0x7f);

    return 0;
}
