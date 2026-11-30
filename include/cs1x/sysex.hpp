#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace cs1x {
struct SysExMessage {
    std::vector<std::uint8_t> bytes;
    std::size_t streamOffset{};
    bool isYamaha() const noexcept;
    bool isCs1x() const noexcept;
    bool hasValidCs1xChecksum() const noexcept;
    std::uint8_t command() const noexcept;
    std::uint8_t address() const noexcept;
    std::uint8_t index() const noexcept;
};
struct Performance {
    std::uint8_t slot{};
    std::uint8_t addressPage{};
    std::array<std::uint8_t,8> rawName{};
    std::string displayName;
    std::array<SysExMessage,7> messages;
    std::size_t byteSize{};
    bool checksumValid{};
    std::vector<std::uint8_t> toBytes() const;
};
struct PerformanceBank {
    std::vector<SysExMessage> prefixMessages;
    std::vector<Performance> performances;
    std::vector<SysExMessage> trailingMessages;
    bool complete{};
    std::size_t checksumFailures{};
    std::vector<std::uint8_t> toBytes() const;
};
std::vector<SysExMessage> splitSysEx(const std::vector<std::uint8_t>& bytes);
bool parsePerformance(const std::vector<SysExMessage>& messages, Performance& performance,
                      bool requireValidChecksums = true);
PerformanceBank parsePerformanceBank(const std::vector<SysExMessage>& messages,
                                     bool requireValidChecksums = true);
} // namespace cs1x
