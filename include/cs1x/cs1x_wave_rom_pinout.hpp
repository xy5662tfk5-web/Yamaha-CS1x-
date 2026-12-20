#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace cs1x {

struct Cs1xRomPin {
    std::string_view signal{};
    std::uint8_t pin{};
};

// Exact 44-pin SOP pin assignment for the MXIC MX23C3210MC-12 used at IC20.
// This is the component datasheet pinout only; board net-to-pin connections
// and the actual BYTE strap on the CS1x DM board remain to be traced.
struct Cs1xMx23c3210Ic20Pinout {
    static constexpr std::string_view referenceDesignator = "IC20";
    static constexpr std::string_view partMarking = "MX23C3210MC-12";
    static constexpr std::uint8_t packagePins = 44;
    static constexpr bool exactComponentPinoutVerified = true;
    static constexpr bool boardNetConnectionsVerified = false;
    static constexpr bool byteModeBoardStrapVerified = false;
    static constexpr std::uint32_t capacityBytes = 4u * 1024u * 1024u;
    static constexpr std::uint8_t cePin = 12;
    static constexpr bool ceActiveLow = true;
    static constexpr std::uint8_t vssPin1 = 13;
    static constexpr std::uint8_t oePin = 14;
    static constexpr bool oeActiveLow = true;
    static constexpr std::uint8_t vccPin = 23;
    static constexpr std::uint8_t vssPin2 = 32;
    static constexpr std::uint8_t byteModeSelectPin = 33;
    static constexpr bool byteModeSelectLowEnablesByteMode = true;
    static constexpr std::uint8_t byteModeDataBits = 8;
    static constexpr std::uint8_t byteModeAddressBits = 22; // A-1 plus A0..A20
    static constexpr std::string_view byteModeAddressLsbSignal = "A-1";

    // Cross-device constraint from the CS1x SWP00 LSI pin table:
    // SWP00 has only MD0..MD7 as waveform-memory data inputs. IC20 byte mode
    // directly exposes D0..D7 and tri-states D8..D14, with pin 31 becoming A-1.
    // Word mode exposes D0..D15, so its use would require a documented
    // 16-to-8 lane selection/multiplexing path before SWP00 MD0..MD7.
    static constexpr std::uint8_t swp00WaveMemoryDataBits = 8;
    static constexpr std::uint8_t wordModeDataBits = 16;
    static constexpr bool byteModeWidthMatchesSwp00 = true;
    // Word mode exposes two byte lanes, but SWP00 accepts only one byte.
    // The board must identify which lane is routed/selected for each read.
    static constexpr bool wordModeNeedsByteLaneResolution = true;
    static constexpr bool wordModeByteLanePathIdentified = false;

    // Address inputs in logical significance order: A-1 is the LSB, then A0..A20.
    inline static constexpr std::array<Cs1xRomPin, 22> addressPins{{
        {"A-1", 31},
        {"A0", 11}, {"A1", 10}, {"A2", 9}, {"A3", 8}, {"A4", 7},
        {"A5", 6}, {"A6", 5}, {"A7", 4}, {"A8", 42}, {"A9", 41},
        {"A10", 40}, {"A11", 39}, {"A12", 38}, {"A13", 37},
        {"A14", 36}, {"A15", 35}, {"A16", 34}, {"A17", 3},
        {"A18", 2}, {"A19", 43}, {"A20", 44}
    }};

    // Byte mode exposes D0..D7; D8..D15 are high impedance.
    inline static constexpr std::array<Cs1xRomPin, 8> dataPins{{
        {"D0", 15}, {"D1", 17}, {"D2", 19}, {"D3", 21},
        {"D4", 24}, {"D5", 27}, {"D6", 29}, {"D7", 30}
    }};
};

} // namespace cs1x
