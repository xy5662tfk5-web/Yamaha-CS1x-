#pragma once

#include "cs1x/multi.hpp"
#include "cs1x/performance.hpp"
#include "cs1x/swp00_midi_event_queue.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace cs1x {

class Swp00VoiceDispatcher;

enum class Cs1xPanelMode : std::uint8_t {
    Performance,
    Multi,
    Utility
};

enum class Cs1xPanelKnob : std::uint8_t {
    OutputVolume,
    Attack,
    Release,
    Assign1,
    Cutoff,
    Resonance,
    Assign2
};

enum class Cs1xPanelStatus : std::uint8_t {
    Applied,
    InvalidValue,
    InvalidSelection,
    UnsupportedMode,
    UnsupportedAssignment,
    SceneLocked,
    UnknownControl
};

struct Cs1xPanelEditSnapshot {
    std::uint8_t mode{};
    std::uint8_t selectedLayer{};
    std::uint8_t selectedPart{};
    std::uint8_t parameterOffset{19};
    std::uint8_t parameterValue{0x40};
};
enum class Cs1xPanelEditCommand : std::uint8_t {
    SelectParameter = 0, EncoderUp = 1, EncoderDown = 2, SelectLayer = 3
};
struct Cs1xPanelEditCommandMessage {
    std::uint8_t command{};
    std::uint8_t value{};
    std::uint16_t reserved{};
};
inline constexpr std::uint32_t kAudioUnitPanelEditStateProperty = 0x50454453U;
inline constexpr std::uint32_t kAudioUnitPanelEditCommandProperty = 0x50454443U;

struct Cs1xPanelSnapshot {
    Cs1xPanelMode mode{Cs1xPanelMode::Performance};
    Cs1xPanelMode audioMode{Cs1xPanelMode::Performance};
    std::uint8_t midiChannel{};
    std::uint8_t selectedLayer{};
    std::uint8_t selectedPart{};
    std::uint8_t masterVolume{127};
    float outputGain{1.0f};
    std::uint8_t activeScene{0xff}; // 0/1, 0xff means neither Scene is active
    std::string performanceName;
    std::array<std::uint8_t, 6> knobValues{};
    std::uint8_t assign1Parameter{};
    std::array<std::array<std::uint8_t, 2>, 4> assign2Parameters{};
    std::array<std::uint8_t, 4> assign2Sensitivity{};
    std::uint8_t performanceLevel{};
    std::uint8_t selectedLayerVolume{};
    std::uint8_t selectedPartVolume{};
    std::uint8_t selectedPartPan{};
    bool assign1Supported{true};
    bool assign2Supported{true};
    bool sceneLocked{};
    std::uint8_t sceneMorphValue{};
};

// UI-to-core adapter. It owns no DSP state: edits are applied to the existing
// DecodedPerformance/MultiModeState models, and timestamped key/MIDI events are
// inserted into the existing SWP00 queue. The host renders that queue using
// renderSwp00MidiBlock() or renderSwp00MultiPartMidiBlock().
class Cs1xPanelBinding {
public:
    Cs1xPanelBinding(DecodedPerformance& performance,
                     MultiModeState& multi) noexcept;

    Cs1xPanelMode mode() const noexcept { return mode_; }
    bool sceneLocked() const noexcept { return sceneLocked_; }
    Cs1xPanelEditSnapshot editSnapshot() const noexcept;
    // Last active sound engine. Utility is a panel page, not a third voice engine.
    Cs1xPanelMode audioMode() const noexcept {
        return audioMode_.load(std::memory_order_acquire);
    }
    // Attach once the voice dispatcher and verified calibration tables exist.
    // The dispatcher must outlive this binding.
    void attachVoiceDispatcher(Swp00VoiceDispatcher* dispatcher) noexcept;
    Cs1xPanelStatus handleControl(std::string_view control,
                                  std::uint8_t value) noexcept;
    void setMode(Cs1xPanelMode mode) noexcept;
    bool selectLayer(std::uint8_t layer) noexcept;
    bool selectPart(std::uint8_t part) noexcept;
    Cs1xPanelStatus selectDataParameter(std::uint8_t offset) noexcept;
    Cs1xPanelStatus adjustSelectedDataParameter(int delta) noexcept;
    bool setMidiChannel(std::uint8_t channel) noexcept;

