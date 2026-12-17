#include "cs1x/cs1x_wave_rom_pinout.hpp"
#include "cs1x/cs1x_wave_rom_set.hpp"

#include <array>
#include <cstddef>
#include <cassert>
#include <cstdint>
#include <string_view>

int main() {
    using Pinout = cs1x::Cs1xMx23c3210Ic20Pinout;
    static_assert(Pinout::packagePins == 44);
    static_assert(Pinout::capacityBytes == 0x400000);
    static_assert(Pinout::byteModeDataBits == 8);
    static_assert(Pinout::byteModeAddressBits == 22);
    static_assert(Pinout::byteModeAddressLsbSignal == "A-1");
    assert(Pinout::byteModeAddressBits ==
           cs1x::Cs1xWaveRomSet::spec(cs1x::WaveRomChip::WaveRom1_32Mbit)
               .addressBitsIn8BitOrganization);
    static_assert(Pinout::byteModeSelectLowEnablesByteMode);
    static_assert(Pinout::swp00WaveMemoryDataBits == 8);
    static_assert(Pinout::wordModeDataBits == 16);
    static_assert(Pinout::byteModeWidthMatchesSwp00);
    static_assert(Pinout::wordModeNeedsLaneReduction);
    static_assert(!Pinout::wordModeLaneReductionCircuitIdentified);
    static_assert(!Pinout::byteModeBoardStrapVerified);
    static_assert(Pinout::exactComponentPinoutVerified);
    static_assert(!Pinout::boardNetConnectionsVerified);
    static_assert(!Pinout::byteModeBoardStrapVerified);

    assert(Pinout::referenceDesignator == "IC20");
    assert(Pinout::partMarking == "MX23C3210MC-12");
    assert(Pinout::cePin == 12);
    static_assert(Pinout::ceActiveLow);
    assert(Pinout::vssPin1 == 13);
    assert(Pinout::oePin == 14);
    static_assert(Pinout::oeActiveLow);
    assert(Pinout::vccPin == 23);
    assert(Pinout::vssPin2 == 32);
    assert(Pinout::byteModeSelectPin == 33);

    const std::array<std::string_view, 22> expectedAddressSignals{{
        "A-1", "A0", "A1", "A2", "A3", "A4", "A5", "A6", "A7",
        "A8", "A9", "A10", "A11", "A12", "A13", "A14", "A15",
        "A16", "A17", "A18", "A19", "A20"
    }};
    for (std::size_t i = 0; i < expectedAddressSignals.size(); ++i)
        assert(Pinout::addressPins[i].signal == expectedAddressSignals[i]);

    const std::array<std::uint8_t, 22> expectedAddressPinNumbers{{
        31, 11, 10, 9, 8, 7, 6, 5, 4, 42, 41, 40, 39, 38, 37, 36,
        35, 34, 3, 2, 43, 44
    }};
    for (std::size_t i = 0; i < expectedAddressPinNumbers.size(); ++i)
        assert(Pinout::addressPins[i].pin == expectedAddressPinNumbers[i]);

    const std::array<std::string_view, 8> expectedDataSignals{{
        "D0", "D1", "D2", "D3", "D4", "D5", "D6", "D7"
    }};
    const std::array<std::uint8_t, 8> expectedDataPinNumbers{{
        15, 17, 19, 21, 24, 27, 29, 30
    }};
    for (std::size_t i = 0; i < expectedDataSignals.size(); ++i) {
        assert(Pinout::dataPins[i].signal == expectedDataSignals[i]);
        assert(Pinout::dataPins[i].pin == expectedDataPinNumbers[i]);
    }

    return 0;
}
