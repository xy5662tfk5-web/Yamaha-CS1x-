#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr float kDiagnosticGain = 0.12f;
constexpr double kTwoPi = 6.283185307179586476925286766559;
constexpr double kReleaseSeconds = 0.12;
}

CS1xAudioProcessor::CS1xAudioProcessor()
    : juce::AudioProcessor(BusesProperties().withOutput(
          "Output", juce::AudioChannelSet::stereo(), true)),
      parameters_(*this, nullptr, "CS1X_STATE", createParameterLayout()) {
    diagnosticSineParameter_ = parameters_.getRawParameterValue("diagnosticSine");
}

juce::AudioProcessorValueTreeState::ParameterLayout
CS1xAudioProcessor::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"diagnosticSine", 1},
        "Diagnostic Sine",
        false));
    return layout;
}

void CS1xAudioProcessor::prepareToPlay(double sampleRate, int) {
    hostSampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    swpCore_.reset();
    for (auto& voice : diagnosticVoices_)
        voice = {};
    activeVoiceCount_.store(0);
    lastMidiNote_.store(-1);
}

void CS1xAudioProcessor::releaseResources() {
    for (auto& voice : diagnosticVoices_)
        voice = {};
    activeVoiceCount_.store(0);
}

bool CS1xAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto output = layouts.getMainOutputChannelSet();
    return layouts.getMainInputChannelSet().isDisabled() &&
           (output == juce::AudioChannelSet::mono() ||
            output == juce::AudioChannelSet::stereo());
}

const juce::String CS1xAudioProcessor::getName() const {
    return JucePlugin_Name;
}

bool CS1xAudioProcessor::isDiagnosticSineEnabled() const noexcept {
    return diagnosticSineParameter_ != nullptr &&
           diagnosticSineParameter_->load(std::memory_order_relaxed) >= 0.5f;
}

void CS1xAudioProcessor::processBlock(
    juce::AudioBuffer<float>& buffer,
    juce::MidiBuffer& midiMessages) {
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    const bool diagnosticEnabled = isDiagnosticSineEnabled();

    for (int channel = 0; channel < numChannels; ++channel)
        buffer.clear(channel, 0, numSamples);

    if (!diagnosticEnabled) {
        for (auto& voice : diagnosticVoices_)
            voice.active = false;
        activeVoiceCount_.store(0);
    }

    int renderedUntil = 0;
    for (const auto metadata : midiMessages) {
        const auto& message = metadata.getMessage();
        const int eventPosition = juce::jlimit(
            renderedUntil, numSamples, metadata.samplePosition);

        if (diagnosticEnabled && eventPosition > renderedUntil)
            renderDiagnosticRange(buffer, renderedUntil, eventPosition);

        handleMidiMessage(message, diagnosticEnabled);
        midiEventCount_.fetch_add(1, std::memory_order_relaxed);
        renderedUntil = eventPosition;
    }

    if (diagnosticEnabled && renderedUntil < numSamples)
        renderDiagnosticRange(buffer, renderedUntil, numSamples);

    // This instrument consumes host MIDI; it does not echo MIDI back.
    midiMessages.clear();
    updateActiveVoiceCount();
}

void CS1xAudioProcessor::handleMidiMessage(
    const juce::MidiMessage& message,
    bool diagnosticEnabled) noexcept {
    if (message.isNoteOn()) {
        lastMidiNote_.store(message.getNoteNumber(), std::memory_order_relaxed);
        if (diagnosticEnabled)
            startDiagnosticVoice(message.getChannel(),
                                 message.getNoteNumber(),
                                 message.getFloatVelocity());
        return;
    }

    if (message.isNoteOff()) {
        lastMidiNote_.store(message.getNoteNumber(), std::memory_order_relaxed);
        if (diagnosticEnabled)
            releaseDiagnosticVoice(message.getChannel(), message.getNoteNumber());
        return;
    }

    if (!diagnosticEnabled || !message.isController())
        return;

    const int controller = message.getControllerNumber();
    if (controller == 120 || controller == 123) // All Sound Off / All Notes Off
        releaseAllDiagnosticVoices(message.getChannel());
}