    Cs1xPanelStatus setKnob(Cs1xPanelKnob knob,
                            std::uint8_t value) noexcept;
    Cs1xPanelStatus recallScene(std::uint8_t scene) noexcept;
    Cs1xPanelStatus storeScene(std::uint8_t scene) noexcept;
    Cs1xPanelStatus setSceneMorph(std::uint8_t value) noexcept;
    void clearSceneSelection() noexcept;

    // Data List layer parameter byte offset (00..28). Values retain the
    // original Yamaha 7-bit encoding; Note Shift/Detune ranges are validated.
    Cs1xPanelStatus setPerformanceLayerParameter(
        std::uint8_t layer, std::uint8_t offset,
        std::uint8_t value) noexcept;

    // XG Multi Part Data List 1-5/1-6 offset. The core performs the full
    // parameter-specific validation and updates the selected Part in place.
    MultiPartUpdateResult setMultiPartParameter(
        std::uint8_t offset, std::uint8_t value) noexcept;

    void refreshPerformanceBase() noexcept;
    Cs1xPanelSnapshot snapshot() const;

    std::uint8_t masterVolume() const noexcept { return masterVolume_; }
    float outputGain() const noexcept;
    void applyOutputGain(float* left, float* right,
                         std::size_t frames) const noexcept;

    bool queuePanelNote(Swp00MidiEventQueue& queue, std::uint64_t frame,
                        std::uint8_t note, bool pressed, std::uint8_t velocity,
                        const std::array<std::uint8_t, 4>& releaseSpeedByLayer,
                        const std::array<std::uint8_t, 16>& releaseSpeedByPart) const noexcept;
    bool queuePanelPitchBend(Swp00MidiEventQueue& queue, std::uint64_t frame,
                             std::uint16_t value14) const noexcept;
    bool queuePanelModulation(Swp00MidiEventQueue& queue, std::uint64_t frame,
                              std::uint8_t value) const noexcept;
    // Queue UI edits for application by the audio-thread block renderer.
    // The producer must be the sole SPSC writer when using the ingress queue.
    bool queuePanelControl(Swp00MidiEventQueue& queue, std::uint64_t frame,
                           std::string_view control, std::uint8_t value) const noexcept;
    bool queuePanelControl(Swp00MidiEventSpscQueue& queue, std::uint64_t frame,
                           std::string_view control, std::uint8_t value) const noexcept;
    bool queuePanelNote(Swp00MidiEventSpscQueue& queue, std::uint64_t frame,
                        std::uint8_t note, bool pressed, std::uint8_t velocity,
                        const std::array<std::uint8_t, 4>& releaseSpeedByLayer,
                        const std::array<std::uint8_t, 16>& releaseSpeedByPart) const noexcept;
    bool queuePanelPitchBend(Swp00MidiEventSpscQueue& queue, std::uint64_t frame,
                             std::uint16_t value14) const noexcept;
    bool queuePanelModulation(Swp00MidiEventSpscQueue& queue, std::uint64_t frame,
                              std::uint8_t value) const noexcept;
    bool queueNoteOn(Swp00MidiEventSpscQueue& queue, std::uint64_t frame,
                     std::uint8_t note, std::uint8_t velocity,
                     const std::array<std::uint8_t, 4>& releaseSpeedByLayer,
                     const std::array<std::uint8_t, 16>& releaseSpeedByPart) const noexcept;
    bool queueNoteOff(Swp00MidiEventSpscQueue& queue, std::uint64_t frame,
                      std::uint8_t note,
                      const std::array<std::uint8_t, 4>& releaseSpeedByLayer,
                      const std::array<std::uint8_t, 16>& releaseSpeedByPart) const noexcept;
    bool queueControlChange(Swp00MidiEventSpscQueue& queue, std::uint64_t frame,
                            std::uint8_t controller,
                            std::uint8_t value) const noexcept;
    bool queuePitchBend(Swp00MidiEventSpscQueue& queue, std::uint64_t frame,
                        std::uint8_t lsb, std::uint8_t msb) const noexcept;
    bool queueChannelAftertouch(Swp00MidiEventSpscQueue& queue, std::uint64_t frame,
                                std::uint8_t pressure) const noexcept;
    bool queueKeyAftertouch(Swp00MidiEventSpscQueue& queue, std::uint64_t frame,
                            std::uint8_t note,
                            std::uint8_t pressure) const noexcept;
    bool queueProgramChange(Swp00MidiEventSpscQueue& queue, std::uint64_t frame,
                            std::uint8_t program) const noexcept;
    bool queueNoteOn(Swp00MidiEventQueue& queue, std::uint64_t frame,
                     std::uint8_t note, std::uint8_t velocity,
                     const std::array<std::uint8_t, 4>& releaseSpeedByLayer,
                     const std::array<std::uint8_t, 16>& releaseSpeedByPart) const noexcept;
    bool queueNoteOff(Swp00MidiEventQueue& queue, std::uint64_t frame,
                      std::uint8_t note,
                      const std::array<std::uint8_t, 4>& releaseSpeedByLayer,
                      const std::array<std::uint8_t, 16>& releaseSpeedByPart) const noexcept;
    bool queueControlChange(Swp00MidiEventQueue& queue, std::uint64_t frame,
                            std::uint8_t controller,
                            std::uint8_t value) const noexcept;
    bool queuePitchBend(Swp00MidiEventQueue& queue, std::uint64_t frame,
                        std::uint8_t lsb, std::uint8_t msb) const noexcept;
    bool queueChannelAftertouch(Swp00MidiEventQueue& queue, std::uint64_t frame,
                                std::uint8_t pressure) const noexcept;
    bool queueKeyAftertouch(Swp00MidiEventQueue& queue, std::uint64_t frame,
                            std::uint8_t note,
                            std::uint8_t pressure) const noexcept;
    bool queueProgramChange(Swp00MidiEventQueue& queue, std::uint64_t frame,
                            std::uint8_t program) const noexcept;

private:
    static std::uint8_t clamp7(int value) noexcept;
    static int centered(std::uint8_t value) noexcept;
    static std::uint8_t layerFieldValue(const PerformanceLayer& layer,
                                         std::uint8_t offset) noexcept;
    static void setLayerValue(PerformanceLayer& layer,
                              std::uint8_t offset,
                              std::uint8_t value,
                              bool updateRaw) noexcept;
    static bool applyAssign2Value(PerformanceLayer& layer,
                                  std::uint8_t parameter,
                                  int delta) noexcept;
    static bool applyAssign1Value(PerformanceCommon& common,
                                  std::array<PerformanceLayer, 4>& layers,
                                  std::uint8_t parameter,
                                  std::uint8_t value) noexcept;

