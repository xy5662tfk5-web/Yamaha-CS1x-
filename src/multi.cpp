#include "cs1x/multi.hpp"

#include <algorithm>

namespace cs1x {
namespace {

constexpr std::uint8_t kXgModelId = 0x4c;
constexpr std::uint8_t kMultiPartAddressHigh = 0x08;
constexpr std::uint8_t kDetuneOffset = 0x09;
constexpr std::uint8_t kDetuneSecondByte = 0x0a;
constexpr std::uint8_t kLastMultiPartOffset = 0x28;

bool validValue(std::uint8_t offset, std::uint8_t value) noexcept {
    if (value > 0x7f)
        return false;

    switch (offset) {
    case 0x00: return value <= 0x20;                  // Element Reserve: 0..32
    case 0x05: return value <= 0x01;                  // Mono/Poly
    case 0x06: return value <= 0x02;                  // Same-note Key-On assignment
    case 0x07: return value <= 0x03;                  // Normal / Drum Thru / Drum 1 / Drum 2
    case 0x08: return value >= 0x28 && value <= 0x58; // Note Shift: -24..+24
    case 0x1d: return value >= 0x28 && value <= 0x58; // MW Pitch Control
    case 0x23: return value >= 0x28 && value <= 0x58; // Bend Pitch Control
    default: return true;
    }
}

} // namespace

MultiPartState::MultiPartState() noexcept {
    resetToDataListDefaults(0);
}

void MultiPartState::resetToDataListDefaults(std::uint8_t partIndex) noexcept {
    raw_.fill(0);

    raw_[0x00] = (partIndex == 9) ? 0x00 : 0x02; // Element Reserve
    raw_[0x01] = (partIndex == 9) ? 0x7f : 0x00; // Bank MSB; Part 10 is drum part
    raw_[0x02] = 0x00;                           // Bank LSB
    raw_[0x03] = 0x00;                           // Program 1 (raw PC 0)
    raw_[0x04] = partIndex;                      // Receive channel defaults to part
    raw_[0x05] = 0x01;                           // Poly
    raw_[0x06] = 0x00;                           // Same-note assignment: single
    raw_[0x07] = (partIndex == 9) ? 0x01 : 0x00; // Part 10 default: Drum Thru
    raw_[0x08] = 0x40;                           // Note Shift 0
    raw_[0x09] = 0x08;                           // Detune raw MSB
    raw_[0x0a] = 0x00;                           // Detune raw LSB
    raw_[0x0b] = 0x64;                           // Volume 100
    raw_[0x0c] = 0x40;                           // Velocity Sense Depth
    raw_[0x0d] = 0x40;                           // Velocity Sense Offset
    raw_[0x0e] = 0x40;                           // Pan center
    raw_[0x0f] = 0x00;                           // Note Limit Low
    raw_[0x10] = 0x7f;                           // Note Limit High
    raw_[0x11] = 0x7f;                           // Dry Level
    raw_[0x12] = 0x00;                           // Chorus Send
    raw_[0x13] = 0x28;                           // Reverb Send
    raw_[0x14] = 0x00;                           // Variation Send
    raw_[0x15] = 0x40;                           // Vibrato Rate
    raw_[0x16] = 0x40;                           // Vibrato Depth
    raw_[0x17] = 0x40;                           // Vibrato Delay
    raw_[0x18] = 0x40;                           // Filter Cutoff
    raw_[0x19] = 0x40;                           // Filter Resonance
    raw_[0x1a] = 0x40;                           // EG Attack
    raw_[0x1b] = 0x40;                           // EG Decay
    raw_[0x1c] = 0x40;                           // EG Release
    raw_[0x1d] = 0x40;                           // MW Pitch
    raw_[0x1e] = 0x40;                           // MW Filter
    raw_[0x1f] = 0x40;                           // MW Amp
    raw_[0x20] = 0x0a;                           // MW LFO Pitch Depth
    raw_[0x21] = 0x00;                           // MW LFO Filter Depth
    raw_[0x22] = 0x00;                           // MW LFO Amp Depth
    raw_[0x23] = 0x42;                           // Bend Pitch: +2 semitones
    raw_[0x24] = 0x40;                           // Bend Filter
    raw_[0x25] = 0x40;                           // Bend Amp
    raw_[0x26] = 0x00;                           // Bend LFO Pitch Depth
    raw_[0x27] = 0x00;                           // Bend LFO Filter Depth
    raw_[0x28] = 0x00;                           // Bend LFO Amp Depth
}

MultiPartUpdateResult MultiPartState::applyParameterChange(
    std::uint8_t offset, const std::uint8_t* data, std::size_t dataSize) noexcept {
    if (offset > kLastMultiPartOffset || offset == kDetuneSecondByte)
        return {MultiPartUpdateStatus::InvalidParameter, 0xff, offset, 0};
    if (data == nullptr)
        return {MultiPartUpdateStatus::InvalidLength, 0xff, offset, 0};

    const std::size_t expectedSize = (offset == kDetuneOffset) ? 2U : 1U;
    if (dataSize != expectedSize)
        return {MultiPartUpdateStatus::InvalidLength, 0xff, offset, 0};

    for (std::size_t i = 0; i < dataSize; ++i) {
        const auto parameterOffset = static_cast<std::uint8_t>(offset + i);
        if (parameterOffset > kLastMultiPartOffset ||
            !validValue(parameterOffset, data[i]))
            return {MultiPartUpdateStatus::InvalidValue, 0xff, offset, 0};
    }

    std::copy(data, data + dataSize, raw_.begin() + offset);
    return {MultiPartUpdateStatus::Applied, 0xff, offset,
            static_cast<std::uint8_t>(dataSize)};
}

MultiPartUpdateResult MultiPartState::replaceFromBulkData(
    const std::uint8_t* data, std::size_t dataSize) noexcept {
    if (data == nullptr || dataSize != rawSize)
        return {MultiPartUpdateStatus::InvalidLength, 0xff, 0x00, 0};
    for (std::size_t i = 0; i < rawSize; ++i) {
        if (!validValue(static_cast<std::uint8_t>(i), data[i]))
            return {MultiPartUpdateStatus::InvalidValue, 0xff,
                    static_cast<std::uint8_t>(i), 0};
    }
    std::copy(data, data + rawSize, raw_.begin());
    return {MultiPartUpdateStatus::Applied, 0xff, 0x00,
            static_cast<std::uint8_t>(rawSize)};
}


bool MultiPartState::centeredOffset(std::uint8_t offset, int& value) const noexcept {
    switch (offset) {
    case 0x08: case 0x15: case 0x16: case 0x17:
    case 0x18: case 0x19: case 0x1a: case 0x1b: case 0x1c:
    case 0x1d: case 0x1e: case 0x1f:
    case 0x23: case 0x24: case 0x25:
        value = static_cast<int>(raw_[offset]) - 0x40;
        return true;
    default:
        return false;
    }
}

MultiModeState::MultiModeState() noexcept {
    resetToDataListDefaults();
}

void MultiModeState::resetToDataListDefaults() noexcept {
    for (std::size_t i = 0; i < parts_.size(); ++i)
        parts_[i].resetToDataListDefaults(static_cast<std::uint8_t>(i));
}

MultiPartUpdateResult MultiModeState::applyXgParameterChange(
    const SysExMessage& message) noexcept {
    const auto& bytes = message.bytes;
    if (bytes.size() < 9 || bytes.front() != 0xf0 || bytes.back() != 0xf7 ||
        bytes[1] != 0x43 || bytes[3] != kXgModelId ||
        (bytes[2] & 0xf0) != 0x10)
        return {MultiPartUpdateStatus::NotXgParameterChange, 0xff, 0xff, 0};

    // XG System On: address 00 00 7E, data 00 resets the Multi state.
    if (bytes[4] == 0x00 && bytes[5] == 0x00 && bytes[6] == 0x7e) {
        if (bytes.size() != 9 || bytes[7] != 0x00)
            return {MultiPartUpdateStatus::InvalidLength, 0xff, 0x7e, 0};
        resetToDataListDefaults();
        return {MultiPartUpdateStatus::Applied, 0xff, 0x7e, 1};
    }

    if (bytes[4] != kMultiPartAddressHigh)
        return {MultiPartUpdateStatus::UnsupportedAddress, 0xff, bytes[6], 0};

    const auto partIndex = bytes[5];
    if (partIndex >= partCount)
        return {MultiPartUpdateStatus::InvalidPart, partIndex, bytes[6], 0};

    const auto offset = bytes[6];
    const std::size_t dataSize = bytes.size() - 8U;
    const auto updated = parts_[partIndex].applyParameterChange(
        offset, bytes.data() + 7, dataSize);
    return {updated.status, partIndex, offset, updated.bytesWritten};
}

MultiPartUpdateResult MultiModeState::applyXgBulkDump(
    const SysExMessage& message) noexcept {
    const auto& bytes = message.bytes;
    if (bytes.size() < 11 || bytes.front() != 0xf0 || bytes.back() != 0xf7 ||
        bytes[1] != 0x43 || bytes[3] != kXgModelId ||
        (bytes[2] & 0xf0) != 0x00)
        return {MultiPartUpdateStatus::NotXgBulkDump, 0xff, 0xff, 0};

    const std::size_t dataSize =
        (static_cast<std::size_t>(bytes[4]) << 7) | bytes[5];
    if (dataSize != MultiPartState::rawSize ||
        bytes.size() != dataSize + 11U)
        return {MultiPartUpdateStatus::InvalidLength, 0xff, bytes[8], 0};

    if (bytes[6] != kMultiPartAddressHigh || bytes[8] != 0x00)
        return {MultiPartUpdateStatus::UnsupportedAddress, 0xff, bytes[8], 0};

    for (std::size_t i = 4; i <= 9U + dataSize; ++i) {
        if (bytes[i] > 0x7f)
            return {MultiPartUpdateStatus::InvalidValue, 0xff, bytes[8], 0};
    }

    const auto partIndex = bytes[7];
    if (partIndex >= partCount)
        return {MultiPartUpdateStatus::InvalidPart, partIndex, 0x00, 0};

    // Yamaha XG checksum: Byte Count + Start Address + Data + Checksum == 0 mod 128.
    std::uint32_t sum = 0;
    for (std::size_t i = 4; i <= 9U + dataSize; ++i)
        sum += bytes[i];
    if ((sum & 0x7fU) != 0)
        return {MultiPartUpdateStatus::InvalidChecksum, partIndex, 0x00, 0};

    const auto updated = parts_[partIndex].replaceFromBulkData(
        bytes.data() + 9, dataSize);
    return {updated.status, partIndex, 0x00, updated.bytesWritten};
}

const MultiPartState* MultiModeState::findPart(std::size_t index) const noexcept {
    return index < parts_.size() ? &parts_[index] : nullptr;
}

MultiPartState* MultiModeState::findPart(std::size_t index) noexcept {
    return index < parts_.size() ? &parts_[index] : nullptr;
}

} // namespace cs1x
