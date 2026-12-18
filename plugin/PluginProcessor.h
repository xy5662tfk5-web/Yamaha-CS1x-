#pragma once

#include "cs1x/swp00.hpp"
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include <cstdint>

class CS1xAudioProcessor final : public juce::AudioProcessor {
public:
    CS1xAudioProcessor();
    ~CS1xAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>& buffer,
                      juce::MidiBuffer& midiMessages) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override;
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.15; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Research Core"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destinationData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getParameterState() noexcept {
        return parameters_;
    }
    bool isDiagnosticSineEnabled() const noexcept;
    int getLastMidiNote() const noexcept { return lastMidiNote_.load(); }
    std::uint64_t getMidiEventCount() const noexcept { return midiEventCount_.load(); }
    int getActiveDiagnosticVoices() const noexcept { return activeVoiceCount_.load(); }
    bool isSwp00CoreLinked() const noexcept { return swp00CoreLinked_; }
    bool hasWaveRomLoaded() const noexcept { return swpCore_.has_wave_rom(); }
    double getHostSampleRate() const noexcept { return hostSampleRate_; }

private:
    struct DiagnosticVoice {
        bool active{};
        bool releasing{};
        std::uint8_t channel{};
        std::uint8_t note{};
        double phase{};
        double phaseIncrement{};
        float level{};
        float releaseStartLevel{};
        int releaseSamplesRemaining{};
        int releaseTotalSamples{};
        std::uint64_t age{};
    };

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void handleMidiMessage(const juce::MidiMessage& message,
                           bool diagnosticEnabled) noexcept;
    void startDiagnosticVoice(int channel, int note, float velocity) noexcept;
    void releaseDiagnosticVoice(int channel, int note) noexcept;
    void releaseAllDiagnosticVoices(int channel) noexcept;
    void renderDiagnosticRange(juce::AudioBuffer<float>& buffer,
                               int startSample, int endSample) noexcept;
    void updateActiveVoiceCount() noexcept;

    static constexpr std::size_t kDiagnosticVoiceCount = 32;
    std::array<DiagnosticVoice, kDiagnosticVoiceCount> diagnosticVoices_{};
    std::uint64_t nextVoiceAge_{};

    // Native SWP00 DSP source is linked. Authentic CS1x playback remains
    // unavailable until verified Wave ROM, bus windows, AWM2 zones and
    // measured voice-register profiles are supplied.
    cs1x::Swp00 swpCore_;
    const bool swp00CoreLinked_{true};

    juce::AudioProcessorValueTreeState parameters_;
    std::atomic<float>* diagnosticSineParameter_{};
    double hostSampleRate_{44100.0};
    std::atomic<int> lastMidiNote_{-1};
    std::atomic<int> activeVoiceCount_{0};
    std::atomic<std::uint64_t> midiEventCount_{0};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CS1xAudioProcessor)
};
