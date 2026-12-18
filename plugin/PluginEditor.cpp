#include "PluginEditor.h"

CS1xAudioProcessorEditor::CS1xAudioProcessorEditor(
    CS1xAudioProcessor& processor)
    : juce::AudioProcessorEditor(&processor),
      processor_(processor) {
    setSize(760, 520);
    setResizable(false, false);

    diagnosticButton_.setClickingTogglesState(true);
    diagnosticButton_.setColour(
        juce::ToggleButton::textColourId,
        juce::Colour::fromRGB(232, 236, 243));
    diagnosticButton_.setColour(
        juce::ToggleButton::tickColourId,
        juce::Colour::fromRGB(232, 128, 52));
    addAndMakeVisible(diagnosticButton_);

    diagnosticAttachment_ =
        std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            processor_.getParameterState(), "diagnosticSine", diagnosticButton_);

    startTimerHz(12);
}

CS1xAudioProcessorEditor::~CS1xAudioProcessorEditor() {
    stopTimer();
}

void CS1xAudioProcessorEditor::paint(juce::Graphics& g) {
    const auto bounds = getLocalBounds().toFloat();
    g.fillAll(juce::Colour::fromRGB(14, 18, 25));

    g.setColour(juce::Colour::fromRGB(29, 35, 45));
    g.fillRoundedRectangle(bounds.reduced(14.0f), 12.0f);

    g.setColour(juce::Colour::fromRGB(232, 128, 52));
    g.fillRoundedRectangle(juce::Rectangle<float>(30.0f, 28.0f, 5.0f, 52.0f), 2.0f);

    g.setColour(juce::Colour::fromRGB(244, 245, 247));
    g.setFont(juce::Font(27.0f, juce::Font::bold));
    g.drawText("YAMAHA CS1x", 48, 26, 400, 35, juce::Justification::left);

    g.setColour(juce::Colour::fromRGB(163, 173, 188));
    g.setFont(juce::Font(11.0f, juce::Font::bold));
    g.drawText("CONTROL SYNTHESIZER  /  RESEARCH BUILD",
               49, 61, 420, 18, juce::Justification::left);

    const auto drawPanel = [&g](juce::Rectangle<float> r,
                                const juce::String& title,
                                const juce::String& value,
                                const juce::String& detail,
                                juce::Colour valueColour) {
        g.setColour(juce::Colour::fromRGB(20, 25, 34));
        g.fillRoundedRectangle(r, 7.0f);
        g.setColour(juce::Colour::fromRGB(81, 92, 108));
        g.drawRoundedRectangle(r, 7.0f, 1.0f);
        g.setColour(juce::Colour::fromRGB(143, 155, 171));
        g.setFont(juce::Font(10.5f, juce::Font::bold));
        g.drawText(title, r.withHeight(24.0f).reduced(12.0f),
                   juce::Justification::centredLeft);
        g.setColour(valueColour);
        g.setFont(juce::Font(17.0f, juce::Font::bold));
        g.drawText(value, r.withTrimmedTop(28.0f).withHeight(26.0f).reduced(12.0f),
                   juce::Justification::centredLeft);
        g.setColour(juce::Colour::fromRGB(151, 163, 179));
        g.setFont(juce::Font(10.0f));
        g.drawText(detail, r.withTrimmedTop(57.0f).reduced(12.0f),
                   juce::Justification::topLeft);
    };

    drawPanel({30.0f, 105.0f, 220.0f, 100.0f},
              "DSP CORE", processor_.isSwp00CoreLinked() ? "SWP00 LINKED" : "NOT LINKED",
              "Native 32-voice DSP source is included.",
              juce::Colour::fromRGB(105, 190, 145));
    drawPanel({270.0f, 105.0f, 220.0f, 100.0f},
              "WAVE ROM", processor_.hasWaveRomLoaded() ? "ROM ATTACHED" : "NOT LOADED",
              "IC20 / IC21 dumps are required for factory samples.",
              processor_.hasWaveRomLoaded()
                  ? juce::Colour::fromRGB(105, 190, 145)
                  : juce::Colour::fromRGB(230, 168, 87));
    drawPanel({510.0f, 105.0f, 220.0f, 100.0f},
              "VOICE MAP", "NOT VERIFIED",
              "AWM2 zones and measured SWP00 profiles are still missing.",
              juce::Colour::fromRGB(230, 168, 87));

    g.setColour(juce::Colour::fromRGB(232, 128, 52));
    g.setFont(juce::Font(12.0f, juce::Font::bold));
    g.drawText("MIDI INPUT MONITOR", 32, 226, 260, 22, juce::Justification::left);

    g.setColour(juce::Colour::fromRGB(20, 25, 34));
    g.fillRoundedRectangle(juce::Rectangle<float>(30.0f, 252.0f, 700.0f, 68.0f), 7.0f);
    g.setColour(juce::Colour::fromRGB(81, 92, 108));
    g.drawRoundedRectangle(juce::Rectangle<float>(30.0f, 252.0f, 700.0f, 68.0f), 7.0f, 1.0f);

    const int lastNote = processor_.getLastMidiNote();
    const juce::String noteText = lastNote >= 0
        ? "LAST NOTE: " + juce::String(lastNote)
        : "LAST NOTE: —";
    g.setColour(juce::Colour::fromRGB(239, 242, 246));
    g.setFont(juce::Font(14.0f, juce::Font::bold));
    g.drawText(noteText, 48, 267, 230, 22, juce::Justification::left);

    g.setColour(juce::Colour::fromRGB(169, 181, 196));
    g.setFont(juce::Font(11.0f));
    g.drawText("EVENTS: " + juce::String(
                   static_cast<juce::int64>(processor_.getMidiEventCount())),
               300, 267, 150, 22, juce::Justification::left);
    g.drawText("TEST VOICES: " + juce::String(processor_.getActiveDiagnosticVoices()),
               490, 267, 190, 22, juce::Justification::left);

    g.setColour(juce::Colour::fromRGB(232, 128, 52));
    g.setFont(juce::Font(12.0f, juce::Font::bold));
    g.drawText("AUDIO PATH CHECK", 32, 337, 260, 22, juce::Justification::left);

    g.setColour(juce::Colour::fromRGB(20, 25, 34));
    g.fillRoundedRectangle(juce::Rectangle<float>(30.0f, 362.0f, 700.0f, 82.0f), 7.0f);
    g.setColour(juce::Colour::fromRGB(81, 92, 108));
    g.drawRoundedRectangle(juce::Rectangle<float>(30.0f, 362.0f, 700.0f, 82.0f), 7.0f, 1.0f);

    g.setColour(juce::Colour::fromRGB(239, 242, 246));
    g.setFont(juce::Font(11.5f, juce::Font::bold));
    g.drawText("Diagnostic sine is an audio/MIDI test signal, not a CS1x preset.",
               48, 373, 660, 20, juce::Justification::left);
    g.setColour(juce::Colour::fromRGB(169, 181, 196));
    g.setFont(juce::Font(10.5f));
    g.drawText("Leave this switch off to keep the instrument silent until verified ROM and voice maps are installed.",
               48, 400, 660, 20, juce::Justification::left);

    // Static keyboard activity strip: a monitor, not a playable keyboard.
    const float keyX = 32.0f, keyY = 462.0f, keyW = 28.8f, keyH = 36.0f;
    const int activeKey = lastNote;
    for (int i = 0; i < 24; ++i) {
        const int midiNote = 48 + i;
        const int semitone = midiNote % 12;
        const bool black = semitone == 1 || semitone == 3 ||
                           semitone == 6 || semitone == 8 || semitone == 10;
        if (black) continue;
        const auto r = juce::Rectangle<float>(keyX + i * keyW, keyY, keyW - 1.0f, keyH);
        g.setColour(midiNote == activeKey
                        ? juce::Colour::fromRGB(232, 128, 52)
                        : juce::Colour::fromRGB(219, 224, 231));
        g.fillRoundedRectangle(r, 2.0f);
        g.setColour(juce::Colour::fromRGB(65, 74, 87));
        g.drawRoundedRectangle(r, 2.0f, 0.7f);
    }
    for (int i = 0; i < 24; ++i) {
        const int midiNote = 48 + i;
        const int semitone = midiNote % 12;
        const bool black = semitone == 1 || semitone == 3 ||
                           semitone == 6 || semitone == 8 || semitone == 10;
        if (!black) continue;
        const int whiteBefore = i - (semitone == 1 || semitone == 3 ? 1 :
                                     semitone == 6 || semitone == 8 ? 4 : 5);
        const float x = keyX + (whiteBefore + 1) * keyW - 7.0f;
        const auto r = juce::Rectangle<float>(x, keyY, 14.0f, 22.0f);
        g.setColour(midiNote == activeKey
                        ? juce::Colour::fromRGB(232, 128, 52)
                        : juce::Colour::fromRGB(35, 42, 53));
        g.fillRoundedRectangle(r, 2.0f);
    }

    g.setColour(juce::Colour::fromRGB(126, 139, 157));
    g.setFont(juce::Font(9.5f));
    g.drawText("INTEL x86_64  •  macOS 12+  •  AU / STANDALONE",
               440, 466, 288, 26, juce::Justification::centredRight);
}

void CS1xAudioProcessorEditor::resized() {
    diagnosticButton_.setBounds(48, 407, 270, 28);
}

void CS1xAudioProcessorEditor::timerCallback() {
    repaint();
}
