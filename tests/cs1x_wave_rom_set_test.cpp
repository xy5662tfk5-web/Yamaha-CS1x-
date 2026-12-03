#include "cs1x/cs1x_wave_rom_set.hpp"
#include "cs1x/cs1x_board_decoder.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
std::vector<std::uint8_t> filled(std::size_t bytes, std::uint8_t value) {
    return std::vector<std::uint8_t>(bytes, value);
}
}

int main() {
    using cs1x::Cs1xWaveRomSet;
    using cs1x::RomImage;
    using cs1x::WaveRomChip;

    static_assert(Cs1xWaveRomSet::waveRom1Bytes == 4u * 1024u * 1024u);
    static_assert(Cs1xWaveRomSet::waveRom2Bytes == 512u * 1024u);
    static_assert(Cs1xWaveRomSet::swp00WaveAddressBits == 24);
    static_assert(Cs1xWaveRomSet::swp00WaveDataBits == 8);
    static_assert(Cs1xWaveRomSet::swp00WaveAddressSpaceBytes == 0x1000000);

    // CRC32 is the standard reflected IEEE polynomial used by zlib and the
    // Python ROM audit utility, so runtime.ini fingerprints match cross-tool.
    const std::vector<std::uint8_t> crcKnownVector{
        '1', '2', '3', '4', '5', '6', '7', '8', '9'
    };
    assert(RomImage::fromBytes(crcKnownVector).crc32() == 0xcbf43926u);

    const auto& spec1 = Cs1xWaveRomSet::spec(WaveRomChip::WaveRom1_32Mbit);
    const auto& spec2 = Cs1xWaveRomSet::spec(WaveRomChip::WaveRom2_4Mbit);
    assert(spec1.capacityBits == 32u * 1024u * 1024u);
    assert(spec1.boardReferenceDesignator == "IC20");
    assert(spec1.capacityBytes == 0x400000);
    assert(spec1.partMarking == "MX23C3210MC-12");
    assert(spec1.yamahaPartNumber == "XR709A00");
    assert(spec2.capacityBits == 4u * 1024u * 1024u);
    assert(spec2.boardReferenceDesignator == "IC22");
    assert(spec2.capacityBytes == 0x080000);
    assert(spec2.partMarking == "MSM534021B");
    assert(spec2.yamahaPartNumber == "XS291A00");

    const auto* ic9 = cs1x::findCs1xBoardDecoder("IC9");
    assert(ic9 != nullptr);
    assert(ic9->partMarking == "TC74HC139AF-TP1");
    assert(ic9->yamahaPartNumber == "XE462A00");
    assert(ic9->kind == cs1x::Cs1xDecoderKind::Dual2To4);
    assert(ic9->sections == 2 && ic9->selectInputsPerSection == 2 &&
           ic9->outputsPerSection == 4);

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

    Cs1xWaveRomSet set;
    assert(!set.hasWaveRom1() && !set.hasWaveRom2() && !set.complete());

    // Synthetic test bytes exercise independent physical address spaces only.
    // They are not Yamaha waveform samples and do not imply a ROM bus mapping.
    auto wave1 = filled(Cs1xWaveRomSet::waveRom1Bytes, 0x31);
    auto wave2 = filled(Cs1xWaveRomSet::waveRom2Bytes, 0xa7);
    wave1.front() = 0x10;
    wave1.back() = 0x1f;
    wave2.front() = 0x20;
    wave2.back() = 0x2f;

    set.setWaveRom1(RomImage::fromBytes(std::move(wave1)));
    assert(set.hasWaveRom1() && !set.hasWaveRom2() && !set.complete());

    std::uint8_t value = 0;
    assert(set.readByte(WaveRomChip::WaveRom1_32Mbit, 0, value) && value == 0x10);
    assert(set.readByte(WaveRomChip::WaveRom1_32Mbit, 0x3fffff, value) && value == 0x1f);
    assert(!set.readByte(WaveRomChip::WaveRom1_32Mbit, 0x400000, value));
    assert(!set.readByte(WaveRomChip::WaveRom2_4Mbit, 0, value));

    // A size mismatch is rejected and cannot replace the previously loaded ROM.
    bool rejected = false;
    std::string rejectionMessage;
    try {
        set.setWaveRom1(RomImage::fromBytes(filled(1024, 0xee)));
    } catch (const std::invalid_argument& error) {
        rejected = true;
        rejectionMessage = error.what();
    }
    assert(rejected);
    assert(rejectionMessage.find("IC20") != std::string::npos);
    assert(set.readByte(WaveRomChip::WaveRom1_32Mbit, 0, value) && value == 0x10);

    set.setWaveRom2(RomImage::fromBytes(std::move(wave2)));
    assert(set.hasWaveRom1() && set.hasWaveRom2() && set.complete());
    assert(set.readByte(WaveRomChip::WaveRom2_4Mbit, 0, value) && value == 0x20);
    assert(set.readByte(WaveRomChip::WaveRom2_4Mbit, 0x07ffff, value) && value == 0x2f);
    assert(!set.readByte(WaveRomChip::WaveRom2_4Mbit, 0x080000, value));

    const auto audit = set.auditAll();
    assert(audit[0].loaded && audit[0].actualBytes == 0x400000 && audit[0].crc32 != 0);
    assert(audit[0].spec.boardReferenceDesignator == "IC20");
    assert(audit[1].loaded && audit[1].actualBytes == 0x080000 && audit[1].crc32 != 0);
    assert(audit[1].spec.boardReferenceDesignator == "IC22");
    assert(audit[0].spec.partMarking == "MX23C3210MC-12");
    assert(audit[0].spec.yamahaPartNumber == "XR709A00");
    assert(audit[1].spec.partMarking == "MSM534021B");
    assert(audit[1].spec.yamahaPartNumber == "XS291A00");

    set.clear();
    assert(!set.complete());
    assert(!set.readByte(WaveRomChip::WaveRom1_32Mbit, 0, value));
    assert(!set.readByte(WaveRomChip::WaveRom2_4Mbit, 0, value));

    std::cout << "CS1x physical Wave ROM inventory tests passed.\n";
    return 0;
}
