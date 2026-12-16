#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace cs1x {

// Lock-free MIDI note activity for the visual 61-key keyboard. One bit per
// MIDI channel is retained for each note, so overlapping unisons on different
// channels do not release the visible key until every channel sends Note Off.
// The UI reads snapshots from the non-audio thread; the audio/MIDI paths only
// perform bounded atomic bit operations.
class MidiKeyboardState {
public:
    static constexpr std::size_t kNoteCount = 128;
    static constexpr std::size_t kChannelCount = 16;

    void noteOn(std::uint8_t channel, std::uint8_t note,
                std::uint8_t velocity) noexcept {
        if (velocity == 0) {
            noteOff(channel, note);
            return;
        }
        if (channel >= kChannelCount || note >= kNoteCount) return;
        const auto channelBit = static_cast<std::uint16_t>(1U << channel);
        channelsByNote_[note].fetch_or(channelBit, std::memory_order_release);
    }

    void noteOff(std::uint8_t channel, std::uint8_t note) noexcept {
        if (channel >= kChannelCount || note >= kNoteCount) return;
        const auto channelBit = static_cast<std::uint16_t>(1U << channel);
        channelsByNote_[note].fetch_and(
            static_cast<std::uint16_t>(~channelBit), std::memory_order_release);
    }

    void allNotesOff(std::uint8_t channel) noexcept {
        if (channel >= kChannelCount) return;
        const auto keepMask = static_cast<std::uint16_t>(
            ~(static_cast<std::uint16_t>(1U << channel)));
        for (auto& channels : channelsByNote_)
            channels.fetch_and(keepMask, std::memory_order_release);
    }

    void clearAll() noexcept {
        for (auto& channels : channelsByNote_)
            channels.store(0, std::memory_order_release);
    }

    bool isActive(std::uint8_t note) const noexcept {
        return note < kNoteCount &&
            channelsByNote_[note].load(std::memory_order_acquire) != 0;
    }

    std::array<std::uint8_t, kNoteCount> snapshot() const noexcept {
        std::array<std::uint8_t, kNoteCount> result{};
        for (std::size_t note = 0; note < kNoteCount; ++note)
            result[note] = channelsByNote_[note].load(
                std::memory_order_acquire) != 0 ? 1U : 0U;
        return result;
    }

    std::array<std::uint64_t, 2> snapshotBits() const noexcept {
        std::array<std::uint64_t, 2> result{};
        for (std::size_t note = 0; note < kNoteCount; ++note) {
            if (channelsByNote_[note].load(std::memory_order_acquire) != 0)
                result[note / 64U] |= (std::uint64_t{1} << (note % 64U));
        }
        return result;
    }

private:
    std::array<std::atomic<std::uint16_t>, kNoteCount> channelsByNote_{};
};

// Private AU property used by the Cocoa editor to poll the 128-note activity
// bitmap without adding host-automatable parameters or locking the render
// callback. The property payload is two 64-bit words.
inline constexpr std::uint32_t kAudioUnitKeyboardStateProperty = 0x4B595354U; // 'KYST'
struct AudioUnitKeyboardStateSnapshot {
    std::uint64_t noteBits[2]{};
};

} // namespace cs1x
