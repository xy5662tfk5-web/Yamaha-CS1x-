#include "cs1x/panel_binding.hpp"
#include "cs1x/performance.hpp"

#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>

int main() {
    using namespace cs1x;

    DecodedPerformance performance{};
    performance.common.name = {'P','A','N','E','L',' ',' ',' '};
    performance.common.volume = 0x64;
    performance.common.knobValues.fill(0x40);
    performance.common.scene1 = {0x50, 0x48, 0x40, 0x58, 0x44, 0x40};
    performance.common.scene2 = {0x40, 0x40, 0x20, 0x40, 0x40, 0x40};
    performance.common.knob3Parameter = 14; // AEG Decay Time
    performance.common.knob6Parameters[0] = {1, 1}; // Layer 2 Volume
    performance.common.knob6Sensitivity[0] = 0x60;  // +32

    for (auto& layer : performance.layers) {
        layer.raw.fill(0x40);
        layer.voiceBankMsb = 0;
        layer.voiceBankLsb = 0;
        layer.voiceNumberRaw = 0;
        layer.voiceNumber = 1;
        layer.noteShiftRaw = 0x40;
        layer.detuneRaw = {0x08, 0x00};
        layer.volume = 0x40;
        layer.velocitySensitivityDepth = 0x40;
        layer.velocitySensitivityOffsetRaw = 0x40;
        layer.panRaw = 0x40;
        layer.noteLimitLow = 0;
        layer.noteLimitHigh = 127;
        layer.velocityLimitLow = 1;
        layer.velocityLimitHigh = 127;
        layer.receiveNoteMuteRaw = 1;
        layer.filterCutoffRaw = 0x40;
        layer.filterResonanceRaw = 0x40;
        layer.ampEgAttackRaw = 0x40;
        layer.ampEgDecayRaw = 0x40;
        layer.ampEgReleaseRaw = 0x40;
        layer.ampEgSustainLevelRaw = 0x40;
        layer.lfoSpeedRaw = 0x40;
        layer.lfoWave = 0;
        layer.lfoAmplitudeDepthRaw = 0x40;
        layer.lfoPitchDepthRaw = 0x40;
        layer.lfoFilterDepthRaw = 0x40;
        layer.filterEgAttackRaw = 0x40;
        layer.filterEgDecayRaw = 0x40;
        layer.filterEgSustainRaw = 0x40;
        layer.filterEgReleaseRaw = 0x40;
        layer.pitchEgInitialLevelRaw = 0x40;
        layer.pitchEgAttackTimeRaw = 0x40;
        layer.pitchEgReleaseTimeRaw = 0x40;
        layer.pitchEgReleaseLevelRaw = 0x40;
        layer.pitchEgAttackLevelRaw = 0x40;
        layer.pitchEgDecayTimeRaw = 0x40;
    }

    MultiModeState multi;
    Cs1xPanelBinding panel(performance, multi);

    assert(panel.mode() == Cs1xPanelMode::Performance);
    assert(panel.snapshot().performanceName == "PANEL");
    assert(panel.handleControl("attack", 80) == Cs1xPanelStatus::Applied);
    assert(performance.layers[0].ampEgAttackRaw == 80);
    assert(panel.handleControl("unknown", 0) == Cs1xPanelStatus::UnknownControl);
    assert(panel.setKnob(Cs1xPanelKnob::Attack, 96) == Cs1xPanelStatus::Applied);
    assert(panel.setKnob(Cs1xPanelKnob::Release, 32) == Cs1xPanelStatus::Applied);
    assert(panel.setKnob(Cs1xPanelKnob::Cutoff, 127) == Cs1xPanelStatus::Applied);
    assert(panel.setKnob(Cs1xPanelKnob::Resonance, 0) == Cs1xPanelStatus::Applied);
    assert(performance.layers[0].ampEgAttackRaw == 96);
    assert(performance.layers[0].ampEgReleaseRaw == 32);
    assert(performance.layers[0].filterCutoffRaw == 127);
    assert(performance.layers[0].filterResonanceRaw == 0);

    // Data Encoder and Edit Matrix edit the selected Performance layer byte.
    assert(panel.setKnob(Cs1xPanelKnob::Cutoff, 64) == Cs1xPanelStatus::Applied);
    assert(panel.selectDataParameter(17) == Cs1xPanelStatus::Applied);
    const auto cutoffBeforeEncoder = performance.layers[0].filterCutoffRaw;
    assert(panel.adjustSelectedDataParameter(3) == Cs1xPanelStatus::Applied);
    assert(performance.layers[0].filterCutoffRaw ==
           static_cast<std::uint8_t>(cutoffBeforeEncoder + 3));
    auto editState = panel.editSnapshot();
    assert(editState.mode == static_cast<std::uint8_t>(Cs1xPanelMode::Performance));
    assert(editState.selectedLayer == 0 && editState.parameterOffset == 17);
    assert(editState.parameterValue == performance.layers[0].filterCutoffRaw);
    assert(panel.selectLayer(1));
    assert(panel.selectDataParameter(19) == Cs1xPanelStatus::Applied);
    const auto attackBeforeEncoder = performance.layers[1].ampEgAttackRaw;
    assert(panel.adjustSelectedDataParameter(-2) == Cs1xPanelStatus::Applied);
    assert(performance.layers[1].ampEgAttackRaw ==
           static_cast<std::uint8_t>(attackBeforeEncoder - 2));
    assert(panel.selectDataParameter(41) == Cs1xPanelStatus::InvalidSelection);

    // ASSIGN1=AEG Decay Time is applied to all four Layers.
    assert(panel.setKnob(Cs1xPanelKnob::Assign1, 90) == Cs1xPanelStatus::Applied);
    for (const auto& layer : performance.layers)
        assert(layer.ampEgDecayRaw == 90);

    // Assign 1 selector chooses the Data List destination for the Assign 1 knob.
    assert(panel.handleControl("assign1_selector", 26) == Cs1xPanelStatus::Applied);
    assert(panel.snapshot().assign1Parameter == 26);
    assert(panel.setKnob(Cs1xPanelKnob::Assign1, 88) == Cs1xPanelStatus::Applied);
    for (const auto& layer : performance.layers)
        assert(layer.filterEgAttackRaw == 88);
    assert(panel.handleControl("assign1_selector", 30) == Cs1xPanelStatus::InvalidValue);
    assert(panel.handleControl("assign1_selector", 0) == Cs1xPanelStatus::Applied);
    assert(panel.snapshot().assign1Parameter == 0);

    // ASSIGN2 maps Knob 6 to Layer 2 Volume with +32 sensitivity.
    assert(panel.setKnob(Cs1xPanelKnob::Assign2, 127) == Cs1xPanelStatus::Applied);
    assert(performance.layers[1].volume == 127);

    // The router sees the effective control values while raw SysEx remains intact.
    const auto requests = routePerformanceNoteOn(performance, 60, 100);
    assert(requests.size() == 4);
    assert(requests[0].controlOffsets.ampEgAttack == 32);
    assert(requests[0].controlOffsets.ampEgRelease == -32);
    assert(requests[0].controlOffsets.filterCutoff == 63);
    assert(requests[0].controlOffsets.filterResonance == -64);
    assert(requests[0].rawLayerParameterBytes[19] == 0x40);
    assert(requests[0].effectiveLayerParameterBytes[19] == 96);
    assert(requests[0].effectiveLayerParameterBytes[21] == 32);
    assert(requests[1].volume == 127);

    assert(panel.storeScene(0) == Cs1xPanelStatus::Applied);
    assert(panel.setKnob(Cs1xPanelKnob::Attack, 64) == Cs1xPanelStatus::Applied);
    assert(panel.recallScene(0) == Cs1xPanelStatus::Applied);
    assert(panel.snapshot().knobValues[0] == 96);
    assert(panel.snapshot().sceneLocked);
    assert(panel.setKnob(Cs1xPanelKnob::Attack, 64) == Cs1xPanelStatus::SceneLocked);
    assert(performance.layers[0].ampEgAttackRaw == 96);

    assert(panel.setSceneMorph(64) == Cs1xPanelStatus::Applied);
    assert(panel.snapshot().sceneLocked && panel.snapshot().sceneMorphValue == 64);
    assert(panel.snapshot().knobValues[0] > 64 && panel.snapshot().knobValues[0] < 96);
    assert(panel.setSceneMorph(128) == Cs1xPanelStatus::InvalidValue);
    panel.clearSceneSelection();
    assert(!panel.snapshot().sceneLocked);
    assert(panel.setKnob(Cs1xPanelKnob::Attack, 64) == Cs1xPanelStatus::Applied);

    assert(panel.setPerformanceLayerParameter(0, 17, 70) == Cs1xPanelStatus::Applied);
    assert(performance.layers[0].filterCutoffRaw == 70); // Scene unlocked; base knob is centered
    assert(panel.setPerformanceLayerParameter(0, 11, 120) == Cs1xPanelStatus::Applied);
    assert(panel.setPerformanceLayerParameter(0, 12, 100) == Cs1xPanelStatus::InvalidValue);
    assert(performance.layers[0].noteLimitHigh == 127); // rejected edit is atomic
    assert(panel.setPerformanceLayerParameter(8, 7, 90) == Cs1xPanelStatus::InvalidSelection);

    assert(panel.setMidiChannel(4));
    assert(!panel.setMidiChannel(16));
    assert(panel.selectLayer(3));
    assert(!panel.selectLayer(4));
    assert(panel.selectPart(2));
    assert(panel.handleControl("scene", 2) == Cs1xPanelStatus::Applied);
    assert(panel.handleControl("layer", 1) == Cs1xPanelStatus::Applied);
    assert(panel.handleControl("part", 2) == Cs1xPanelStatus::Applied);
    assert(panel.handleControl("mode", 1) == Cs1xPanelStatus::Applied);
    assert(panel.mode() == Cs1xPanelMode::Multi);
    assert(panel.handleControl("part", 15) == Cs1xPanelStatus::Applied);
    assert(panel.snapshot().selectedPart == 15);
    assert(panel.handleControl("part", 16) == Cs1xPanelStatus::InvalidSelection);
    assert(panel.handleControl("part", 2) == Cs1xPanelStatus::Applied);
    assert(panel.audioMode() == Cs1xPanelMode::Multi);
    assert(panel.selectDataParameter(0x18) == Cs1xPanelStatus::Applied);
    const auto multiCutoffBeforeEncoder = multi.findPart(2)->raw()[0x18];
    assert(panel.adjustSelectedDataParameter(2) == Cs1xPanelStatus::Applied);
    assert(multi.findPart(2)->raw()[0x18] ==
           static_cast<std::uint8_t>(multiCutoffBeforeEncoder + 2));
    assert(panel.selectDataParameter(0x09) == Cs1xPanelStatus::InvalidSelection);
    assert(panel.selectDataParameter(0x0a) == Cs1xPanelStatus::InvalidSelection);

    panel.setMode(Cs1xPanelMode::Utility);
    assert(panel.mode() == Cs1xPanelMode::Utility);
    assert(panel.audioMode() == Cs1xPanelMode::Multi);
    assert(panel.snapshot().mode == Cs1xPanelMode::Utility);
    assert(panel.snapshot().audioMode == Cs1xPanelMode::Multi);

    panel.setMode(Cs1xPanelMode::Multi);
    assert(panel.setKnob(Cs1xPanelKnob::Attack, 88) == Cs1xPanelStatus::Applied);
    assert(multi.findPart(2)->raw()[0x1a] == 88);
    auto partVolume = panel.setMultiPartParameter(0x0b, 85);
    assert(partVolume.applied());
    assert(multi.findPart(2)->volume() == 85);
    assert(panel.setKnob(Cs1xPanelKnob::Assign1, 64) == Cs1xPanelStatus::UnsupportedMode);

    assert(panel.setKnob(Cs1xPanelKnob::OutputVolume, 63) == Cs1xPanelStatus::Applied);
    assert(std::fabs(panel.outputGain() - (63.0f / 127.0f)) < 0.0001f);
    float left[] = {1.0f, -0.5f};
    float right[] = {-1.0f, 0.25f};
    panel.applyOutputGain(left, right, 2);
    assert(std::fabs(left[0] - panel.outputGain()) < 0.0001f);
    assert(std::fabs(right[0] + panel.outputGain()) < 0.0001f);

    Swp00MidiEventQueue queue;
    const std::array<std::uint8_t, 4> layerRelease{{1, 2, 3, 4}};
    const std::array<std::uint8_t, 16> partRelease{{}};
    assert(panel.queueNoteOn(queue, 128, 60, 100, layerRelease, partRelease));
    assert(panel.queuePitchBend(queue, 160, 1, 65));
    assert(panel.queueControlChange(queue, 192, 64, 127));
    assert(queue.size() == 3);

    Swp00ScheduledMidiEvent event{};
    assert(queue.popNextEventInBlock(128, 128, event));
    assert(event.type == Swp00MidiEventType::NoteOn && event.sampleOffset == 0);
    assert(event.midiChannel == 4 && event.note == 60 && event.value == 100);
    assert(event.releaseSpeedByLayer == layerRelease);
    assert(queue.popNextEventInBlock(128, 128, event));
    assert(event.type == Swp00MidiEventType::PitchBend && event.sampleOffset == 32);
    assert(event.valueLsb == 1 && event.value == 65);

    // The 61-key bed runs from C1 (MIDI 36) through C6 (MIDI 96).
    Swp00MidiEventQueue keybedQueue;
    assert(panel.queuePanelNote(keybedQueue, 256, 36, true, 96, layerRelease, partRelease));
    assert(panel.queuePanelNote(keybedQueue, 272, 36, false, 0, layerRelease, partRelease));
    assert(panel.queuePanelNote(keybedQueue, 288, 96, true, 96, layerRelease, partRelease));
    assert(panel.queuePanelNote(keybedQueue, 304, 96, false, 0, layerRelease, partRelease));
    assert(keybedQueue.size() == 4);
    assert(keybedQueue.popNextEventInBlock(256, 64, event));
    assert(event.type == Swp00MidiEventType::NoteOn && event.note == 36);
    assert(event.sampleOffset == 0);
    assert(keybedQueue.popNextEventInBlock(256, 64, event));
    assert(event.type == Swp00MidiEventType::NoteOff && event.note == 36);
    assert(event.sampleOffset == 16);
    assert(keybedQueue.popNextEventInBlock(256, 64, event));
    assert(event.type == Swp00MidiEventType::NoteOn && event.note == 96);
    assert(event.sampleOffset == 32);
    assert(keybedQueue.popNextEventInBlock(256, 64, event));
    assert(event.type == Swp00MidiEventType::NoteOff && event.note == 96);
    assert(event.sampleOffset == 48);
    assert(keybedQueue.empty());

    // Panel events can be posted from the UI/MIDI producer through the SPSC
    // ingress without touching the audio thread's sorted timeline.
    Swp00MidiEventSpscQueue panelIngress;
    assert(panel.queuePanelNote(
        panelIngress, 512, 72, true, 100, layerRelease, partRelease));
    assert(panel.queuePanelNote(
        panelIngress, 528, 72, false, 0, layerRelease, partRelease));
    assert(panel.queuePanelPitchBend(panelIngress, 544, 0x3fff));
    assert(panel.queuePanelModulation(panelIngress, 560, 127));
    assert(panelIngress.sizeApprox() == 4);
    assert(panelIngress.dequeue(event));
    assert(event.type == Swp00MidiEventType::NoteOn &&
           event.note == 72 && event.midiChannel == 4);
    assert(panelIngress.dequeue(event));
    assert(event.type == Swp00MidiEventType::NoteOff &&
           event.note == 72 && event.midiChannel == 4);
    assert(panelIngress.dequeue(event));
    assert(event.type == Swp00MidiEventType::PitchBend &&
           event.valueLsb == 127 && event.value == 127);
    assert(panelIngress.dequeue(event));
    assert(event.type == Swp00MidiEventType::ControlChange &&
           event.controller == 1 && event.value == 127);
    assert(panelIngress.emptyApprox());

    // UI knob/mode/selection edits use the same ordered SPSC ingress.
    assert(panel.queuePanelControl(panelIngress, 572, "attack", 80));
    assert(panel.queuePanelControl(panelIngress, 576, "master_volume", 90));
    assert(panel.queuePanelControl(panelIngress, 580, "mode", 0));
    assert(panel.queuePanelControl(panelIngress, 584, "part", 15));
    assert(!panel.queuePanelControl(panelIngress, 588, "unknown", 1));
    assert(!panel.queuePanelControl(panelIngress, 592, "scene", 3));
    assert(!panel.queuePanelControl(panelIngress, 596, "layer", 4));
    assert(panelIngress.sizeApprox() == 4);
    assert(panelIngress.dequeue(event));
    assert(event.type == Swp00MidiEventType::PanelControl &&
           event.panelControl == Swp00PanelControl::Attack && event.value == 80);
    assert(panelIngress.dequeue(event));
    assert(event.panelControl == Swp00PanelControl::OutputVolume && event.value == 90);
    assert(panelIngress.dequeue(event));
    assert(event.panelControl == Swp00PanelControl::Mode && event.value == 0);
    assert(panelIngress.dequeue(event));
    assert(event.panelControl == Swp00PanelControl::Part && event.value == 15);
    assert(panelIngress.emptyApprox());

    Swp00MidiEventQueue wheelQueue;
    assert(panel.queuePanelPitchBend(wheelQueue, 320, 0));
    assert(panel.queuePanelPitchBend(wheelQueue, 336, 8192));
    assert(panel.queuePanelPitchBend(wheelQueue, 352, 16383));
    assert(!panel.queuePanelPitchBend(wheelQueue, 368, 16384));
    assert(panel.queuePanelModulation(wheelQueue, 384, 0));
    assert(panel.queuePanelModulation(wheelQueue, 400, 127));
    assert(!panel.queuePanelModulation(wheelQueue, 416, 128));
    assert(wheelQueue.size() == 5);
    assert(wheelQueue.popNextEventInBlock(320, 128, event));
    assert(event.type == Swp00MidiEventType::PitchBend);
    assert(event.valueLsb == 0 && event.value == 0);
    assert(wheelQueue.popNextEventInBlock(320, 128, event));
    assert(event.valueLsb == 0 && event.value == 64); // MIDI center
    assert(wheelQueue.popNextEventInBlock(320, 128, event));
    assert(event.valueLsb == 127 && event.value == 127); // positive maximum
    assert(wheelQueue.popNextEventInBlock(320, 128, event));
    assert(event.type == Swp00MidiEventType::ControlChange);
    assert(event.controller == 1 && event.value == 0);
    assert(wheelQueue.popNextEventInBlock(320, 128, event));
    assert(event.controller == 1 && event.value == 127);
    assert(wheelQueue.empty());

    std::cout << "CS1x panel binding tests passed.\n";
    return 0;
}
