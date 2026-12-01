#include "cs1x/awm2_sample_map.hpp"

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
    record.encodedByteLength = 0x20;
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
    assert(samples.validate(record, verifiedBus).valid());
    assert(samples.add(record, verifiedBus).valid());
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
