#pragma once

#include "cs1x/awm2_sample_map.hpp"
#include "cs1x/awm2_voice_map.hpp"
#include "cs1x/cs1x_wave_rom_set.hpp"
#include "cs1x/dsp_preview_processor.hpp"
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
#include <vector>

namespace cs1x {

// A user-owned, evidence-tagged runtime package. No ROM, bus window, sample,
// voice zone, pitch word, SWP00 register profile or release curve is invented
// by this loader. See docs/CS1X_RUNTIME_BUNDLE.md for the on-disk format.
// Uses CS1X_RUNTIME_BUNDLE when set; otherwise points to the standard
// per-user Application Support directory.
std::string defaultCs1xRuntimeBundleDirectory();
std::string defaultCs1xPerformanceLibraryDirectory();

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

    // Import checksum-valid individual User Performance .syx/.sx files from
    // the per-user library. Imported records remain selectable even when the
    // current AWM2 map cannot yet render their voice selectors.
    bool loadPerformanceLibraryDirectory(const std::string& directory,
                                         std::string* error = nullptr);

    bool ready() const noexcept { return ready_; }
    // Physical Wave ROM inventory after loading. IC21 may be explicitly
    // absent (NO_DUMP); it is never silently represented by an all-0xFF file.
    std::array<WaveRomChipAudit, 2> waveRomAudit() const {
        return roms_.auditAll();
    }
    // Optional software DSP audition effects. This is a post-SWP00 preview
    // stage, not an authentic native SWP00 MEG coefficient image.
    void setDspPreview(DspPreviewPreset preset, std::uint8_t wetPercent = 28) noexcept {
        if (dspPreview_) dspPreview_->configure(preset, wetPercent);
    }
    DspPreviewPreset dspPreviewPreset() const noexcept {
        return dspPreview_ ? dspPreview_->preset() : DspPreviewPreset::Off;
    }
    std::uint8_t dspPreviewWetPercent() const noexcept {
        return dspPreview_ ? dspPreview_->wetPercent() : 0U;
    }

    // True when any loaded physical bus window, sample, voice zone or control
    // profile relies on unverified/hypothesis-only evidence. Hosts should
    // surface this prominently rather than presenting it as a verified CS1x.
    bool hasHypothesisOnlyData() const noexcept {
        for (const auto& window : busMap_.windows())
            if (window.evidence == WaveMapEvidence::Hypothesis) return true;
        for (const auto& sample : samples_.records())
            if (sample.evidence == WaveMapEvidence::Hypothesis) return true;
        for (const auto& zone : voices_.zones()) {
            if (zone.evidence == WaveMapEvidence::Hypothesis) return true;
            if (zone.swp00Controls &&
                zone.swp00Controls->evidence == WaveMapEvidence::Hypothesis)
                return true;
        }
        return false;
    }

    // A complete 128-slot Performance bank may be supplied as performance=
    // in runtime.ini. MIDI Program Change selects a compatible slot. The
    // request is atomic and is applied at the next audio-block boundary.
    bool hasPerformanceBank() const noexcept { return !performanceBanks_.empty(); }
    std::size_t performanceBankCount() const noexcept { return performanceBanks_.size(); }
    bool isPerformanceSlotPresent(std::size_t bankIndex,
                                  std::size_t slot) const noexcept;
    bool isPerformanceSlotAvailable(std::uint8_t slot) const noexcept;
    bool isPerformanceSlotAvailable(std::size_t bankIndex,
                                    std::size_t slot) const noexcept;
    std::string performancePresetName(std::size_t bankIndex,
                                      std::size_t slot) const;
    std::string performanceBankName(std::size_t bankIndex) const;
    std::int16_t currentPerformanceBankIndex() const noexcept {
        return currentPerformanceBankIndex_.load(std::memory_order_acquire);
    }
    std::int16_t currentPerformanceSlot() const noexcept {
        return currentPerformanceSlot_.load(std::memory_order_acquire);
    }
    bool hasPendingPerformanceSelection() const noexcept {
        return pendingPerformanceSelection_.load(std::memory_order_acquire) >= 0;
    }
    std::uint64_t stolenReleaseTailCount() const noexcept {
        return dispatcher_.stolenReleaseTailCount();
    }
    // Bank selection is an AU library extension: MIDI CC 0 value N selects
    // the Nth sorted bank in a Performance directory, then Program Change
    // selects slot 1..128 within that bank.
    bool requestPerformanceBankSelect(std::uint8_t bankIndex) noexcept;
    bool requestPerformanceProgramChange(std::uint8_t program) noexcept;
    bool requestPerformancePreset(std::size_t bankIndex,
                                  std::size_t slot) noexcept;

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
    Cs1xPanelEditSnapshot panelEditSnapshot() const noexcept {
        return panel_.editSnapshot();
    }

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
    std::unique_ptr<DspPreviewProcessor> dspPreview_;
    Swp00VoiceDispatcher dispatcher_;
    std::array<std::uint8_t, 4> releaseByLayer_{};
    std::array<std::uint8_t, 16> releaseByPart_{};
    struct RuntimePerformanceBank {
        std::string name;
        std::array<DecodedPerformance, 128> performances{};
        // slotPresent distinguishes a real imported Performance record from an
        // empty position in a sparse folder of individual .syx files.
        std::array<bool, 128> slotPresent{};
        std::array<bool, 128> slotAvailable{};
        std::int16_t firstPlayableSlot{-1};
    };
    std::vector<RuntimePerformanceBank> performanceBanks_;
    // One packed bank/slot request avoids an intermediate state if a host
    // Factory Preset selection races the audio callback.
    std::atomic<std::int32_t> pendingPerformanceSelection_{-1};
    std::atomic<std::int16_t> currentPerformanceBankIndex_{-1};
    std::atomic<std::int16_t> currentPerformanceSlot_{-1};
    std::unique_ptr<Cs1xSwp00AudioHost> host_;
    bool ready_{};

    void applyPendingPerformanceSelection() noexcept;
};

} // namespace cs1x
