#include "cs1x/awm2_sample_map.hpp"

#include <algorithm>
#include <limits>
#include <utility>

namespace cs1x {
namespace {

SampleMapValidation invalid(SampleMapStatus status, std::string_view message) {
    SampleMapValidation result;
    result.status = status;
    result.message = message;
    return result;
}

} // namespace

std::size_t Awm2SampleMap::minimumEncodedBytes(std::uint64_t sampleCount,
                                               Swp00SampleFormat format) noexcept {
    if (sampleCount == 0)
        return 0;

    const std::uint64_t sizeLimit =
        static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max());
    std::uint64_t bytes = 0;
    switch (format) {
    case Swp00SampleFormat::Pcm16:
        if (sampleCount > sizeLimit / 2u)
            return 0;
        bytes = sampleCount * 2u;
        break;
    case Swp00SampleFormat::Pcm12: {
        const std::uint64_t groups =
            sampleCount / 4u + (sampleCount % 4u != 0u ? 1u : 0u);
        if (groups > sizeLimit / 6u)
            return 0;
        bytes = groups * 6u;
        break;
    }
    case Swp00SampleFormat::Pcm8:
    case Swp00SampleFormat::Compressed8:
        bytes = sampleCount;
        break;
    default:
        return 0;
    }

    if (bytes > sizeLimit)
        return 0;
    return static_cast<std::size_t>(bytes);
}

std::size_t Awm2SampleMap::minimumEncodedSpanBytes(
    std::uint64_t preLoopSamples,
    std::uint64_t loopSamples,
    Swp00SampleFormat format) noexcept {
    // SWP00 reads a second sample for linear interpolation. With a normal
    // loop, this is the sample immediately after the last loop sample. With
    // a one-shot (loopSamples == 0), playback stops after the pre-loop region:
    // if preLoopSamples > 0, the anchor is the interpolation guard; if both
    // counters are zero, SWP00 still renders position 0 once and reads
    // position 1 as its interpolation neighbour.
    if (loopSamples == std::numeric_limits<std::uint64_t>::max())
        return 0;
    if (preLoopSamples == 0 && loopSamples == 0) {
        return minimumEncodedBytes(2u, format);
    }

    const std::size_t before = preLoopSamples == 0
        ? 0 : minimumEncodedBytes(preLoopSamples, format);
    const std::size_t after = minimumEncodedBytes(loopSamples + 1u, format);
    if (after == 0 || (preLoopSamples != 0 && before == 0))
        return 0;

    if (before > std::numeric_limits<std::size_t>::max() - after)
        return 0;
    return before + after;
}


