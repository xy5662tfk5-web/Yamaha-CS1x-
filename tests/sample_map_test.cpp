#include "cs1x/awm2_sample_map.hpp"
#include "cs1x/swp00.hpp"

#include <array>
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
    using namespace cs1x;

    // Physical ROM images below are synthetic. The mapping is explicitly
    // marked as a hypothesis in order to test the adapter, not to assert the
    // real CS1x chip-select wiring.
    Cs1xWaveRomSet roms;
    auto wave1 = filled(Cs1xWaveRomSet::waveRom1Bytes, 0x11);
    auto wave2 = filled(Cs1xWaveRomSet::waveRom2Bytes, 0x22);
    wave1[0x123] = 0xa5;
    wave2[0x045] = 0x5a;
    // A short synthetic PCM16 one-shot lives in the first physical ROM.
    // Its test mapping is hypothetical and is enabled explicitly below.
    for (std::size_t i = 0; i < 16; ++i) {
        const std::int16_t sample = (i & 2U) ? 12000 : -12000;
        wave1[0x1100 + i * 2] = static_cast<std::uint8_t>(sample & 0xff);
        wave1[0x1100 + i * 2 + 1] =
            static_cast<std::uint8_t>((static_cast<std::uint16_t>(sample) >> 8) & 0xff);
    }
    roms.setWaveRom1(RomImage::fromBytes(std::move(wave1)));
    roms.setWaveRom2(RomImage::fromBytes(std::move(wave2)));

    Swp00WaveBusMap bus;
    assert(bus.empty());
    std::uint8_t value = 0;
    assert(bus.readByte(roms, 0x123, value) == WaveBusReadStatus::Unmapped);

    std::string error;
    assert(bus.addWindow({
        WaveRomChip::WaveRom1_32Mbit, 0x000000, 0x000000,
        0x400000, WaveMapEvidence::Hypothesis, "synthetic test mapping only"
    }, &error));
    assert(bus.addWindow({
        WaveRomChip::WaveRom2_4Mbit, 0x400000, 0x000000,
        0x080000, WaveMapEvidence::Hypothesis, "synthetic test mapping only"
    }, &error));

    assert(bus.readByte(roms, 0x000123, value) == WaveBusReadStatus::EvidenceNotVerified);
    assert(bus.readByte(roms, 0x400045, value, true) == WaveBusReadStatus::Read);
    assert(value == 0x5a);
    assert(bus.readByte(roms, 0x000123, value, true) == WaveBusReadStatus::Read);
    assert(value == 0xa5);
    assert(bus.readByte(roms, 0x480000, value, true) == WaveBusReadStatus::Unmapped);
    assert(bus.readByte(roms, 0x1000000, value, true) == WaveBusReadStatus::InvalidAddress);

    std::vector<std::uint8_t> materialized = {0x7e};
    assert(!bus.materializeAddressSpace(roms, materialized, false, &error));
    assert(materialized.size() == 1 && materialized[0] == 0x7e); // failure is atomic
    assert(bus.materializeAddressSpace(roms, materialized, true, &error));
    assert(materialized.size() == Swp00WaveBusMap::addressSpaceBytes);
    assert(materialized[0x000123] == 0xa5);
    assert(materialized[0x400045] == 0x5a);
    assert(materialized[0x480000] == 0xff); // unmapped bus hole

    Swp00 boundSwp;
    assert(!bus.bindToSwp00(boundSwp, roms, false, &error));
    assert(!boundSwp.has_wave_rom());
    assert(bus.bindToSwp00(boundSwp, roms, true, &error));
    assert(boundSwp.has_wave_rom());
    assert(boundSwp.wave_rom_size() == Swp00WaveBusMap::addressSpaceBytes);
    assert(bus.covers(0x3ffff0, 0x20, true));
    assert(!bus.covers(0x3ffff0, 0x20, false));

    // The mapper rejects bus overlap, physical overflow, address overflow,
    // zero-sized windows and missing provenance.
    assert(!bus.addWindow({
        WaveRomChip::WaveRom2_4Mbit, 0x3ffff0, 0, 0x20,
        WaveMapEvidence::Hypothesis, "overlap test"
    }, &error));
    assert(!bus.addWindow({
        WaveRomChip::WaveRom2_4Mbit, 0x900000, 0x07ffff, 2,
        WaveMapEvidence::Hypothesis, "physical overflow test"
    }, &error));
    assert(!bus.addWindow({
        WaveRomChip::WaveRom1_32Mbit, 0xfffff0, 0, 0x20,
        WaveMapEvidence::Hypothesis, "24-bit overflow test"
    }, &error));
    assert(!bus.addWindow({
        WaveRomChip::WaveRom1_32Mbit, 0x900000, 0, 0,
        WaveMapEvidence::Hypothesis, "zero size test"
    }, &error));
    assert(!bus.addWindow({
        WaveRomChip::WaveRom1_32Mbit, 0x900000, 0, 0x10,
        WaveMapEvidence::Hypothesis, ""
    }, &error));

    Swp00WaveBusMap verifiedBus;
    assert(verifiedBus.addWindow({
        WaveRomChip::WaveRom1_32Mbit, 0x001000, 0x000100,
        0x1000, WaveMapEvidence::DumpVerified, "test fixture with synthetic bytes"
    }, &error));

    Awm2SampleMap samples;
    Awm2SampleRecord record;
    record.id = "unit-test-pcm16";
    record.name = "Synthetic PCM16 validation record";
    record.dataAddress = 0x001100;
    record.encodedByteLength = 0x22; // 16 PCM16 samples + one interpolation guard sample
    record.loopAnchorAddress = 0x001120;
    record.preLoopSamples = 16;
    record.loopSamples = 0;
    record.format = Swp00SampleFormat::Pcm16;
    record.evidence = WaveMapEvidence::DumpVerified;
    record.sourceNote = "synthetic unit-test fixture; not a Yamaha sample";

    assert(Awm2SampleMap::minimumEncodedBytes(16, Swp00SampleFormat::Pcm16) == 32);
    assert(Awm2SampleMap::minimumEncodedBytes(8, Swp00SampleFormat::Pcm12) == 12);
    assert(Awm2SampleMap::minimumEncodedBytes(8, Swp00SampleFormat::Pcm8) == 8);
    assert(Awm2SampleMap::minimumEncodedBytes(8, Swp00SampleFormat::Compressed8) == 8);
    assert(Awm2SampleMap::minimumEncodedSpanBytes(16, 0, Swp00SampleFormat::Pcm16) == 34);
    assert(Awm2SampleMap::minimumEncodedSpanBytes(8, 0, Swp00SampleFormat::Pcm12) == 18);
    assert(Awm2SampleMap::minimumEncodedSpanBytes(16, 0, Swp00SampleFormat::Pcm8) == 17);
    assert(Awm2SampleMap::minimumEncodedSpanBytes(16, 0, Swp00SampleFormat::Compressed8) == 17);
    assert(Awm2SampleMap::minimumEncodedSpanBytes(0, 1, Swp00SampleFormat::Pcm16) == 4);
    assert(Awm2SampleMap::minimumEncodedSpanBytes(0, 0, Swp00SampleFormat::Pcm16) == 4);
    assert(Awm2SampleMap::minimumEncodedSpanBytes(0, 0, Swp00SampleFormat::Pcm12) == 6);
    assert(Awm2SampleMap::minimumEncodedSpanBytes(0, 0, Swp00SampleFormat::Pcm8) == 2);
    assert(Awm2SampleMap::minimumEncodedSpanBytes(0, 0, Swp00SampleFormat::Compressed8) == 2);


    // Exact MAME SWP00 read footprints include the format-specific
    // interpolation neighbour. These are offsets relative to the loop anchor.
    const auto footprint = [](std::uint32_t attack, std::uint32_t loop,
                              std::uint8_t control) {
        Swp00SampleReadFootprint result;
        assert(Awm2SampleMap::calculateReadFootprint(attack, loop, control, result));
        return result;
    };
    const auto pcm16Footprint = footprint(5, 4, 0x00);
    assert(pcm16Footprint.startOffsetFromLoopAnchor == -10);
    assert(pcm16Footprint.endOffsetFromLoopAnchor == 10);
    const auto pcm12Footprint = footprint(5, 4, 0x40);
    assert(pcm12Footprint.startOffsetFromLoopAnchor == -8);
    assert(pcm12Footprint.endOffsetFromLoopAnchor == 8);
    const auto pcm8Footprint = footprint(5, 4, 0x80);
    assert(pcm8Footprint.startOffsetFromLoopAnchor == -5);
    assert(pcm8Footprint.endOffsetFromLoopAnchor == 5);
    const auto dpcmFootprint = footprint(5, 4, 0xc0);
    assert(dpcmFootprint.startOffsetFromLoopAnchor == -4);
    assert(dpcmFootprint.endOffsetFromLoopAnchor == 5);

    // Packed PCM12 reads the exact 16-bit words selected by p mod 4.
    const auto pcm12RemainderThree = footprint(0, 3, 0x40);
    assert(pcm12RemainderThree.startOffsetFromLoopAnchor == 0);
    assert(pcm12RemainderThree.endOffsetFromLoopAnchor == 6);
    const auto pcm12OneShot = footprint(4, 0, 0x40);
    assert(pcm12OneShot.startOffsetFromLoopAnchor == -6);
    assert(pcm12OneShot.endOffsetFromLoopAnchor == 2);

    // A non-zero PCM loop fraction may add one integer source position after
    // wrap. DPCM's same low bits select predictor smoothing and must not add
    // that extra memory-read guard.
    const auto pcm8NoFraction = footprint(0, 1, 0x80);
    const auto pcm8WithFraction = footprint(0, 1, 0x81);
    assert(pcm8NoFraction.endOffsetFromLoopAnchor == 2);
    assert(pcm8WithFraction.endOffsetFromLoopAnchor == 3);
    const auto dpcmMode0 = footprint(0, 1, 0xc0);
    const auto dpcmMode1 = footprint(0, 1, 0xc1);
    assert(dpcmMode0.startOffsetFromLoopAnchor == 1);
    assert(dpcmMode0.endOffsetFromLoopAnchor == 2);
    assert(dpcmMode1.startOffsetFromLoopAnchor == 1);
    assert(dpcmMode1.endOffsetFromLoopAnchor == 2);


    // Exhaustively compare calculateReadFootprint() with the exact MAME
    // read_16/read_12/read_8/read_8c memory accesses for short attack/loop
    // combinations, including negative PCM12 positions and PCM loop adjust.
    const auto floorMod4 = [](std::int64_t position) {
        const auto remainder = position % 4;
        return remainder < 0 ? remainder + 4 : remainder;
    };
    const auto floorDiv4 = [&floorMod4](std::int64_t position) {
        return (position - floorMod4(position)) / 4;
    };
    for (std::uint32_t attack = 0; attack <= 8; ++attack) {
        for (std::uint32_t loop = 0; loop <= 8; ++loop) {
            for (std::uint8_t formatCode = 0; formatCode < 4; ++formatCode) {
                for (std::uint8_t controlLow = 0; controlLow < 2; ++controlLow) {
                    const auto control = static_cast<std::uint8_t>(
                        (formatCode << 6) |
                        (formatCode == 3 ? 0 : controlLow));
                    Swp00SampleReadFootprint calculated;
                    assert(Awm2SampleMap::calculateReadFootprint(
                        attack, loop, control, calculated));

                    const std::int64_t first =
                        attack ? -static_cast<std::int64_t>(attack) : 0;
                    std::int64_t last = loop
                        ? static_cast<std::int64_t>(loop) - 1
                        : (attack ? -1 : 0);
                    if (loop && formatCode != 3 && controlLow)
                        ++last;

                    std::int64_t expectedStart = 0;
                    std::int64_t expectedEnd = 0;
                    if (formatCode == 0) {
                        expectedStart = first * 2;
                        expectedEnd = (last + 2) * 2;
                    } else if (formatCode == 2) {
                        expectedStart = first;
                        expectedEnd = last + 2;
                    } else if (formatCode == 3) {
                        expectedStart = attack ? 1 - static_cast<std::int64_t>(attack) : 1;
                        expectedEnd = last + 2;
                    } else {
                        bool firstRead = true;
                        for (std::int64_t position = first; position <= last; ++position) {
                            const auto base = floorDiv4(position) * 6;
                            std::int64_t readStart = 0;
                            std::int64_t readEnd = 0;
                            switch (floorMod4(position)) {
                            case 0: readStart = base;     readEnd = base + 4; break;
                            case 1: readStart = base;     readEnd = base + 6; break;
                            case 2: readStart = base + 2; readEnd = base + 6; break;
                            default: readStart = base + 4; readEnd = base + 8; break;
                            }
                            if (firstRead) {
                                expectedStart = readStart;
                                expectedEnd = readEnd;
                                firstRead = false;
                            } else {
                                if (readStart < expectedStart) expectedStart = readStart;
                                if (readEnd > expectedEnd) expectedEnd = readEnd;
                            }
                        }
                        assert(!firstRead);
                    }
                    assert(calculated.startOffsetFromLoopAnchor == expectedStart);
                    assert(calculated.endOffsetFromLoopAnchor == expectedEnd);
                }
            }
        }
    }

    // Exhaustively check the PCM12 physical byte window against the SWP00
    // read_12() word accesses for every low-two-bit sample alignment. The
    // second sample is the interpolation neighbour, including the one-shot
    // case where loopSamples == 0.
    for (std::uint32_t preLoop = 0; preLoop <= 32; ++preLoop) {
        for (std::uint32_t loop = 0; loop <= 32; ++loop) {
            const auto beforeBytes = Awm2SampleMap::minimumEncodedBytes(
                preLoop, Swp00SampleFormat::Pcm12);
            const auto afterBytes = Awm2SampleMap::minimumEncodedBytes(
                static_cast<std::uint64_t>(loop) + 1u,
                Swp00SampleFormat::Pcm12);
            assert((preLoop == 0 || beforeBytes != 0) && afterBytes != 0);

            const std::int64_t firstPosition = -static_cast<std::int64_t>(preLoop);
            const std::int64_t lastPosition =
                loop == 0 ? 0 : static_cast<std::int64_t>(loop) - 1;
            std::int64_t minReadOffset = 0;
            std::int64_t maxReadOffset = 0;
            bool firstRead = true;

            for (std::int64_t position = firstPosition;
                 position <= lastPosition; ++position) {
                const std::int64_t groupBase = (position >> 2) * 6;
                std::int64_t readStart = 0;
                std::int64_t readEnd = 0;
                switch (static_cast<unsigned>(position) & 3u) {
                case 0: readStart = groupBase;     readEnd = groupBase + 4; break;
                case 1: readStart = groupBase;     readEnd = groupBase + 6; break;
                case 2: readStart = groupBase + 2; readEnd = groupBase + 6; break;
                case 3: readStart = groupBase + 4; readEnd = groupBase + 8; break;
                }

                if (firstRead) {
                    minReadOffset = readStart;
                    maxReadOffset = readEnd;
                    firstRead = false;
                } else {
                    if (readStart < minReadOffset) minReadOffset = readStart;
                    if (readEnd > maxReadOffset) maxReadOffset = readEnd;
                }
            }

            assert(!firstRead);
            assert(minReadOffset >= -static_cast<std::int64_t>(beforeBytes));
            assert(maxReadOffset <= static_cast<std::int64_t>(afterBytes));
            assert(Awm2SampleMap::minimumEncodedSpanBytes(
                preLoop, loop, Swp00SampleFormat::Pcm12) == beforeBytes + afterBytes);
        }
    }
    assert(Awm2SampleMap::minimumEncodedBytes(UINT64_MAX, Swp00SampleFormat::Pcm16) == 0);
    assert(samples.validate(record, verifiedBus).valid());

    auto missingInterpolationGuard = record;
    missingInterpolationGuard.id = "missing-interpolation-guard";
    missingInterpolationGuard.encodedByteLength = 0x20;
    assert(samples.validate(missingInterpolationGuard, verifiedBus).status ==
           SampleMapStatus::InvalidLength);

    auto zeroStartOneShot = record;
    zeroStartOneShot.id = "zero-start-one-shot";
    zeroStartOneShot.preLoopSamples = 0;
    zeroStartOneShot.loopSamples = 0;
    zeroStartOneShot.loopAnchorAddress = zeroStartOneShot.dataAddress;
    zeroStartOneShot.encodedByteLength = 2;
    assert(samples.validate(zeroStartOneShot, verifiedBus).status ==
           SampleMapStatus::InvalidLength);
    zeroStartOneShot.encodedByteLength = 4;
    assert(samples.validate(zeroStartOneShot, verifiedBus).valid());

    auto missingPreLoopBytes = record;
    missingPreLoopBytes.id = "missing-preloop-bytes";
    missingPreLoopBytes.dataAddress = 0x001110;
    missingPreLoopBytes.encodedByteLength = 0x12;
    assert(samples.validate(missingPreLoopBytes, verifiedBus).status ==
           SampleMapStatus::InvalidLength);

    // Preserve the entire format-control byte: top two bits select sample
    // format; low six bits carry loop adjustment or compressed-mode/scale data.
    auto packed12 = record;
    packed12.id = "packed-12";
    packed12.format = Swp00SampleFormat::Pcm12;
    packed12.formatControl = 0x40;
    packed12.preLoopSamples = 8;
    packed12.encodedByteLength = 18; // 8 samples before anchor + one packed guard group
    packed12.loopAnchorAddress = packed12.dataAddress + 12;
    assert(samples.validate(packed12, verifiedBus).valid());

    auto pcm8 = record;
    pcm8.id = "pcm-8";
    pcm8.format = Swp00SampleFormat::Pcm8;
    pcm8.formatControl = 0x80;
    pcm8.preLoopSamples = 16;
    pcm8.encodedByteLength = 17; // 16 pre-loop bytes + one interpolation guard
    pcm8.loopAnchorAddress = pcm8.dataAddress + 16;
    assert(samples.validate(pcm8, verifiedBus).valid());

    auto compressed = record;
    compressed.id = "compressed-8";
    compressed.format = Swp00SampleFormat::Compressed8;
    compressed.formatControl = 0xc0 | 0x1d; // retain codec mode/scale bits
    compressed.preLoopSamples = 16;
    compressed.encodedByteLength = 17; // 16 DPCM pre-loop bytes + one guard byte
    compressed.loopAnchorAddress = compressed.dataAddress + 16;
    assert(samples.validate(compressed, verifiedBus).valid());


    auto shortFractionalPcm8 = record;
    shortFractionalPcm8.id = "short-fractional-pcm8-loop";
    shortFractionalPcm8.format = Swp00SampleFormat::Pcm8;
    shortFractionalPcm8.formatControl = 0x81;
    shortFractionalPcm8.dataAddress = 0x001120;
    shortFractionalPcm8.loopAnchorAddress = 0x001120;
    shortFractionalPcm8.preLoopSamples = 0;
    shortFractionalPcm8.loopSamples = 1;
    shortFractionalPcm8.encodedByteLength = 2;
    assert(samples.validate(shortFractionalPcm8, verifiedBus).status ==
           SampleMapStatus::InvalidLength);
    shortFractionalPcm8.encodedByteLength = 3;
    assert(samples.validate(shortFractionalPcm8, verifiedBus).valid());

    auto shortFractionalPcm12 = record;
    shortFractionalPcm12.id = "short-fractional-pcm12-loop";
    shortFractionalPcm12.format = Swp00SampleFormat::Pcm12;
    shortFractionalPcm12.formatControl = 0x41;
    shortFractionalPcm12.dataAddress = 0x001140;
    shortFractionalPcm12.loopAnchorAddress = 0x001140;
    shortFractionalPcm12.preLoopSamples = 0;
    shortFractionalPcm12.loopSamples = 1;
    shortFractionalPcm12.encodedByteLength = 4;
    assert(samples.validate(shortFractionalPcm12, verifiedBus).status ==
           SampleMapStatus::InvalidLength);
    shortFractionalPcm12.encodedByteLength = 6;
    assert(samples.validate(shortFractionalPcm12, verifiedBus).valid());

    auto dpcmSmoothingOnly = record;
    dpcmSmoothingOnly.id = "dpcm-smoothing-not-loop-fraction";
    dpcmSmoothingOnly.format = Swp00SampleFormat::Compressed8;
    dpcmSmoothingOnly.formatControl = 0xc1;
    dpcmSmoothingOnly.dataAddress = 0x001160;
    dpcmSmoothingOnly.loopAnchorAddress = 0x001160;
    dpcmSmoothingOnly.preLoopSamples = 0;
    dpcmSmoothingOnly.loopSamples = 1;
    dpcmSmoothingOnly.encodedByteLength = 2;
    assert(samples.validate(dpcmSmoothingOnly, verifiedBus).valid());

    auto invalidFormat = record;
    invalidFormat.id = "format-control-mismatch";
    invalidFormat.formatControl = 0x80;
    assert(samples.validate(invalidFormat, verifiedBus).status == SampleMapStatus::InvalidFormat);
    assert(samples.add(record, verifiedBus).valid());

    std::array<Swp00SampleRegisterWrite, 8> writes{};
    std::string encodeError;
    assert(encodeSwp00SampleRegisterWrites(record, 7, verifiedBus, writes, false, &encodeError));
    const auto reg = [](std::uint8_t number, unsigned channel) {
        return static_cast<std::uint16_t>(((number & 0x3eU) << 5) |
                                          (number & 1U) |
                                          ((channel & 0x1fU) << 1));
    };
    assert(writes[0].address == reg(0x0a, 7) && writes[0].value == 0x00);
    assert(writes[1].address == reg(0x0b, 7) && writes[1].value == 0x10);
    assert(writes[2].address == reg(0x30, 7) && writes[2].value == 0x00);
    assert(writes[3].address == reg(0x31, 7) && writes[3].value == 0x00);
    assert(writes[4].address == reg(0x32, 7) && writes[4].value == 0x11);
    assert(writes[5].address == reg(0x33, 7) && writes[5].value == 0x20);
    assert(writes[6].address == reg(0x36, 7) && writes[6].value == 0x00);
    assert(writes[7].address == reg(0x37, 7) && writes[7].value == 0x00);

    // The complete format-control byte must pass through unchanged. The
    // low six bits have format-specific meaning: PCM loop adjustment or
    // DPCM predictor smoothing/scale controls.
    const auto verifyFormatControl = [&](const Awm2SampleRecord& sample,
                                         std::uint8_t expected) {
        std::array<Swp00SampleRegisterWrite, 8> sampleWrites{};
        assert(encodeSwp00SampleRegisterWrites(
            sample, 7, verifiedBus, sampleWrites, false, &encodeError));
        assert(sampleWrites[2].address == reg(0x30, 7));
        assert(sampleWrites[2].value == expected);
    };
    verifyFormatControl(packed12, 0x40);    // packed PCM12, loop fraction 0
    verifyFormatControl(pcm8, 0x80);        // PCM8, loop fraction 0
    verifyFormatControl(compressed, 0xdd);  // DPCM mode=1, scale=7
    assert(compressed.formatControl == 0xdd);

    // End-to-end path: physical Wave ROM 1 bytes -> explicit bus map ->
    // 16 MiB SWP00 image -> validated sample record -> streaming registers
    // -> key-on -> stereo rendering. This is synthetic validation only.
    std::array<Swp00SampleRegisterWrite, 8> playbackWrites{};
    assert(encodeSwp00SampleRegisterWrites(record, 0, bus, playbackWrites, true, &encodeError));
    for (const auto& write : playbackWrites)
        boundSwp.write_register(write.address, write.value);

    boundSwp.write_register(reg(0x34, 0), 0x0f); // pitch
    boundSwp.write_register(reg(0x35, 0), 0x00);
    boundSwp.write_register(reg(0x26, 0), 0xff); // fast attack
    boundSwp.write_register(reg(0x27, 0), 0x00); // full attack level
    boundSwp.write_register(reg(0x28, 0), 0x00);
    boundSwp.write_register(reg(0x29, 0), 0x00); // full sustain
    boundSwp.write_register(reg(0x2a, 0), 0xff); // no reverb send
    boundSwp.write_register(reg(0x2b, 0), 0x00); // full dry
    boundSwp.write_register(reg(0x2c, 0), 0xff); // no chorus send
    boundSwp.write_register(reg(0x2d, 0), 0xff); // no variation send
    boundSwp.write_register(reg(0x2e, 0), 0x00); // full global volume
    boundSwp.write_register(reg(0x2f, 0), 0x00); // center/both outputs
    boundSwp.write_register(0x200 + 0xbe * 2, 0x00);
    boundSwp.write_register(0x200 + 0xbe * 2 + 1, 0x80);
    boundSwp.write_register(0x200 + 0x01 * 2, 0x00);
    boundSwp.write_register(0x200 + 0x01 * 2 + 1, 0x80);
    boundSwp.write_register(0x0b, 0x01); // key-on voice 0

    std::array<float, 128> renderedLeft{};
    std::array<float, 128> renderedRight{};
    boundSwp.render(renderedLeft.data(), renderedRight.data(), renderedLeft.size());
    bool audibleLeft = false;
    bool audibleRight = false;
    for (std::size_t i = 0; i < renderedLeft.size(); ++i) {
        audibleLeft = audibleLeft || renderedLeft[i] > 0.001f || renderedLeft[i] < -0.001f;
        audibleRight = audibleRight || renderedRight[i] > 0.001f || renderedRight[i] < -0.001f;
    }
    assert(audibleLeft && audibleRight);

    assert(!encodeSwp00SampleRegisterWrites(record, 32, verifiedBus, writes, false, &encodeError));
    Swp00WaveBusMap largeVerifiedBus;
    assert(largeVerifiedBus.addWindow({
        WaveRomChip::WaveRom1_32Mbit, 0x000000, 0x000000,
        0x400000, WaveMapEvidence::DumpVerified, "synthetic full-ROM test window"
    }, &error));
    auto tooLongStart = record;
    tooLongStart.preLoopSamples = 0x10000;
    tooLongStart.encodedByteLength = 0x20000;
    tooLongStart.loopAnchorAddress = tooLongStart.dataAddress + tooLongStart.encodedByteLength;
    assert(!encodeSwp00SampleRegisterWrites(tooLongStart, 7, largeVerifiedBus, writes, false, &encodeError));
    assert(!encodeSwp00SampleRegisterWrites(record, 7, bus, writes, false, &encodeError));
    assert(samples.find("unit-test-pcm16") != nullptr);
    assert(samples.add(record, verifiedBus).status == SampleMapStatus::DuplicateId);

    auto shortRecord = record;
    shortRecord.id = "short-payload";
    shortRecord.encodedByteLength = 0x1f;
    shortRecord.loopAnchorAddress = 0x00111f;
    assert(samples.validate(shortRecord, verifiedBus).status == SampleMapStatus::InvalidLength);

    auto badAddress = record;
    badAddress.id = "bad-address";
    badAddress.dataAddress = 0xfffff0;
    badAddress.encodedByteLength = 0x40;
    badAddress.loopAnchorAddress = 0xffffff;
    assert(samples.validate(badAddress, verifiedBus).status == SampleMapStatus::InvalidAddress);

    auto outsideAnchor = record;
    outsideAnchor.id = "bad-anchor";
    outsideAnchor.loopAnchorAddress = 0x001200;
    assert(samples.validate(outsideAnchor, verifiedBus).status == SampleMapStatus::InvalidAnchor);

    auto unmappedRecord = record;
    unmappedRecord.id = "unmapped-window";
    assert(samples.validate(unmappedRecord, Swp00WaveBusMap{}).status ==
           SampleMapStatus::Unmapped);

    auto unverifiedBusRecord = record;
    unverifiedBusRecord.id = "unverified-window";
    assert(samples.validate(unverifiedBusRecord, bus).status ==
           SampleMapStatus::EvidenceNotVerified);
    assert(samples.validate(unverifiedBusRecord, bus, true).valid());

    auto hypothesisSample = record;
    hypothesisSample.id = "hypothesis-sample";
    hypothesisSample.evidence = WaveMapEvidence::Hypothesis;
    assert(samples.validate(hypothesisSample, verifiedBus).status ==
           SampleMapStatus::EvidenceNotVerified);
    assert(samples.validate(hypothesisSample, verifiedBus, true).valid());

    std::cout << "SWP00 wave-bus map and AWM2 sample-map tests passed.\n";
    return 0;
}
