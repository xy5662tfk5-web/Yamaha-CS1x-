#include "cs1x/awm2_sample_map.hpp"

#include <algorithm>
#include <limits>
#include <utility>

namespace cs1x {
namespace {

SampleMapValidation invalid(SampleMapStatus status, std::string message) {
    return {status, std::move(message)};
}

} // namespace

std::size_t Awm2SampleMap::minimumEncodedBytes(std::uint64_t sampleCount,
                                               Swp00SampleFormat format) noexcept {
    if (sampleCount == 0)
        return 0;

    std::uint64_t bytes = 0;
    switch (format) {
    case Swp00SampleFormat::Pcm16:
        bytes = sampleCount * 2u;
        break;
    case Swp00SampleFormat::Pcm12:
        bytes = ((sampleCount + 3u) / 4u) * 6u;
        break;
    case Swp00SampleFormat::Pcm8:
    case Swp00SampleFormat::Compressed8:
        bytes = sampleCount;
        break;
    default:
        return 0;
    }

    if (bytes > std::numeric_limits<std::size_t>::max())
        return 0;
    return static_cast<std::size_t>(bytes);
}

SampleMapValidation Awm2SampleMap::validate(const Awm2SampleRecord& record,
                                             const Swp00WaveBusMap& busMap,
                                             bool allowHypothesis) const {
    if (record.id.empty())
        return invalid(SampleMapStatus::InvalidId, "Sample record ID is empty");
    if (record.sourceNote.empty())
        return invalid(SampleMapStatus::InvalidId, "Sample record must cite its source/evidence");

    if ((record.formatControl >> 6) != static_cast<std::uint8_t>(record.format))
        return invalid(SampleMapStatus::InvalidFormat, "Format enum does not match the SWP00 format-control register");

    if (record.encodedByteLength == 0)
        return invalid(SampleMapStatus::InvalidLength, "Encoded sample byte length must be non-zero");

    const std::uint64_t dataEnd =
        static_cast<std::uint64_t>(record.dataAddress) + record.encodedByteLength;
    if (record.dataAddress >= Swp00WaveBusMap::addressSpaceBytes ||
        dataEnd > Swp00WaveBusMap::addressSpaceBytes)
        return invalid(SampleMapStatus::InvalidAddress, "Sample data exceeds the SWP00 24-bit address space");

    if (record.loopAnchorAddress < record.dataAddress ||
        static_cast<std::uint64_t>(record.loopAnchorAddress) > dataEnd)
        return invalid(SampleMapStatus::InvalidAnchor, "Loop anchor must lie within or at the end of the encoded data span");

    const std::uint64_t sampleCount =
        static_cast<std::uint64_t>(record.preLoopSamples) + record.loopSamples;
    const auto minimumBytes = minimumEncodedBytes(sampleCount, record.format);
    if (minimumBytes == 0 || record.encodedByteLength < minimumBytes)
        return invalid(SampleMapStatus::InvalidLength, "Encoded data span is shorter than required by sample count/format");

    if (record.evidence == WaveMapEvidence::Hypothesis && !allowHypothesis)
        return invalid(SampleMapStatus::EvidenceNotVerified,
                       "Sample record is hypothesis-only and is blocked by default");

    if (!busMap.covers(record.dataAddress, record.encodedByteLength, true))
        return invalid(SampleMapStatus::Unmapped,
                       "Sample data is not fully covered by any SWP00 wave-bus windows");
    if (!busMap.covers(record.dataAddress, record.encodedByteLength, allowHypothesis))
        return invalid(SampleMapStatus::EvidenceNotVerified,
                       "Sample data is covered only by hypothesis-level wave-bus windows");

    return {SampleMapStatus::Valid, {}};
}

SampleMapValidation Awm2SampleMap::add(const Awm2SampleRecord& record,
                                         const Swp00WaveBusMap& busMap,
                                         bool allowHypothesis) {
    if (find(record.id) != nullptr)
        return invalid(SampleMapStatus::DuplicateId, "Sample record ID already exists");
    const auto result = validate(record, busMap, allowHypothesis);
    if (!result.valid())
        return result;
    records_.push_back(record);
    return {SampleMapStatus::Valid, {}};
}


bool encodeSwp00SampleRegisterWrites(
    const Awm2SampleRecord& record,
    std::uint8_t channel,
    const Swp00WaveBusMap& busMap,
    std::array<Swp00SampleRegisterWrite, 8>& writes,
    bool allowHypothesis,
    std::string* error) {
    if (error) error->clear();
    if (channel >= 32) {
        if (error) *error = "SWP00 channel must be in the range 0..31";
        return false;
    }

    Awm2SampleMap validator;
    const auto validation = validator.validate(record, busMap, allowHypothesis);
    if (!validation.valid()) {
        if (error) *error = validation.message;
        return false;
    }

    if (record.preLoopSamples > 0xffffu || record.loopSamples > 0xffffu) {
        if (error) *error = "SWP00 start and loop counters are 16-bit values";
        return false;
    }
    if (record.loopAnchorAddress >= Swp00WaveBusMap::addressSpaceBytes) {
        if (error) *error = "SWP00 loop-anchor address exceeds 24 bits";
        return false;
    }

    const auto channelRegister = [channel](std::uint8_t reg) {
        return static_cast<std::uint16_t>(
            ((reg & 0x3eU) << 5) | (reg & 1U) | ((channel & 0x1fU) << 1));
    };

    const auto address = record.loopAnchorAddress;
    const auto start = static_cast<std::uint16_t>(record.preLoopSamples);
    const auto loop = static_cast<std::uint16_t>(record.loopSamples);

    // SWP00 register pairs: start 0x0a/0x0b, format/address 0x30..0x33,
    // and loop 0x36/0x37. High/low byte ordering follows the MAME device map.
    writes = {{
        {channelRegister(0x0a), static_cast<std::uint8_t>(start >> 8)},
        {channelRegister(0x0b), static_cast<std::uint8_t>(start)},
        {channelRegister(0x30), record.formatControl},
        {channelRegister(0x31), static_cast<std::uint8_t>(address >> 16)},
        {channelRegister(0x32), static_cast<std::uint8_t>(address >> 8)},
        {channelRegister(0x33), static_cast<std::uint8_t>(address)},
        {channelRegister(0x36), static_cast<std::uint8_t>(loop >> 8)},
        {channelRegister(0x37), static_cast<std::uint8_t>(loop)}
    }};
    return true;
}

const Awm2SampleRecord* Awm2SampleMap::find(std::string_view id) const noexcept {
    const auto it = std::find_if(records_.begin(), records_.end(),
                                 [id](const Awm2SampleRecord& record) {
                                     return record.id == id;
                                 });
    return it == records_.end() ? nullptr : &*it;
}

} // namespace cs1x