bool Awm2SampleMap::calculateReadFootprint(
    std::uint32_t preLoopSamples,
    std::uint32_t loopSamples,
    std::uint8_t formatControl,
    Swp00SampleReadFootprint& footprint) noexcept {
    const std::uint8_t formatCode = static_cast<std::uint8_t>(formatControl >> 6);
    const bool dpcm = formatCode == static_cast<std::uint8_t>(Swp00SampleFormat::Compressed8);
    const std::uint8_t loopFraction = dpcm ? 0u : (formatControl & 0x3fu);

    const std::int64_t firstPosition =
        preLoopSamples != 0u ? -static_cast<std::int64_t>(preLoopSamples) : 0;
    std::int64_t lastPosition = 0;
    if (loopSamples != 0u) {
        lastPosition = static_cast<std::int64_t>(loopSamples) - 1;
        // SWP00 adds formatControl[5:0] to the residual phase at PCM loop
        // wrap. If it crosses 0x8000, the integer source position advances
        // once more. Include that possible extra position and its guard.
        // For DPCM these bits are predictor smoothing, not loop fraction.
        if (loopFraction != 0u)
            ++lastPosition;
    } else if (preLoopSamples != 0u) {
        // One-shot with a pre-loop stops after rendering position -1; the
        // interpolation neighbour is position 0.
        lastPosition = -1;
    } else {
        // Empty one-shot still renders position 0 once and reads position 1
        // as the interpolation neighbour.
        lastPosition = 0;
    }

    std::int64_t start = 0;
    std::int64_t end = 0;
    switch (formatCode) {
    case 0: // PCM16: read_word(2*p) and read_word(2*p+2).
        start = firstPosition * 2;
        end = (lastPosition + 2) * 2;
        break;

    case 1: { // Packed PCM12: exact four-way read_12() 16-bit word footprint.
        const auto mod4 = [](std::int64_t value) noexcept {
            const auto remainder = value % 4;
            return remainder < 0 ? remainder + 4 : remainder;
        };
        const auto floorDiv4 = [&mod4](std::int64_t value) noexcept {
            return (value - mod4(value)) / 4;
        };
        const auto branchBounds = [&floorDiv4](std::int64_t position) noexcept {
            const std::int64_t base = floorDiv4(position) * 6;
            switch (static_cast<unsigned>((position % 4 + 4) % 4)) {
            case 0: return std::array<std::int64_t, 2>{{base, base + 4}};
            case 1: return std::array<std::int64_t, 2>{{base, base + 6}};
            case 2: return std::array<std::int64_t, 2>{{base + 2, base + 6}};
            default: return std::array<std::int64_t, 2>{{base + 4, base + 8}};
            }
        };

        bool haveBounds = false;
        start = std::numeric_limits<std::int64_t>::max();
        end = std::numeric_limits<std::int64_t>::min();
        for (std::int64_t residue = 0; residue < 4; ++residue) {
            const std::int64_t first =
                firstPosition + ((residue - mod4(firstPosition) + 4) & 3);
            const std::int64_t last =
                lastPosition - ((mod4(lastPosition) - residue + 4) & 3);
            if (first > last)
                continue;

            const auto includePosition = [&](std::int64_t position) {
                const auto bounds = branchBounds(position);
                if (bounds[0] < start) start = bounds[0];
                if (bounds[1] > end) end = bounds[1];
                haveBounds = true;
            };
            includePosition(first);
            if (last != first)
                includePosition(last);
        }
        if (!haveBounds) {
            const auto bounds = branchBounds(firstPosition);
            start = bounds[0];
            end = bounds[1];
        }
        break;
    }

    case 2: // PCM8: read_byte(p) and read_byte(p+1).
        start = firstPosition;
        end = lastPosition + 2;
        break;

    case 3: // DPCM: encoded cursor starts at 1-start and reads through m_pos+1.
        start = preLoopSamples != 0u
            ? 1 - static_cast<std::int64_t>(preLoopSamples)
            : 1;
        end = lastPosition + 2;
        break;

    default:
        return false;
    }

    if (end <= start)
        return false;
    footprint.startOffsetFromLoopAnchor = start;
    footprint.endOffsetFromLoopAnchor = end;
    return true;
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

    Swp00SampleReadFootprint footprint;
    if (!calculateReadFootprint(
            record.preLoopSamples, record.loopSamples,
            record.formatControl, footprint))
        return invalid(SampleMapStatus::InvalidLength,
                       "Sample count/format cannot produce a valid SWP00 read footprint");

    const std::int64_t requiredStartSigned =
        static_cast<std::int64_t>(record.loopAnchorAddress) +
        footprint.startOffsetFromLoopAnchor;
    const std::int64_t requiredEndSigned =
        static_cast<std::int64_t>(record.loopAnchorAddress) +
        footprint.endOffsetFromLoopAnchor;
    if (requiredStartSigned < 0)
        return invalid(SampleMapStatus::InvalidAddress,
                       "SWP00 sample read footprint underflows the 24-bit address space");
    if (requiredEndSigned <= requiredStartSigned ||
        static_cast<std::uint64_t>(requiredEndSigned) >
            Swp00WaveBusMap::addressSpaceBytes)
        return invalid(SampleMapStatus::InvalidAddress,
                       "SWP00 sample read footprint exceeds the 24-bit address space");

    const auto requiredStart = static_cast<std::uint64_t>(requiredStartSigned);
    const auto requiredEnd = static_cast<std::uint64_t>(requiredEndSigned);
    if (record.dataAddress > requiredStart || dataEnd < requiredEnd)
        return invalid(SampleMapStatus::InvalidLength,
                       "Encoded span does not cover the exact SWP00 read footprint, including interpolation and loop guards");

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


template <typename ErrorString>
bool encodeSwp00SampleRegisterWritesImpl(
    const Awm2SampleRecord& record,
    std::uint8_t channel,
    const Swp00WaveBusMap& busMap,
    std::array<Swp00SampleRegisterWrite, 8>& writes,
    bool allowHypothesis,
    ErrorString* error) {
    if (error) error->clear();
    if (channel >= 32) {
        if (error) *error = "SWP00 channel must be in the range 0..31";
        return false;
    }

    Awm2SampleMap validator;
    const auto validation = validator.validate(record, busMap, allowHypothesis);
    if (!validation.valid()) {
        if (error) *error = validation.message.view();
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

bool encodeSwp00SampleRegisterWrites(
    const Awm2SampleRecord& record,
    std::uint8_t channel,
    const Swp00WaveBusMap& busMap,
    std::array<Swp00SampleRegisterWrite, 8>& writes,
    bool allowHypothesis,
    std::string* error) {
    return encodeSwp00SampleRegisterWritesImpl(
        record, channel, busMap, writes, allowHypothesis, error);
}

bool encodeSwp00SampleRegisterWrites(
    const Awm2SampleRecord& record,
    std::uint8_t channel,
    const Swp00WaveBusMap& busMap,
    std::array<Swp00SampleRegisterWrite, 8>& writes,
    bool allowHypothesis,
    FixedString<255>* error) {
    return encodeSwp00SampleRegisterWritesImpl(
        record, channel, busMap, writes, allowHypothesis, error);
}

const Awm2SampleRecord* Awm2SampleMap::find(std::string_view id) const noexcept {
    const auto it = std::find_if(records_.begin(), records_.end(),
                                 [id](const Awm2SampleRecord& record) {
                                     return record.id == id;
                                 });
    return it == records_.end() ? nullptr : &*it;
}

} // namespace cs1x
