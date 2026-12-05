#pragma once

#include "cs1x/awm2_sample_map.hpp"
#include "cs1x/awm2_voice_map.hpp"
#include "cs1x/cs1x_wave_rom_set.hpp"
#include "cs1x/panel_binding.hpp"
#include "cs1x/performance.hpp"
#include "cs1x/swp00.hpp"
#include "cs1x/swp00_audio_host.hpp"
#include "cs1x/swp00_voice_dispatcher.hpp"
#include "cs1x/swp00_wave_bus_map.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace cs1x {

// A user-owned, evidence-tagged runtime package. No ROM, bus window, sample,
// voice zone, pitch word, SWP00 register profile or release curve is invented
// by this loader. See docs/CS1X_RUNTIME_BUNDLE.md for the on-disk format.
// Uses CS1X_RUNTIME_BUNDLE when set; otherwise points to the standard
// per-user Application Support directory.
std::string defaultCs1xRuntimeBundleDirectory();

class Cs1xRuntimeSession {
public:
    Cs1xRuntimeSession();
    ~Cs1xRuntimeSession();

    Cs1xRuntimeSession(const Cs1xRuntimeSession&) = delete;
    Cs1xRuntimeSession& operator=(const Cs1xRuntimeSession&) = delete;

    // Loads and validates an entire package before replacing the live SWP00
    // ROM view and voice tables. Hypothesis-only evidence is refused unless
    // allowHypothesis is explicitly true (intended for isolated tests only).
    bool loadBundleDirectory(const std::string& directory,
                             bool allowHypothesis = false,
                             std::string* error = nullptr);

    bool ready() const noexcept { return ready_; }

    // A complete 128-slot Performance bank may be supplied as performance=
    // in runtime.ini. MIDI Program Change selects a compatible slot. The
    // request is atomic and is applied at the next audio-block boundary.
    bool hasPerformanceBank() const noexcept { return performanceBankLoaded_; }
    bool isPerformanceSlotAvailable(std::uint8_t slot) const noexcept {
        return performanceBankLoaded_ && slot < 128 &&
               performanceSlotAvailable_[slot];
    }
    std::int16_t currentPerformanceSlot() const noexcept {
        return currentPerformanceSlot_.load(std::memory_order_acquire);
    }
    bool requestPerformanceProgramChange(std::uint8_t program) noexcept;

    Swp00HostInputStatus enqueueMidi(
        std::uint8_t status,
        std::uint8_t data1,
        std::uint8_t data2) noexcept;

    Swp00HostInputStatus enqueueMidiAtFrameOffset(
        std::uint8_t status,
        std::uint8_t data1,
        std::uint8_t data2,
        std::uint32_t frameOffset) noexcept;

    Swp00HostInputStatus enqueueMidiAtFrameOffsetNonBlocking(
        std::uint8_t status,
        std::uint8_t data1,
        std::uint8_t data2,
        std::uint32_t frameOffset) noexcept;

    Swp00HostInputStatus enqueuePanelControl(
        const char* control, std::uint8_t value) noexcept;

    Swp00HostInputStatus enqueuePanelControlAtFrameOffset(
        const char* control, std::uint8_t value,
        std::uint32_t frameOffset) noexcept;
    Swp00HostInputStatus enqueuePanelControlAtFrameOffsetNonBlocking(
        const char* control, std::uint8_t value,
        std::uint32_t frameOffset) noexcept;

    Swp00MidiBlockResult renderInterleaved(
        float* output,
        std::size_t frameCount) noexcept;

private:
    Cs1xWaveRomSet roms_;
    Swp00 swp_;
    Swp00WaveBusMap busMap_;
    Awm2SampleMap samples_;
    Awm2VoiceMap voices_;
    DecodedPerformance performance_{};
    MultiModeState multi_{};
    Cs1xPanelBinding panel_;
    Swp00VoiceDispatcher dispatcher_;
    std::array<std::uint8_t, 4> releaseByLayer_{};
    std::array<std::uint8_t, 16> releaseByPart_{};
    std::array<DecodedPerformance, 128> bankPerformances_{};
    std::array<bool, 128> performanceSlotAvailable_{};
    std::atomic<std::int32_t> pendingPerformanceSlot_{-1};
    std::atomic<std::int16_t> currentPerformanceSlot_{-1};
    std::unique_ptr<Cs1xSwp00AudioHost> host_;
    bool performanceBankLoaded_{};
    bool ready_{};

    void applyPendingPerformanceSelection() noexcept;
};

} // namespace cs1x
