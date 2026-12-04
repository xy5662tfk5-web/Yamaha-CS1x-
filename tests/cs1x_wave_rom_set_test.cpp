#include "cs1x/cs1x_wave_rom_set.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
std::vector<std::uint8_t> bytesOf(const char* text) {
    std::vector<std::uint8_t> result;
    for (const auto* p = text; *p != '\0'; ++p) {
        result.push_back(static_cast<std::uint8_t>(
            static_cast<unsigned char>(*p)));
    }
    return result;
}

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

    // CRC-32 and SHA-256 standard test vectors. The same SHA-256 hex format
    // is used by the Python ROM audit utility.
    const auto nineDigits = RomImage::fromBytes(bytesOf("123456789"));
    assert(nineDigits.crc32() == 0xcbf43926u);
    assert(nineDigits.sha256Hex() ==
           "15e2b0d3c33891ebb0f1ef609ec419420c20e320ce94c65fbc8c3312448eb225");
    const auto nineDigitDigest = nineDigits.digest();
    assert(nineDigitDigest.crc32 == 0xcbf43926u);
    assert(nineDigitDigest.sha256Hex() == nineDigits.sha256Hex());

    const auto abc = RomImage::fromBytes(bytesOf("abc"));
    assert(abc.sha256Hex() ==
           "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    assert(abc.sha256().size() == 32u);
    assert(abc.digest().sha256Hex() == abc.sha256Hex());

    // Exercise the SHA-256 one-block/two-block padding boundary and exact
    // 64-byte block boundaries against independently generated vectors.
    const std::array<std::pair<std::size_t, const char*>, 5> paddingVectors{{
        {55u, "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318"},
        {56u, "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a"},
        {63u, "7d3e74a05d7db15bce4ad9ec0658ea98e3f06eeecf16b4c6fff2da457ddc2f34"},
        {64u, "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb"},
        {65u, "635361c48bb9eab14198e76ea8ab7f1a41685d6ad62aa9146d301d4f17eb0ae0"}
    }};
    for (const auto& vector : paddingVectors) {
        assert(RomImage::fromBytes(filled(vector.first, 'a')).sha256Hex() ==
               vector.second);
    }

    // NIST-style million-'a' vector exercises 15,625 complete SHA-256 blocks
    // followed by the required final padding block.
    const auto millionAs =
        RomImage::fromBytes(filled(1000000u, static_cast<std::uint8_t>('a')));
    assert(millionAs.sha256Hex() ==
           "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");

    const auto& spec1 = Cs1xWaveRomSet::spec(WaveRomChip::WaveRom1_32Mbit);
    const auto& spec2 = Cs1xWaveRomSet::spec(WaveRomChip::WaveRom2_4Mbit);
    assert(spec1.capacityBits == 32u * 1024u * 1024u);
    assert(spec1.boardReferenceDesignator == "IC20");
    assert(spec1.addressBitsIn8BitOrganization == 22);
    assert(spec1.dataBits == 8);
    assert(spec1.capacityBytes == 0x400000);
    assert(spec1.partMarking == "MX23C3210MC-12");
    assert(spec1.yamahaPartNumber == "XR709A00");
    assert(spec2.capacityBits == 4u * 1024u * 1024u);
    assert(spec2.boardReferenceDesignator == "IC21");
    assert(spec2.addressBitsIn8BitOrganization == 19);
    assert(spec2.dataBits == 8);
    assert(Cs1xWaveRomSet::swp00WaveAddressBits - spec1.addressBitsIn8BitOrganization == 2);
    assert(Cs1xWaveRomSet::swp00WaveAddressBits - spec2.addressBitsIn8BitOrganization == 5);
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
    assert(audit[0].sha256.size() == 64u);
    assert(audit[1].loaded && audit[1].actualBytes == 0x080000 && audit[1].crc32 != 0);
    assert(audit[1].spec.boardReferenceDesignator == "IC21");
    assert(audit[1].sha256.size() == 64u);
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
