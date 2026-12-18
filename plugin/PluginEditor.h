#pragma once

#include "PluginProcessor.h"

class CS1xAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                       private juce::Timer {
public:
    explicit CS1xAudioProcessorEditor(CS1xAudioProcessor& processor);
    ~CS1xAudioProcessorEditor() override;

    void paint(juce::Graphics& graphics) override;
    void resized() override;

private:
    void timerCallback() override;

    CS1xAudioProcessor& processor_;
    juce::ToggleButton diagnosticButton_{"DIAGNOSTIC SINE — MIDI AUDIO TEST"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>
        diagnosticAttachment_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CS1xAudioProcessorEditor)
};
