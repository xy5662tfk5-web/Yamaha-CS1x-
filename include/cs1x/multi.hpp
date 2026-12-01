#pragma once

#include "cs1x/sysex.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace cs1x {

enum class MultiPartUpdateStatus : std::uint8_t {
    Applied,
    NotXgParameterChange,
    UnsupportedAddress,
    InvalidPart,
    InvalidParameter,
    InvalidLength,
    InvalidValue,
    NotXgBulkDump,
    InvalidChecksum
};

struct MultiPartUpdateResult {
    MultiPartUpdateStatus status{MultiPartUpdateStatus::InvalidParameter};
    std::uint8_t partIndex{0xff};
    std::uint8_t parameterOffset{0xff};
    std::uint8_t bytesWritten{};
    constexpr bool applied() const noexcept {
        return status == MultiPartUpdateStatus::Applied;
    }
};

// Raw Data List 1-5 record for one XG Multi Part. The 0x29-byte payload is
// retained verbatim; only fields whose encodings are documented are decoded.
// No SWP00 register conversion occurs in this layer.
class MultiPartState {
public:
    static constexpr std::size_t rawSize = 0x29;

    MultiPartState() noexcept;
    void resetToDataListDefaults(std::uint8_t partIndex) noexcept;

    MultiPartUpdateResult applyParameterChange(
        std::uint8_t parameterOffset,
        const std::uint8_t* data,
        std::size_t dataSize) noexcept;
    MultiPartUpdateResult replaceFromBulkData(
        const std::uint8_t* data, std::size_t dataSize) noexcept;

    const std::array<std::uint8_t, rawSize>& raw() const noexcept { return raw_; }

    std::uint8_t bankMsb() const noexcept { return raw_[0x01]; }
    std::uint8_t bankLsb() const noexcept { return raw_[0x02]; }
    std::uint8_t programNumberRaw() const noexcept { return raw_[0x03]; }
    std::uint16_t programNumberOneBased() const noexcept {
        return static_cast<std::uint16_t>(raw_[0x03]) + 1U;
    }
    std::uint8_t receiveChannelRaw() const noexcept { return raw_[0x04]; }
    std::uint8_t partModeRaw() const noexcept { return raw_[0x07]; }
    std::uint8_t volume() const noexcept { return raw_[0x0b]; }
    std::uint8_t panRaw() const noexcept { return raw_[0x0e]; }
    std::uint8_t noteLimitLow() const noexcept { return raw_[0x0f]; }
    std::uint8_t noteLimitHigh() const noexcept { return raw_[0x10]; }

    // Returns raw-0x40 only for parameters that the Data List documents as
    // signed/centered around 0x40. False means the offset is not centered.
    bool centeredOffset(std::uint8_t parameterOffset, int& value) const noexcept;

private:
    std::array<std::uint8_t, rawSize> raw_{};
};

// 16-part XG Multi state. The XG Parameter Change wire format is
// F0 43 1n 4C aa bb cc data... F7. The Multi Part address family is 08 pp xx,
// where pp is the zero-based part number and xx is the Data List 1-5 offset.
class MultiModeState {
public:
    static constexpr std::size_t partCount = 16;

    MultiModeState() noexcept;
    void resetToDataListDefaults() noexcept;

    MultiPartUpdateResult applyXgParameterChange(const SysExMessage& message) noexcept;
    MultiPartUpdateResult applyXgBulkDump(const SysExMessage& message) noexcept;

    const MultiPartState* findPart(std::size_t index) const noexcept;
    MultiPartState* findPart(std::size_t index) noexcept;

private:
    std::array<MultiPartState, partCount> parts_{};
};

} // namespace cs1x
