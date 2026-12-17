#pragma once

#include <cstdint>
#include <string_view>

namespace cs1x {

// Cross-model reference only. QY700 uses a related single-Wave-ROM design
// with the same SWP00 and same 32-Mbit Wave ROM part used as CS1x IC20.
// This corroborates the common IC20/SWP00 component family, but its PCB
// address decode and traces must not be copied into the CS1x two-ROM board.
struct Cs1xWave1Qy700Comparison {
    static constexpr std::string_view model = "Yamaha QY700";
    static constexpr std::string_view dmBoardRevision = "XR922B0";
    static constexpr std::string_view swp00Reference = "IC30";
    static constexpr std::string_view swp00Marking = "TC170C120SF-003";
    static constexpr std::string_view waveRomReference = "IC32";
    static constexpr std::string_view waveRomMarking = "MX23C3210MC-12";
    static constexpr std::string_view waveRomYamahaPartNumber = "XR709A00";
    static constexpr std::uint32_t waveRomCapacityBytes = 4u * 1024u * 1024u;
    static constexpr std::uint8_t waveRomChipCount = 1;
    static constexpr std::uint8_t swp00WaveAddressBits = 24;
    static constexpr std::uint8_t swp00WaveDataBits = 8;

    static constexpr bool sameSwp00MarkingAsCs1x = true;
    static constexpr bool sameWaveRomPartAsCs1xIc20 = true;
    static constexpr bool qy700HasCs1xIc21Wave2 = false;
    static constexpr bool qy700SchematicCallsWaveRom8or16 = true;
    static constexpr bool qy700ByteStrapMeasured = false;
    static constexpr bool qy700WaveRomCpuAddressWindowVerified = false;
    static constexpr bool qy700BoardNetsTransferableToCs1x = false;
    static constexpr bool qy700CanAuthenticateCs1xIc20PhysicalDump = false;
    static constexpr bool qy700CanSupplyCs1xIc21Data = false;

    static constexpr std::string_view sourceManual =
        "Yamaha QY700 Service Manual, DM circuit diagram, parts list and SWP00 LSI pins";
    static constexpr std::string_view sourceUrl =
        "https://medias.audiofanzine.com/files/qy700-service-manual-481770.pdf";
    static constexpr std::string_view evidenceNote =
        "Cross-model component corroboration only; no QY700 board net or address map is copied into CS1x.";
};

static_assert(Cs1xWave1Qy700Comparison::waveRomCapacityBytes == 0x400000U);
static_assert(Cs1xWave1Qy700Comparison::waveRomChipCount == 1);
static_assert(Cs1xWave1Qy700Comparison::swp00WaveAddressBits == 24);
static_assert(Cs1xWave1Qy700Comparison::swp00WaveDataBits == 8);
static_assert(Cs1xWave1Qy700Comparison::sameWaveRomPartAsCs1xIc20);
static_assert(!Cs1xWave1Qy700Comparison::qy700HasCs1xIc21Wave2);
static_assert(!Cs1xWave1Qy700Comparison::qy700ByteStrapMeasured);
static_assert(!Cs1xWave1Qy700Comparison::qy700BoardNetsTransferableToCs1x);
static_assert(!Cs1xWave1Qy700Comparison::qy700CanAuthenticateCs1xIc20PhysicalDump);
static_assert(!Cs1xWave1Qy700Comparison::qy700CanSupplyCs1xIc21Data);

} // namespace cs1x