void CS1xAudioProcessor::startDiagnosticVoice(
    int channel, int note, float velocity) noexcept {
    DiagnosticVoice* selected = nullptr;
    for (auto& voice : diagnosticVoices_) {
        if (!voice.active) {
            selected = &voice;
            break;
        }
    }

    if (selected == nullptr) {
        selected = &*std::min_element(
            diagnosticVoices_.begin(), diagnosticVoices_.end(),
            [](const auto& a, const auto& b) { return a.age < b.age; });
    }

    const double frequency = juce::MidiMessage::getMidiNoteInHertz(note);
    selected->active = true;
    selected->releasing = false;
    selected->channel = static_cast<std::uint8_t>(juce::jlimit(1, 16, channel));
    selected->note = static_cast<std::uint8_t>(juce::jlimit(0, 127, note));
    selected->phase = 0.0;
    selected->phaseIncrement = kTwoPi * frequency / hostSampleRate_;
    selected->level = juce::jlimit(0.0f, 1.0f, velocity) * kDiagnosticGain;
    selected->releaseStartLevel = selected->level;
    selected->releaseSamplesRemaining = 0;
    selected->releaseTotalSamples = 0;
    selected->age = ++nextVoiceAge_;
}

void CS1xAudioProcessor::releaseDiagnosticVoice(int channel, int note) noexcept {
    const int releaseSamples = juce::jmax(
        1, static_cast<int>(std::round(hostSampleRate_ * kReleaseSeconds)));
    for (auto& voice : diagnosticVoices_) {
        if (!voice.active || voice.channel != channel || voice.note != note)
            continue;
        voice.releasing = true;
        voice.releaseStartLevel = voice.level;
        voice.releaseSamplesRemaining = releaseSamples;
        voice.releaseTotalSamples = releaseSamples;
    }
}

void CS1xAudioProcessor::releaseAllDiagnosticVoices(int channel) noexcept {
    for (auto& voice : diagnosticVoices_) {
        if (!voice.active || voice.channel != channel)
            continue;
        voice.releasing = true;
        voice.releaseStartLevel = voice.level;
        voice.releaseSamplesRemaining = juce::jmax(
            1, static_cast<int>(std::round(hostSampleRate_ * kReleaseSeconds)));
        voice.releaseTotalSamples = voice.releaseSamplesRemaining;
    }
}

void CS1xAudioProcessor::renderDiagnosticRange(
    juce::AudioBuffer<float>& buffer,
    int startSample,
    int endSample) noexcept {
    const int channels = buffer.getNumChannels();
    for (int sample = startSample; sample < endSample; ++sample) {
        float mixed = 0.0f;
        for (auto& voice : diagnosticVoices_) {
            if (!voice.active)
                continue;

            mixed += static_cast<float>(std::sin(voice.phase)) * voice.level;
            voice.phase += voice.phaseIncrement;
            if (voice.phase >= kTwoPi)
                voice.phase = std::fmod(voice.phase, kTwoPi);

            if (voice.releasing) {
                --voice.releaseSamplesRemaining;
                if (voice.releaseSamplesRemaining <= 0) {
                    voice.active = false;
                    voice.level = 0.0f;
                } else {
                    voice.level = voice.releaseStartLevel *
                        static_cast<float>(voice.releaseSamplesRemaining) /
                        static_cast<float>(voice.releaseTotalSamples);
                }
            }
        }

        for (int channel = 0; channel < channels; ++channel)
            buffer.addSample(channel, sample, mixed);
    }
}

void CS1xAudioProcessor::updateActiveVoiceCount() noexcept {
    int active = 0;
    for (const auto& voice : diagnosticVoices_)
        active += voice.active ? 1 : 0;
    activeVoiceCount_.store(active, std::memory_order_relaxed);
}

juce::AudioProcessorEditor* CS1xAudioProcessor::createEditor() {
    return new CS1xAudioProcessorEditor(*this);
}

void CS1xAudioProcessor::getStateInformation(juce::MemoryBlock& destinationData) {
    if (auto xml = parameters_.copyState().createXml())
        copyXmlToBinary(*xml, destinationData);
}

void CS1xAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    if (auto xml = getXmlFromBinary(data, sizeInBytes)) {
        if (xml->hasTagName(parameters_.state.getType().toString()))
            parameters_.replaceState(juce::ValueTree::fromXml(*xml));
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new CS1xAudioProcessor();
}
