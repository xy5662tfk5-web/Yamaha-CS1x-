#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace cs1x {

// A normalized MIDI 1.0 channel-voice message. One-data-byte messages use
// data2 == 0 so host adapters can forward every channel message uniformly.
struct Midi1ChannelMessage {
    std::uint8_t status{};
    std::uint8_t data1{};
    std::uint8_t data2{};
};

// Allocation-free MIDI 1.0 byte-stream parser for CoreMIDI packet data.
// State persists across consume() calls, allowing running status, partial
// channel messages and SysEx messages to span packet boundaries. System
// real-time bytes (0xF8..0xFF) are ignored without disturbing running status.
class Midi1ByteStreamParser {
public:
    template <typename Emit>
    void consume(const std::uint8_t* bytes, std::size_t length, Emit&& emit) {
        if (bytes == nullptr) return;

        for (std::size_t i = 0; i < length; ++i) {
            const std::uint8_t byte = bytes[i];

            // Real-time messages may be interleaved anywhere and do not
            // cancel channel running status or an in-progress SysEx message.
            if (byte >= 0xF8) continue;

            if (inSysEx_) {
                if (byte == 0xF7) {
                    inSysEx_ = false;
                    continue;
                }
                if (byte < 0x80) continue;
                // Recover from a malformed unterminated SysEx if a new
                // non-real-time status byte arrives.
                inSysEx_ = false;
            }

            if ((byte & 0x80U) != 0) {
                dataCount_ = 0;
                systemCommonRemaining_ = 0;

                if (byte <= 0xEF) {
                    runningStatus_ = byte;
                    expectedDataBytes_ = channelDataLength(byte);
                    continue;
                }

                // System Common cancels running status; SysEx is retained
                // across packets until EOX (0xF7).
                runningStatus_ = 0;
                expectedDataBytes_ = 0;
                if (byte == 0xF0) {
                    inSysEx_ = true;
                } else if (byte == 0xF1 || byte == 0xF3) {
                    systemCommonRemaining_ = 1;
                } else if (byte == 0xF2) {
                    systemCommonRemaining_ = 2;
                }
                continue;
            }

            if (systemCommonRemaining_ != 0) {
                --systemCommonRemaining_;
                continue;
            }
            if (runningStatus_ == 0 || expectedDataBytes_ == 0) continue;

            data_[dataCount_++] = byte;
            if (dataCount_ == expectedDataBytes_) {
                const auto status = runningStatus_;
                const auto data1 = data_[0];
                const auto data2 = expectedDataBytes_ == 2 ? data_[1] : 0;
                dataCount_ = 0;
                emit(status, data1, data2);
            }
        }
    }

    void reset() noexcept {
        runningStatus_ = 0;
        expectedDataBytes_ = 0;
        dataCount_ = 0;
        systemCommonRemaining_ = 0;
        inSysEx_ = false;
        data_.fill(0);
    }

    std::uint8_t runningStatus() const noexcept { return runningStatus_; }
    bool inSysEx() const noexcept { return inSysEx_; }

private:
    static constexpr std::uint8_t channelDataLength(std::uint8_t status) noexcept {
        const auto command = static_cast<std::uint8_t>(status & 0xF0U);
        return (command == 0xC0U || command == 0xD0U) ? 1U : 2U;
    }

    std::uint8_t runningStatus_{};
    std::uint8_t expectedDataBytes_{};
    std::uint8_t dataCount_{};
    std::uint8_t systemCommonRemaining_{};
    bool inSysEx_{};
    std::array<std::uint8_t, 2> data_{};
};

} // namespace cs1x