    template <typename Queue>
    bool submitPanelEvent(Queue& queue, Swp00ScheduledMidiEvent event) const noexcept {
        event.midiChannel = midiChannel_;
        return queue.enqueue(event);
    }

    void rebuildPerformance() noexcept;
    void refreshActivePerformanceVoices() noexcept;

    DecodedPerformance& performance_;
    MultiModeState& multi_;
    Swp00VoiceDispatcher* voiceDispatcher_{};
    PerformanceCommon baseCommon_{};
    std::array<PerformanceLayer, 4> baseLayers_{};
    std::array<std::uint8_t, 6> knobValues_{};
    Cs1xPanelMode mode_{Cs1xPanelMode::Performance};
    std::atomic<Cs1xPanelMode> audioMode_{Cs1xPanelMode::Performance};
    std::uint8_t midiChannel_{};
    std::uint8_t selectedLayer_{};
    std::uint8_t selectedPart_{};
    std::uint8_t masterVolume_{127};
    std::uint8_t activeScene_{0xff};
    std::uint8_t sceneMorphValue_{};
    bool sceneLocked_{};
    bool assign1Supported_{true};
    bool assign2Supported_{true};
    std::atomic<Cs1xPanelMode> panelModeForUi_{Cs1xPanelMode::Performance};
    std::atomic<std::uint8_t> selectedDataParameterOffset_{19};
    std::atomic<std::uint8_t> selectedDataParameterValue_{0x40};
    std::atomic<std::uint8_t> selectedLayerForUi_{0};
    std::atomic<std::uint8_t> selectedPartForUi_{0};
};

} // namespace cs1x
