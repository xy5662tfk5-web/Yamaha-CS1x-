#include "cs1x/cs1x_wave_rom_set.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <stdexcept>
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

    const auto& spec1 = Cs1xWaveRomSet::spec(WaveRomChip::WaveRom1_32Mbit);
    const auto& spec2 = Cs1xWaveRomSet::spec(WaveRomChip::WaveRom2_4Mbit);
    assert(spec1.capacityBits == 32u * 1024u * 1024u);
    assert(spec1.capacityBytes == 0x400000);
    assert(spec1.partMarking == "MX23C3210MC-12");
    assert(spec1.yamahaPartNumber == "XR709A00");
    assert(spec2.capacityBits == 4u * 1024u * 1024u);
    assert(spec2.capacityBytes == 0x080000);
    assert(spec2.partMarking == "MSM534021B");
    assert(spec2.yamahaPartNumber == "XS291A00");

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
    try {
        set.setWaveRom1(RomImage::fromBytes(filled(1024, 0xee)));
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    assert(rejected);
    assert(set.readByte(WaveRomChip::WaveRom1_32Mbit, 0, value) && value == 0x10);

    set.setWaveRom2(RomImage::fromBytes(std::move(wave2)));
    assert(set.hasWaveRom1() && set.hasWaveRom2() && set.complete());
    assert(set.readByte(WaveRomChip::WaveRom2_4Mbit, 0, value) && value == 0x20);
    assert(set.readByte(WaveRomChip::WaveRom2_4Mbit, 0x07ffff, value) && value == 0x2f);
    assert(!set.readByte(WaveRomChip::WaveRom2_4Mbit, 0x080000, value));

    const auto audit = set.auditAll();
    assert(audit[0].loaded && audit[0].actualBytes == 0x400000 && audit[0].crc32 != 0);
    assert(audit[1].loaded && audit[1].actualBytes == 0x080000 && audit[1].crc32 != 0);
    assert(audit[0].spec.partMarking == "MX23C3210MC-12");
    assert(audit[0].spec.yamahaPartNumber == "XR709A00");
    assert(audit[1].spec.partMarking == "MSM534021B");
    assert(audit[1].spec.yamahaPartNumber == "XS291A00");
    assert(!audit[0].uniformFillPatternSuspected);
    assert(!audit[1].uniformFillPatternSuspected);
    assert(audit[0].distinctByteValues == 3);
    assert(audit[1].distinctByteValues == 3);
    assert(audit[0].zeroByteCount == 0);
    assert(audit[1].ffByteCount == 0);

    // A size-correct all-FF Wave ROM 2 placeholder stays loadable for
    // diagnostics/tests, but the C++ inventory must flag its uniform content.
    Cs1xWaveRomSet placeholderSet;
    placeholderSet.setWaveRom2(RomImage::fromBytes(
        filled(Cs1xWaveRomSet::waveRom2Bytes, 0xff)));
    const auto placeholderAudit = placeholderSet.audit(WaveRomChip::WaveRom2_4Mbit);
    assert(placeholderAudit.loaded);
    assert(placeholderAudit.actualBytes == Cs1xWaveRomSet::waveRom2Bytes);
    assert(placeholderAudit.uniformFillPatternSuspected);
    assert(placeholderAudit.uniformFillByte == 0xff);
    assert(placeholderAudit.distinctByteValues == 1);
    assert(placeholderAudit.ffByteCount == Cs1xWaveRomSet::waveRom2Bytes);
    assert(placeholderAudit.zeroByteCount == 0);

    set.clear();
    assert(!set.complete());
    assert(!set.readByte(WaveRomChip::WaveRom1_32Mbit, 0, value));
    assert(!set.readByte(WaveRomChip::WaveRom2_4Mbit, 0, value));

    std::cout << "CS1x physical Wave ROM inventory tests passed.\n";
    return 0;
}
