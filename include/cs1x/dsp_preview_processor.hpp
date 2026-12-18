#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace cs1x {

// Explicitly separate audition effects from the SWP00's native MEG.
// These algorithms run after the SWP00 stereo output and are not Yamaha
// coefficient images, not QS300 firmware output and not CS1x factory data.
enum class DspPreviewPreset : std::uint8_t {
    Off = 0,
    Room = 1,
    Hall = 2,
    HallChorus = 3,
    Chorus = 4
};

DspPreviewPreset parseDspPreviewPreset(std::string_view value) noexcept;
std::string_view dspPreviewPresetName(DspPreviewPreset preset) noexcept;

class DspPreviewProcessor {
public:
    static constexpr std::uint32_t sampleRate = 44100;

    DspPreviewProcessor() noexcept = default;

    // Safe to call outside or during rendering. The audio thread adopts the
    // new preset at the next block boundary and clears its delay state there.
    void configure(DspPreviewPreset preset, std::uint8_t wetPercent = 28) noexcept;

    DspPreviewPreset preset() const noexcept {
        return static_cast<DspPreviewPreset>(
            requestedPreset_.load(std::memory_order_acquire));
    }
    std::uint8_t wetPercent() const noexcept {
        return requestedWet_.load(std::memory_order_acquire);
    }
    bool enabled() const noexcept { return preset() != DspPreviewPreset::Off; }

    // In-place stereo float processing. No allocation, locks or file access.
    void processInterleaved(float* stereo, std::size_t frames) noexcept;
    void reset() noexcept;

private:
    static constexpr std::size_t combCapacity = 2048;
    static constexpr std::size_t allpassCapacity = 1024;
    static constexpr std::size_t chorusCapacity = 4096;

    struct Comb {
        std::array<float, combCapacity> buffer{};
        std::size_t length{1};
        std::size_t cursor{};
        float feedback{0.72f};
        float damping{0.18f};
        float filterState{};

        void configure(std::size_t delay, float feedbackValue,
                       float dampingValue) noexcept;
        void reset() noexcept;
        float process(float input) noexcept;
    };

    struct Allpass {
        std::array<float, allpassCapacity> buffer{};
        std::size_t length{1};
        std::size_t cursor{};
        float feedback{0.5f};

        void configure(std::size_t delay, float feedbackValue) noexcept;
        void reset() noexcept;
        float process(float input) noexcept;
    };

    struct ChorusLine {
        std::array<float, chorusCapacity> buffer{};
        std::size_t cursor{};
        double phase{};

        void reset() noexcept;
        float process(float input, double phaseOffset) noexcept;
    };

    struct ReverbChannel {
        std::array<Comb, 4> combs{};
        std::array<Allpass, 2> allpasses{};

        void configure(bool hall, bool right) noexcept;
        void reset() noexcept;
        float process(float input) noexcept;
    };

    void adoptRequestedPreset() noexcept;
    float chorusSample(std::size_t channel, float input) noexcept;

    std::array<ReverbChannel, 2> reverb_{};
    std::array<ChorusLine, 2> chorus_{};
    std::atomic<std::uint8_t> requestedPreset_{
        static_cast<std::uint8_t>(DspPreviewPreset::Off)};
    std::atomic<std::uint8_t> requestedWet_{28};
    DspPreviewPreset activePreset_{DspPreviewPreset::Off};
    float activeWet_{0.28f};
    bool initialized_{};
};

} // namespace cs1x
