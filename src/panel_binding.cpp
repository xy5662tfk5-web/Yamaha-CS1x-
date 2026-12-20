#include "cs1x/panel_binding.hpp"
#include "cs1x/swp00_voice_dispatcher.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace cs1x {
namespace {

bool decodePanelControlName(
    std::string_view name, Swp00PanelControl& control) noexcept {
    if (name == "master_volume") control = Swp00PanelControl::OutputVolume;
    else if (name == "attack") control = Swp00PanelControl::Attack;
    else if (name == "release") control = Swp00PanelControl::Release;
    else if (name == "assign1") control = Swp00PanelControl::Assign1;
    else if (name == "cutoff") control = Swp00PanelControl::Cutoff;
    else if (name == "resonance") control = Swp00PanelControl::Resonance;
    else if (name == "assign2") control = Swp00PanelControl::Assign2;
    else if (name == "assign1_selector") control = Swp00PanelControl::Assign1Selector;
    else if (name == "scene") control = Swp00PanelControl::Scene;
    else if (name == "mode") control = Swp00PanelControl::Mode;
    else if (name == "layer") control = Swp00PanelControl::Layer;
    else if (name == "part") control = Swp00PanelControl::Part;
    else if (name == "data_parameter") control = Swp00PanelControl::DataParameter;
    else if (name == "data_encoder_up") control = Swp00PanelControl::DataEncoderUp;
    else if (name == "data_encoder_down") control = Swp00PanelControl::DataEncoderDown;
    else return false;
    return true;
}

bool validPanelControlValue(
    Swp00PanelControl control, std::uint8_t value) noexcept {
    switch (control) {
    case Swp00PanelControl::Scene:
    case Swp00PanelControl::Mode: return value <= 2;
    case Swp00PanelControl::Layer: return value < 4;
    case Swp00PanelControl::Part: return value < MultiModeState::partCount;
    case Swp00PanelControl::Assign1Selector: return value <= 29;
    case Swp00PanelControl::DataParameter: return value < 0x29;
    case Swp00PanelControl::DataEncoderUp:
    case Swp00PanelControl::DataEncoderDown: return value >= 1 && value <= 127;
    case Swp00PanelControl::OutputVolume:
    case Swp00PanelControl::Attack:
    case Swp00PanelControl::Release:
    case Swp00PanelControl::Assign1:
    case Swp00PanelControl::Cutoff:
    case Swp00PanelControl::Resonance:
    case Swp00PanelControl::Assign2: return value <= 127;
    }
    return false;
}

std::uint8_t clampNoteShift(int value) noexcept {
    return static_cast<std::uint8_t>(std::clamp(value, 0x28, 0x58));
}

int roundedDivide32(int numerator) noexcept {
    if (numerator >= 0) return (numerator + 16) / 32;
    return (numerator - 16) / 32;
}

std::uint8_t interpolate7(std::uint8_t first, std::uint8_t second,
                          std::uint8_t position) noexcept {
    const int weighted = static_cast<int>(first) * (127 - position) +
                         static_cast<int>(second) * position;
    return static_cast<std::uint8_t>((weighted + 63) / 127);
}

std::uint8_t clampLayerParameter(std::uint8_t offset,
                                 std::uint8_t value) noexcept {
    switch (offset) {
    case 3: return std::min<std::uint8_t>(value, 1);
    case 4: return clampNoteShift(value);
    case 5:
    case 6: return std::min<std::uint8_t>(value, 0x0f);
    case 16: return std::min<std::uint8_t>(value, 2);
    case 22: return std::min<std::uint8_t>(value, 1);
    case 31: return std::min<std::uint8_t>(value, 3);
    case 32: return static_cast<std::uint8_t>(std::clamp<int>(value, 0x21, 0x5f));
    case 33: return static_cast<std::uint8_t>(std::clamp<int>(value, 0x01, 0x7f));
    case 34: return static_cast<std::uint8_t>(std::clamp<int>(value, 0x31, 0x4f));
    default: return value;
    }
}

} // namespace

Cs1xPanelBinding::Cs1xPanelBinding(
    DecodedPerformance& performance, MultiModeState& multi) noexcept
    : performance_(performance), multi_(multi) {
    refreshPerformanceBase();
}

void Cs1xPanelBinding::setMode(Cs1xPanelMode mode) noexcept {
    const bool changed = mode_ != mode;
    mode_ = mode;
    panelModeForUi_.store(mode, std::memory_order_release);
    if (mode == Cs1xPanelMode::Performance || mode == Cs1xPanelMode::Multi) {
        audioMode_.store(mode, std::memory_order_release);
        const auto offset = changed
            ? static_cast<std::uint8_t>(
                  mode == Cs1xPanelMode::Performance ? 19 : 0x1a)
            : selectedDataParameterOffset_.load(std::memory_order_relaxed);
        selectedDataParameterOffset_.store(offset, std::memory_order_release);
        if (mode == Cs1xPanelMode::Performance)
            selectedDataParameterValue_.store(
                layerFieldValue(baseLayers_[selectedLayer_], offset),
                std::memory_order_release);
        else if (const auto* part = multi_.findPart(selectedPart_))
            selectedDataParameterValue_.store(
                part->raw()[offset], std::memory_order_release);
    }
}

std::uint8_t Cs1xPanelBinding::clamp7(int value) noexcept {
    return static_cast<std::uint8_t>(std::clamp(value, 0, 127));
}

int Cs1xPanelBinding::centered(std::uint8_t value) noexcept {
    return static_cast<int>(value) - 0x40;
}

Cs1xPanelStatus Cs1xPanelBinding::handleControl(
    std::string_view control, std::uint8_t value) noexcept {
    if (control == "master_volume")
        return setKnob(Cs1xPanelKnob::OutputVolume, value);
    if (control == "attack")
        return setKnob(Cs1xPanelKnob::Attack, value);
    if (control == "release")
        return setKnob(Cs1xPanelKnob::Release, value);
    if (control == "assign1")
        return setKnob(Cs1xPanelKnob::Assign1, value);
    if (control == "cutoff")
        return setKnob(Cs1xPanelKnob::Cutoff, value);
    if (control == "resonance")
        return setKnob(Cs1xPanelKnob::Resonance, value);
    if (control == "assign2")
        return setKnob(Cs1xPanelKnob::Assign2, value);
    if (control == "assign1_selector") {
        if (value > 29) return Cs1xPanelStatus::InvalidValue;
        if (mode_ != Cs1xPanelMode::Performance)
            return Cs1xPanelStatus::UnsupportedMode;
        if (sceneLocked_) return Cs1xPanelStatus::SceneLocked;
        baseCommon_.knob3Parameter = value;
        rebuildPerformance();
        return assign1Supported_ ? Cs1xPanelStatus::Applied
                                 : Cs1xPanelStatus::UnsupportedAssignment;
    }
    if (control == "scene") {
        if (value == 0) return recallScene(0);
        if (value == 1) return recallScene(1);
        if (value == 2) {
            clearSceneSelection();
            return Cs1xPanelStatus::Applied;
        }
        return Cs1xPanelStatus::InvalidValue;
    }
    if (control == "mode") {
        if (value > 2) return Cs1xPanelStatus::InvalidValue;
        setMode(value == 0 ? Cs1xPanelMode::Performance
                           : value == 1 ? Cs1xPanelMode::Multi
                                        : Cs1xPanelMode::Utility);
        if (mode_ == Cs1xPanelMode::Performance) clearSceneSelection();
        return Cs1xPanelStatus::Applied;
    }
    if (control == "layer")
        return selectLayer(value) ? Cs1xPanelStatus::Applied
                                  : Cs1xPanelStatus::InvalidSelection;
    if (control == "part")
        return selectPart(value) ? Cs1xPanelStatus::Applied
                                 : Cs1xPanelStatus::InvalidSelection;
    if (control == "data_parameter") return selectDataParameter(value);
    if (control == "data_encoder_up") return adjustSelectedDataParameter(static_cast<int>(value));
    if (control == "data_encoder_down") return adjustSelectedDataParameter(-static_cast<int>(value));
    return Cs1xPanelStatus::UnknownControl;
}

bool Cs1xPanelBinding::selectLayer(std::uint8_t layer) noexcept {
    if (layer >= performance_.layers.size()) return false;
    selectedLayer_ = layer;
    selectedLayerForUi_.store(layer, std::memory_order_release);
    if (mode_ == Cs1xPanelMode::Performance) {
        const auto offset = selectedDataParameterOffset_.load(std::memory_order_relaxed);
        selectedDataParameterValue_.store(layerFieldValue(baseLayers_[layer], offset), std::memory_order_release);
    }
    return true;
}

bool Cs1xPanelBinding::selectPart(std::uint8_t part) noexcept {
    if (part >= MultiModeState::partCount) return false;
    selectedPart_ = part;
    selectedPartForUi_.store(part, std::memory_order_release);
    if (mode_ == Cs1xPanelMode::Multi) {
        const auto offset = selectedDataParameterOffset_.load(std::memory_order_relaxed);
        if (const auto* selected = multi_.findPart(part))
            selectedDataParameterValue_.store(selected->raw()[offset], std::memory_order_release);
    }
    return true;
}

Cs1xPanelStatus Cs1xPanelBinding::selectDataParameter(std::uint8_t offset) noexcept {
    if (offset >= PerformanceLayer{}.raw.size()) return Cs1xPanelStatus::InvalidSelection;
    if (mode_ == Cs1xPanelMode::Utility) return Cs1xPanelStatus::UnsupportedMode;
    if (mode_ == Cs1xPanelMode::Multi && (offset == 9 || offset == 10))
        return Cs1xPanelStatus::InvalidSelection;
    std::uint8_t value = 0;
    if (mode_ == Cs1xPanelMode::Performance)
        value = layerFieldValue(baseLayers_[selectedLayer_], offset);
    else {
        const auto* part = multi_.findPart(selectedPart_);
        if (!part) return Cs1xPanelStatus::InvalidSelection;
        value = part->raw()[offset];
    }
    selectedDataParameterOffset_.store(offset, std::memory_order_release);
    selectedDataParameterValue_.store(value, std::memory_order_release);
    return Cs1xPanelStatus::Applied;
}

Cs1xPanelStatus Cs1xPanelBinding::adjustSelectedDataParameter(int delta) noexcept {
    if (delta == 0) return Cs1xPanelStatus::Applied;
    if (mode_ == Cs1xPanelMode::Utility) return Cs1xPanelStatus::UnsupportedMode;
    const auto offset = selectedDataParameterOffset_.load(std::memory_order_acquire);
    if (offset >= PerformanceLayer{}.raw.size()) return Cs1xPanelStatus::InvalidSelection;
    if (mode_ == Cs1xPanelMode::Performance) {
        const auto& layer = baseLayers_[selectedLayer_];
        const int next = std::clamp(static_cast<int>(layerFieldValue(layer, offset)) + delta, 0, 127);
        auto candidate = clampLayerParameter(offset, static_cast<std::uint8_t>(next));
        if (offset == 11) candidate = std::min(candidate, layer.noteLimitHigh);
        else if (offset == 12) candidate = std::max(candidate, layer.noteLimitLow);
        else if (offset == 27) candidate = std::min(candidate, layer.velocityLimitHigh);
        else if (offset == 28) candidate = std::max(candidate, layer.velocityLimitLow);
        return setPerformanceLayerParameter(selectedLayer_, offset, candidate);
    }
    if (offset == 9 || offset == 10) return Cs1xPanelStatus::InvalidSelection;
    const auto* part = multi_.findPart(selectedPart_);
    if (!part) return Cs1xPanelStatus::InvalidSelection;
    int minimum = 0, maximum = 127;
    switch (offset) {
    case 0: maximum = 0x20; break;
    case 4: maximum = 0x10; break;
    case 5: maximum = 1; break;
    case 6: maximum = 2; break;
    case 7: maximum = 3; break;
    case 8: minimum = 0x28; maximum = 0x58; break;
    case 0x1d: case 0x23: minimum = 0x28; maximum = 0x58; break;
    default: break;
    }
    const int next = std::clamp(static_cast<int>(part->raw()[offset]) + delta, minimum, maximum);
    const auto result = setMultiPartParameter(offset, static_cast<std::uint8_t>(next));
    return result.applied() ? Cs1xPanelStatus::Applied : Cs1xPanelStatus::InvalidValue;
}

Cs1xPanelEditSnapshot Cs1xPanelBinding::editSnapshot() const noexcept {
    Cs1xPanelEditSnapshot result{};
    result.mode = static_cast<std::uint8_t>(panelModeForUi_.load(std::memory_order_acquire));
    result.selectedLayer = selectedLayerForUi_.load(std::memory_order_acquire);
    result.selectedPart = selectedPartForUi_.load(std::memory_order_acquire);
    result.parameterOffset = selectedDataParameterOffset_.load(std::memory_order_acquire);
    result.parameterValue = selectedDataParameterValue_.load(std::memory_order_acquire);
    return result;
}

bool Cs1xPanelBinding::setMidiChannel(std::uint8_t channel) noexcept {
    if (channel > 15) return false;
    midiChannel_ = channel;
    return true;
}

void Cs1xPanelBinding::setLayerValue(
    PerformanceLayer& layer, std::uint8_t offset,
    std::uint8_t value, bool updateRaw) noexcept {
    if (updateRaw && offset < layer.raw.size()) layer.raw[offset] = value;

    switch (offset) {
    case 0: layer.voiceBankMsb = value; break;
    case 1: layer.voiceBankLsb = value; break;
    case 2:
        layer.voiceNumberRaw = value;
        layer.voiceNumber = static_cast<std::uint8_t>(value + 1U);
        break;
    case 3: layer.playModeRaw = value; break;
    case 4: layer.noteShiftRaw = value; break;
    case 5: layer.detuneRaw[0] = value; break;
    case 6: layer.detuneRaw[1] = value; break;
    case 7: layer.volume = value; break;
    case 8: layer.velocitySensitivityDepth = value; break;
    case 9: layer.velocitySensitivityOffsetRaw = value; break;
    case 10: layer.panRaw = value; break;
    case 11: layer.noteLimitLow = value; break;
    case 12: layer.noteLimitHigh = value; break;
    case 13: layer.chorusSend = value; break;
    case 14: layer.reverbSend = value; break;
    case 15: layer.variationSend = value; break;
    case 16: layer.lfoKeySync = value; break;
    case 17: layer.filterCutoffRaw = value; break;
    case 18: layer.filterResonanceRaw = value; break;
    case 19: layer.ampEgAttackRaw = value; break;
    case 20: layer.ampEgDecayRaw = value; break;
    case 21: layer.ampEgReleaseRaw = value; break;
    case 22: layer.receiveNoteMuteRaw = value; break;
    case 23: layer.pitchEgInitialLevelRaw = value; break;
    case 24: layer.pitchEgAttackTimeRaw = value; break;
    case 25: layer.pitchEgReleaseTimeRaw = value; break;
    case 26: layer.pitchEgReleaseLevelRaw = value; break;
    case 27: layer.velocityLimitLow = value; break;
    case 28: layer.velocityLimitHigh = value; break;
    case 29: layer.ampEgSustainLevelRaw = value; break;
    case 30: layer.lfoSpeedRaw = value; break;
    case 31: layer.lfoWave = value; break;
    case 32: layer.lfoAmplitudeDepthRaw = value; break;
    case 33: layer.lfoPitchDepthRaw = value; break;
    case 34: layer.lfoFilterDepthRaw = value; break;
    case 35: layer.filterEgAttackRaw = value; break;
    case 36: layer.filterEgDecayRaw = value; break;
    case 37: layer.filterEgSustainRaw = value; break;
    case 38: layer.filterEgReleaseRaw = value; break;
    case 39: layer.pitchEgAttackLevelRaw = value; break;
    case 40: layer.pitchEgDecayTimeRaw = value; break;
    default: break;
    }
}

std::uint8_t Cs1xPanelBinding::layerFieldValue(
    const PerformanceLayer& layer, std::uint8_t offset) noexcept {
    switch (offset) {
    case 0: return layer.voiceBankMsb;
    case 1: return layer.voiceBankLsb;
    case 2: return layer.voiceNumberRaw;
    case 3: return layer.playModeRaw;
    case 4: return layer.noteShiftRaw;
    case 5: return layer.detuneRaw[0];
    case 6: return layer.detuneRaw[1];
    case 7: return layer.volume;
    case 8: return layer.velocitySensitivityDepth;
    case 9: return layer.velocitySensitivityOffsetRaw;
    case 10: return layer.panRaw;
    case 11: return layer.noteLimitLow;
    case 12: return layer.noteLimitHigh;
    case 13: return layer.chorusSend;
    case 14: return layer.reverbSend;
    case 15: return layer.variationSend;
    case 16: return layer.lfoKeySync;
    case 17: return layer.filterCutoffRaw;
    case 18: return layer.filterResonanceRaw;
    case 19: return layer.ampEgAttackRaw;
    case 20: return layer.ampEgDecayRaw;
    case 21: return layer.ampEgReleaseRaw;
    case 22: return layer.receiveNoteMuteRaw;
    case 23: return layer.pitchEgInitialLevelRaw;
    case 24: return layer.pitchEgAttackTimeRaw;
    case 25: return layer.pitchEgReleaseTimeRaw;
    case 26: return layer.pitchEgReleaseLevelRaw;
    case 27: return layer.velocityLimitLow;
    case 28: return layer.velocityLimitHigh;
    case 29: return layer.ampEgSustainLevelRaw;
    case 30: return layer.lfoSpeedRaw;
    case 31: return layer.lfoWave;
    case 32: return layer.lfoAmplitudeDepthRaw;
    case 33: return layer.lfoPitchDepthRaw;
    case 34: return layer.lfoFilterDepthRaw;
    case 35: return layer.filterEgAttackRaw;
    case 36: return layer.filterEgDecayRaw;
    case 37: return layer.filterEgSustainRaw;
    case 38: return layer.filterEgReleaseRaw;
    case 39: return layer.pitchEgAttackLevelRaw;
    case 40: return layer.pitchEgDecayTimeRaw;
    default: return 0;
    }
}

bool Cs1xPanelBinding::applyAssign2Value(
    PerformanceLayer& layer, std::uint8_t parameter, int delta) noexcept {
    std::uint8_t offset = 0xff;
    switch (parameter) {
    case 1: offset = 7; break;   // Volume
    case 2: offset = 4; break;   // Note Shift
    case 4: offset = 10; break;  // Pan
    case 5: offset = 13; break;  // Chorus Send
    case 6: offset = 14; break;  // Reverb Send
    case 8: offset = 8; break;   // Velocity Sensitivity Depth
    case 9: offset = 9; break;   // Velocity Sensitivity Offset
    case 10: offset = 17; break; // Filter Cutoff
    case 11: offset = 18; break; // Filter Resonance
    case 12: offset = 19; break; // AEG Attack
    case 13: offset = 20; break; // AEG Decay
    case 14: offset = 29; break; // AEG Sustain
    case 15: offset = 21; break; // AEG Release
    case 16: offset = 30; break; // LFO Speed
    case 17: offset = 32; break; // LFO AMod
    case 18: offset = 33; break; // LFO PMod
    case 19: offset = 34; break; // LFO FMod
    case 20: offset = 35; break; // FEG Attack
    case 21: offset = 36; break; // FEG Decay
    case 22: offset = 37; break; // FEG Sustain
    case 23: offset = 38; break; // FEG Release
    case 24: offset = 23; break; // PEG Initial Level
    case 25: offset = 24; break; // PEG Attack Time
    case 26: offset = 39; break; // PEG Attack Level
    case 27: offset = 40; break; // PEG Decay Time
    case 28: offset = 25; break; // PEG Release Time
    case 29: offset = 26; break; // PEG Release Level
    case 3: {
        const int detune = std::clamp(layer.detuneTenthsHz() + delta, -128, 127);
        const auto packed = static_cast<std::uint8_t>(detune + 128);
        layer.detuneRaw[0] = static_cast<std::uint8_t>((packed >> 4U) & 0x0fU);
        layer.detuneRaw[1] = static_cast<std::uint8_t>(packed & 0x0fU);
        return true;
    }
    case 7: // Oscillator Pitch is listed as non-editable.
    case 0:
    default:
        return false;
    }

    const int current = static_cast<int>(layerFieldValue(layer, offset));
    const auto next = clampLayerParameter(offset, clamp7(current + delta));
    setLayerValue(layer, offset, next, false);
    return true;
}

bool Cs1xPanelBinding::applyAssign1Value(
    PerformanceCommon& common,
    std::array<PerformanceLayer, 4>& layers,
    std::uint8_t parameter, std::uint8_t value) noexcept {
    switch (parameter) {
    case 0:
        return true; // Off
    case 1:
        common.volume = value; // Performance Level
        return true;
    case 2: {
        // Yamaha's ASSIGN1 tempo range is MIDI at the low end, then 40..240 BPM.
        if (value == 0) {
            common.arpeggiatorTempoMsb = 0;
            common.arpeggiatorTempoLsb = 0;
        } else {
            const int bpm = 40 + ((static_cast<int>(value) - 1) * 200 + 63) / 126;
            common.arpeggiatorTempoMsb = static_cast<std::uint8_t>((bpm >> 7) & 0x7f);
            common.arpeggiatorTempoLsb = static_cast<std::uint8_t>(bpm & 0x7f);
        }
        return true;
    }
    case 3:
        common.arpeggiatorType = static_cast<std::uint8_t>(
            (static_cast<unsigned>(value) * 32U) / 128U);
        return true;
    case 4:
        common.arpeggiatorSubdivision = static_cast<std::uint8_t>(
            (static_cast<unsigned>(value) * 10U) / 128U);
        return true;
    case 5: common.modulationWheelFilterControl = value; return true;
    case 6: common.modulationWheelLfoPitchDepth = value; return true;
    case 7: common.modulationWheelLfoFilterDepth = value; return true;
    case 8: common.pitchBendControl = value; return true;
    case 9: common.footControllerFilterControl = value; return true;
    case 10: common.footControllerLfoFilterDepth = value; return true;
    case 11: common.footControllerVariationDepth = value; return true;
    case 12: common.portamentoTime = value; return true;
    case 13: // FEG Decay Time; ASSIGN1 applies to all Layers.
    case 14: // AEG Decay Time; ASSIGN1 applies to all Layers.
    case 18: // Chorus Send; ASSIGN1 applies to all Layers.
    case 19: // Reverb Send; ASSIGN1 applies to all Layers.
    case 20: // Pan; ASSIGN1 applies to all Layers.
    case 21: // LFO Speed; ASSIGN1 applies to all Layers.
    case 22: // LFO PMod; ASSIGN1 applies to all Layers.
    case 24: // LFO AMod; ASSIGN1 applies to all Layers.
    case 25: // LFO FMod; ASSIGN1 applies to all Layers.
    case 26: // FEG Attack; ASSIGN1 applies to all Layers.
    case 27: // FEG Sustain; ASSIGN1 applies to all Layers.
        break;
    case 15:
        common.sendChorusToReverb = value;
        return true;
    case 17: // Combined Reverb and Chorus Send.
        for (auto& layer : layers) {
            setLayerValue(layer, 13, value, false);
            setLayerValue(layer, 14, value, false);
        }
        return true;
    case 16: // Variation Control needs its effect-parameter destination map.
    case 23: // Vibrato Delay is not present in the decoded layer model yet.
    case 28: // FEG velocity sensitivity is not decoded as a typed field yet.
    case 29: // Oscillator Pitch is read-only in the panel assignment list.
    default:
        return false;
    }

    std::uint8_t offset = 0xff;
    switch (parameter) {
    case 13: offset = 36; break;
    case 14: offset = 20; break;
    case 18: offset = 13; break;
    case 19: offset = 14; break;
    case 20: offset = 10; break;
    case 21: offset = 30; break;
    case 22: offset = 33; break;
    case 24: offset = 32; break;
    case 25: offset = 34; break;
    case 26: offset = 35; break;
    case 27: offset = 37; break;
    default: return false;
    }
    for (auto& layer : layers) setLayerValue(layer, offset, value, false);
    return true;
}

void Cs1xPanelBinding::attachVoiceDispatcher(
    Swp00VoiceDispatcher* dispatcher) noexcept {
    voiceDispatcher_ = dispatcher;
    refreshActivePerformanceVoices();
}

void Cs1xPanelBinding::refreshActivePerformanceVoices() noexcept {
    if (voiceDispatcher_ && mode_ == Cs1xPanelMode::Performance)
        (void)voiceDispatcher_->refreshHeldPerformanceControls(performance_);
}

void Cs1xPanelBinding::rebuildPerformance() noexcept {
    performance_.common = baseCommon_;
    performance_.layers = baseLayers_;
    performance_.common.knobValues = knobValues_;

    for (auto& layer : performance_.layers) {
        const int attack = static_cast<int>(layer.ampEgAttackRaw) +
                           centered(knobValues_[0]);
        const int release = static_cast<int>(layer.ampEgReleaseRaw) +
                            centered(knobValues_[1]);
        const int cutoff = static_cast<int>(layer.filterCutoffRaw) +
                           centered(knobValues_[3]);
        const int resonance = static_cast<int>(layer.filterResonanceRaw) +
                              centered(knobValues_[4]);
        setLayerValue(layer, 19, clamp7(attack), false);
        setLayerValue(layer, 21, clamp7(release), false);
        setLayerValue(layer, 17, clamp7(cutoff), false);
        setLayerValue(layer, 18, clamp7(resonance), false);
    }

    assign1Supported_ = applyAssign1Value(
        performance_.common, performance_.layers,
        performance_.common.knob3Parameter, knobValues_[2]);

    assign2Supported_ = true;
    const int knobDisplacement = centered(knobValues_[5]);
    for (std::size_t assignmentIndex = 0;
         assignmentIndex < performance_.common.knob6Parameters.size();
         ++assignmentIndex) {
        const auto& assignment = performance_.common.knob6Parameters[assignmentIndex];
        const std::uint8_t layerIndex = assignment[0];
        const std::uint8_t parameter = assignment[1];
        if (parameter == 0) continue;
        if (layerIndex >= performance_.layers.size()) {
            assign2Supported_ = false;
            continue;
        }
        const int sensitivity = std::clamp(
            centered(performance_.common.knob6Sensitivity[assignmentIndex]),
            -32, 32);
        const int delta = roundedDivide32(knobDisplacement * sensitivity);
        if (!applyAssign2Value(performance_.layers[layerIndex], parameter, delta))
            assign2Supported_ = false;
    }
    refreshActivePerformanceVoices();
}

Cs1xPanelStatus Cs1xPanelBinding::setKnob(
    Cs1xPanelKnob knob, std::uint8_t value) noexcept {
    if (value > 127) return Cs1xPanelStatus::InvalidValue;

    if (knob == Cs1xPanelKnob::OutputVolume) {
        masterVolume_ = value;
        return Cs1xPanelStatus::Applied;
    }

    if (mode_ == Cs1xPanelMode::Utility)
        return Cs1xPanelStatus::UnsupportedMode;
    if (mode_ == Cs1xPanelMode::Performance && sceneLocked_)
        return Cs1xPanelStatus::SceneLocked;

    if (mode_ == Cs1xPanelMode::Multi) {
        std::uint8_t offset = 0xff;
        switch (knob) {
        case Cs1xPanelKnob::Attack: offset = 0x1a; break;
        case Cs1xPanelKnob::Release: offset = 0x1c; break;
        case Cs1xPanelKnob::Cutoff: offset = 0x18; break;
        case Cs1xPanelKnob::Resonance: offset = 0x19; break;
        case Cs1xPanelKnob::Assign1:
        case Cs1xPanelKnob::Assign2:
            return Cs1xPanelStatus::UnsupportedMode;
        case Cs1xPanelKnob::OutputVolume:
            return Cs1xPanelStatus::Applied;
        }
        const auto result = setMultiPartParameter(offset, value);
        return result.applied() ? Cs1xPanelStatus::Applied
                                : Cs1xPanelStatus::InvalidValue;
    }

    std::size_t index = 0;
    switch (knob) {
    case Cs1xPanelKnob::Attack: index = 0; break;
    case Cs1xPanelKnob::Release: index = 1; break;
    case Cs1xPanelKnob::Assign1: index = 2; break;
    case Cs1xPanelKnob::Cutoff: index = 3; break;
    case Cs1xPanelKnob::Resonance: index = 4; break;
    case Cs1xPanelKnob::Assign2: index = 5; break;
    case Cs1xPanelKnob::OutputVolume: return Cs1xPanelStatus::Applied;
    }
    knobValues_[index] = value;
    rebuildPerformance();

    if (knob == Cs1xPanelKnob::Assign1 && !assign1Supported_)
        return Cs1xPanelStatus::UnsupportedAssignment;
    if (knob == Cs1xPanelKnob::Assign2 && !assign2Supported_)
        return Cs1xPanelStatus::UnsupportedAssignment;
    return Cs1xPanelStatus::Applied;
}

Cs1xPanelStatus Cs1xPanelBinding::recallScene(std::uint8_t scene) noexcept {
    if (scene > 1) return Cs1xPanelStatus::InvalidValue;
    if (mode_ != Cs1xPanelMode::Performance)
        return Cs1xPanelStatus::UnsupportedMode;
    const auto& values = scene == 0 ? baseCommon_.scene1 : baseCommon_.scene2;
    knobValues_ = values;
    activeScene_ = scene;
    sceneMorphValue_ = scene == 0 ? 0 : 127;
    sceneLocked_ = true;
    rebuildPerformance();
    return (!assign1Supported_ || !assign2Supported_)
        ? Cs1xPanelStatus::UnsupportedAssignment
        : Cs1xPanelStatus::Applied;
}

Cs1xPanelStatus Cs1xPanelBinding::storeScene(std::uint8_t scene) noexcept {
    if (scene > 1) return Cs1xPanelStatus::InvalidValue;
    if (mode_ != Cs1xPanelMode::Performance)
        return Cs1xPanelStatus::UnsupportedMode;
    if (scene == 0) baseCommon_.scene1 = knobValues_;
    else baseCommon_.scene2 = knobValues_;
    activeScene_ = 0xff;
    sceneLocked_ = false;
    rebuildPerformance();
    return Cs1xPanelStatus::Applied;
}

Cs1xPanelStatus Cs1xPanelBinding::setSceneMorph(std::uint8_t value) noexcept {
    if (value > 127) return Cs1xPanelStatus::InvalidValue;
    if (mode_ != Cs1xPanelMode::Performance)
        return Cs1xPanelStatus::UnsupportedMode;
    sceneMorphValue_ = value;
    sceneLocked_ = true;
    activeScene_ = 0xfe; // Both Scene memories are blended by MW/Foot Controller.
    for (std::size_t i = 0; i < knobValues_.size(); ++i)
        knobValues_[i] = interpolate7(baseCommon_.scene1[i], baseCommon_.scene2[i], value);
    rebuildPerformance();
    return (!assign1Supported_ || !assign2Supported_)
        ? Cs1xPanelStatus::UnsupportedAssignment
        : Cs1xPanelStatus::Applied;
}

void Cs1xPanelBinding::clearSceneSelection() noexcept {
    sceneLocked_ = false;
    activeScene_ = 0xff;
    sceneMorphValue_ = 0;
    knobValues_ = baseCommon_.knobValues;
    rebuildPerformance();
}

Cs1xPanelStatus Cs1xPanelBinding::setPerformanceLayerParameter(
    std::uint8_t layer, std::uint8_t offset,
    std::uint8_t value) noexcept {
    if (layer >= baseLayers_.size() || offset >= 0x29)
        return Cs1xPanelStatus::InvalidSelection;
    if (value > 127) return Cs1xPanelStatus::InvalidValue;

    if ((offset == 5 || offset == 6) && value > 0x0f)
        return Cs1xPanelStatus::InvalidValue;
    if (offset == 4 && (value < 0x28 || value > 0x58))
        return Cs1xPanelStatus::InvalidValue;
    if (offset == 3 && value > 1) return Cs1xPanelStatus::InvalidValue;
    if (offset == 16 && value > 2) return Cs1xPanelStatus::InvalidValue;
    if (offset == 22 && value > 1) return Cs1xPanelStatus::InvalidValue;
    if (offset == 31 && value > 3) return Cs1xPanelStatus::InvalidValue;
    if (offset == 32 && (value < 0x21 || value > 0x5f))
        return Cs1xPanelStatus::InvalidValue;
    if (offset == 33 && value < 0x01)
        return Cs1xPanelStatus::InvalidValue;
    if (offset == 34 && (value < 0x31 || value > 0x4f))
        return Cs1xPanelStatus::InvalidValue;

    const auto& current = baseLayers_[layer];
    if (offset == 11 && value > current.noteLimitHigh)
        return Cs1xPanelStatus::InvalidValue;
    if (offset == 12 && value < current.noteLimitLow)
        return Cs1xPanelStatus::InvalidValue;
    if (offset == 27 && value > current.velocityLimitHigh)
        return Cs1xPanelStatus::InvalidValue;
    if (offset == 28 && value < current.velocityLimitLow)
        return Cs1xPanelStatus::InvalidValue;

    auto& target = baseLayers_[layer];
    setLayerValue(target, offset, value, true);
    rebuildPerformance();
    if (selectedDataParameterOffset_.load(std::memory_order_relaxed) == offset)
        selectedDataParameterValue_.store(value, std::memory_order_release);
    return Cs1xPanelStatus::Applied;
}

MultiPartUpdateResult Cs1xPanelBinding::setMultiPartParameter(
    std::uint8_t offset, std::uint8_t value) noexcept {
    auto* part = multi_.findPart(selectedPart_);
    if (!part) {
        MultiPartUpdateResult result{};
        result.status = MultiPartUpdateStatus::InvalidPart;
        result.partIndex = selectedPart_;
        return result;
    }
    auto result = part->applyParameterChange(offset, &value, 1);
    if (result.applied()) {
        if (selectedDataParameterOffset_.load(std::memory_order_relaxed) == offset)
            selectedDataParameterValue_.store(value, std::memory_order_release);
        if (voiceDispatcher_ && mode_ == Cs1xPanelMode::Multi) {
            (void)voiceDispatcher_->refreshMultiPartMixer(multi_, midiChannel_);
            (void)voiceDispatcher_->refreshHeldMultiPartToneControls(multi_, midiChannel_);
        }
    }
    return result;
}

void Cs1xPanelBinding::refreshPerformanceBase() noexcept {
    baseCommon_ = performance_.common;
    baseLayers_ = performance_.layers;
    knobValues_ = baseCommon_.knobValues;
    selectedLayerForUi_.store(selectedLayer_, std::memory_order_release);
    selectedPartForUi_.store(selectedPart_, std::memory_order_release);
    panelModeForUi_.store(mode_, std::memory_order_release);
    selectedDataParameterValue_.store(
        layerFieldValue(baseLayers_[selectedLayer_],
            selectedDataParameterOffset_.load(std::memory_order_relaxed)),
        std::memory_order_release);
    rebuildPerformance();
}

Cs1xPanelSnapshot Cs1xPanelBinding::snapshot() const {
    Cs1xPanelSnapshot result{};
    result.mode = mode_;
    result.audioMode = audioMode_.load(std::memory_order_acquire);
    result.midiChannel = midiChannel_;
    result.selectedLayer = selectedLayer_;
    result.selectedPart = selectedPart_;
    result.masterVolume = masterVolume_;
    result.outputGain = outputGain();
    result.activeScene = activeScene_;
    result.knobValues = knobValues_;
    result.assign1Parameter = performance_.common.knob3Parameter;
    result.assign2Parameters = performance_.common.knob6Parameters;
    result.assign2Sensitivity = performance_.common.knob6Sensitivity;
    result.performanceLevel = performance_.common.volume;
    result.selectedLayerVolume = performance_.layers[selectedLayer_].volume;
    result.assign1Supported = assign1Supported_;
    result.assign2Supported = assign2Supported_;
    result.sceneLocked = sceneLocked_;
    result.sceneMorphValue = sceneMorphValue_;

    for (const auto character : performance_.common.name) {
        if (character == 0 || character == ' ') break;
        result.performanceName.push_back(static_cast<char>(character));
    }

    if (const auto* part = multi_.findPart(selectedPart_)) {
        result.selectedPartVolume = part->volume();
        result.selectedPartPan = part->panRaw();
    }
    return result;
}

float Cs1xPanelBinding::outputGain() const noexcept {
    return static_cast<float>(masterVolume_) / 127.0f;
}

void Cs1xPanelBinding::applyOutputGain(
    float* left, float* right, std::size_t frames) const noexcept {
    if (!left || !right) return;
    const float gain = outputGain();
    if (gain == 1.0f) return;
    for (std::size_t frame = 0; frame < frames; ++frame) {
        left[frame] *= gain;
        right[frame] *= gain;
    }
}

bool Cs1xPanelBinding::queuePanelNote(
    Swp00MidiEventQueue& queue, std::uint64_t frame,
    std::uint8_t note, bool pressed, std::uint8_t velocity,
    const std::array<std::uint8_t, 4>& releaseSpeedByLayer,
    const std::array<std::uint8_t, 16>& releaseSpeedByPart) const noexcept {
    if (pressed)
        return queueNoteOn(queue, frame, note, velocity,
                           releaseSpeedByLayer, releaseSpeedByPart);
    return queueNoteOff(queue, frame, note,
                        releaseSpeedByLayer, releaseSpeedByPart);
}

bool Cs1xPanelBinding::queuePanelControl(
    Swp00MidiEventQueue& queue, std::uint64_t frame,
    std::string_view controlName, std::uint8_t value) const noexcept {
    Swp00PanelControl control{};
    if (!decodePanelControlName(controlName, control) ||
        !validPanelControlValue(control, value))
        return false;
    Swp00ScheduledMidiEvent event{};
    event.type = Swp00MidiEventType::PanelControl;
    event.absoluteFrame = frame;
    event.panelControl = control;
    event.value = value;
    return queue.enqueue(event);
}

bool Cs1xPanelBinding::queuePanelPitchBend(
    Swp00MidiEventQueue& queue, std::uint64_t frame,
    std::uint16_t value14) const noexcept {
    if (value14 > 0x3fffU) return false;
    const auto lsb = static_cast<std::uint8_t>(value14 & 0x7fU);
    const auto msb = static_cast<std::uint8_t>((value14 >> 7U) & 0x7fU);
    return queuePitchBend(queue, frame, lsb, msb);
}

bool Cs1xPanelBinding::queuePanelModulation(
    Swp00MidiEventQueue& queue, std::uint64_t frame,
    std::uint8_t value) const noexcept {
    return queueControlChange(queue, frame, 1, value);
}

bool Cs1xPanelBinding::queueNoteOn(
    Swp00MidiEventQueue& queue, std::uint64_t frame,
    std::uint8_t note, std::uint8_t velocity,
    const std::array<std::uint8_t, 4>& releaseSpeedByLayer,
    const std::array<std::uint8_t, 16>& releaseSpeedByPart) const noexcept {
    if (note > 127 || velocity > 127) return false;
    Swp00ScheduledMidiEvent event{};
    event.type = Swp00MidiEventType::NoteOn;
    event.absoluteFrame = frame;
    event.midiChannel = midiChannel_;
    event.note = note;
    event.value = velocity;
    event.releaseSpeedByLayer = releaseSpeedByLayer;
    event.releaseSpeedByPart = releaseSpeedByPart;
    return queue.enqueue(event);
}

bool Cs1xPanelBinding::queueNoteOff(
    Swp00MidiEventQueue& queue, std::uint64_t frame,
    std::uint8_t note,
    const std::array<std::uint8_t, 4>& releaseSpeedByLayer,
    const std::array<std::uint8_t, 16>& releaseSpeedByPart) const noexcept {
    if (note > 127) return false;
    Swp00ScheduledMidiEvent event{};
    event.type = Swp00MidiEventType::NoteOff;
    event.absoluteFrame = frame;
    event.midiChannel = midiChannel_;
    event.note = note;
    event.releaseSpeedByLayer = releaseSpeedByLayer;
    event.releaseSpeedByPart = releaseSpeedByPart;
    return queue.enqueue(event);
}

bool Cs1xPanelBinding::queueControlChange(
    Swp00MidiEventQueue& queue, std::uint64_t frame,
    std::uint8_t controller, std::uint8_t value) const noexcept {
    if (controller > 127 || value > 127) return false;
    Swp00ScheduledMidiEvent event{};
    event.type = Swp00MidiEventType::ControlChange;
    event.absoluteFrame = frame;
    event.midiChannel = midiChannel_;
    event.controller = controller;
    event.value = value;
    return queue.enqueue(event);
}

bool Cs1xPanelBinding::queuePitchBend(
    Swp00MidiEventQueue& queue, std::uint64_t frame,
    std::uint8_t lsb, std::uint8_t msb) const noexcept {
    if (lsb > 127 || msb > 127) return false;
    Swp00ScheduledMidiEvent event{};
    event.type = Swp00MidiEventType::PitchBend;
    event.absoluteFrame = frame;
    event.midiChannel = midiChannel_;
    event.valueLsb = lsb;
    event.value = msb;
    return queue.enqueue(event);
}

bool Cs1xPanelBinding::queueChannelAftertouch(
    Swp00MidiEventQueue& queue, std::uint64_t frame,
    std::uint8_t pressure) const noexcept {
    if (pressure > 127) return false;
    Swp00ScheduledMidiEvent event{};
    event.type = Swp00MidiEventType::ChannelAftertouch;
    event.absoluteFrame = frame;
    event.midiChannel = midiChannel_;
    event.value = pressure;
    return queue.enqueue(event);
}

bool Cs1xPanelBinding::queueKeyAftertouch(
    Swp00MidiEventQueue& queue, std::uint64_t frame,
    std::uint8_t note, std::uint8_t pressure) const noexcept {
    if (note > 127 || pressure > 127) return false;
    Swp00ScheduledMidiEvent event{};
    event.type = Swp00MidiEventType::KeyAftertouch;
    event.absoluteFrame = frame;
    event.midiChannel = midiChannel_;
    event.note = note;
    event.value = pressure;
    return queue.enqueue(event);
}

bool Cs1xPanelBinding::queueProgramChange(
    Swp00MidiEventQueue& queue, std::uint64_t frame,
    std::uint8_t program) const noexcept {
    if (program > 127) return false;
    Swp00ScheduledMidiEvent event{};
    event.type = Swp00MidiEventType::ProgramChange;
    event.absoluteFrame = frame;
    event.midiChannel = midiChannel_;
    event.value = program;
    return queue.enqueue(event);
}


bool Cs1xPanelBinding::queuePanelNote(
    Swp00MidiEventSpscQueue& queue, std::uint64_t frame,
    std::uint8_t note, bool pressed, std::uint8_t velocity,
    const std::array<std::uint8_t, 4>& releaseSpeedByLayer,
    const std::array<std::uint8_t, 16>& releaseSpeedByPart) const noexcept {
    if (pressed)
        return queueNoteOn(queue, frame, note, velocity,
                           releaseSpeedByLayer, releaseSpeedByPart);
    return queueNoteOff(queue, frame, note,
                        releaseSpeedByLayer, releaseSpeedByPart);
}

bool Cs1xPanelBinding::queuePanelControl(
    Swp00MidiEventSpscQueue& queue, std::uint64_t frame,
    std::string_view controlName, std::uint8_t value) const noexcept {
    Swp00PanelControl control{};
    if (!decodePanelControlName(controlName, control) ||
        !validPanelControlValue(control, value))
        return false;
    Swp00ScheduledMidiEvent event{};
    event.type = Swp00MidiEventType::PanelControl;
    event.absoluteFrame = frame;
    event.panelControl = control;
    event.value = value;
    return queue.enqueue(event);
}

bool Cs1xPanelBinding::queuePanelPitchBend(
    Swp00MidiEventSpscQueue& queue, std::uint64_t frame,
    std::uint16_t value14) const noexcept {
    if (value14 > 0x3fffU) return false;
    return queuePitchBend(
        queue, frame,
        static_cast<std::uint8_t>(value14 & 0x7fU),
        static_cast<std::uint8_t>((value14 >> 7U) & 0x7fU));
}

bool Cs1xPanelBinding::queuePanelModulation(
    Swp00MidiEventSpscQueue& queue, std::uint64_t frame,
    std::uint8_t value) const noexcept {
    return queueControlChange(queue, frame, 1, value);
}

bool Cs1xPanelBinding::queueNoteOn(
    Swp00MidiEventSpscQueue& queue, std::uint64_t frame,
    std::uint8_t note, std::uint8_t velocity,
    const std::array<std::uint8_t, 4>& releaseSpeedByLayer,
    const std::array<std::uint8_t, 16>& releaseSpeedByPart) const noexcept {
    if (note > 127 || velocity > 127) return false;
    Swp00ScheduledMidiEvent event{};
    event.type = Swp00MidiEventType::NoteOn;
    event.absoluteFrame = frame;
    event.note = note;
    event.value = velocity;
    event.releaseSpeedByLayer = releaseSpeedByLayer;
    event.releaseSpeedByPart = releaseSpeedByPart;
    return submitPanelEvent(queue, event);
}

bool Cs1xPanelBinding::queueNoteOff(
    Swp00MidiEventSpscQueue& queue, std::uint64_t frame,
    std::uint8_t note,
    const std::array<std::uint8_t, 4>& releaseSpeedByLayer,
    const std::array<std::uint8_t, 16>& releaseSpeedByPart) const noexcept {
    if (note > 127) return false;
    Swp00ScheduledMidiEvent event{};
    event.type = Swp00MidiEventType::NoteOff;
    event.absoluteFrame = frame;
    event.note = note;
    event.releaseSpeedByLayer = releaseSpeedByLayer;
    event.releaseSpeedByPart = releaseSpeedByPart;
    return submitPanelEvent(queue, event);
}

bool Cs1xPanelBinding::queueControlChange(
    Swp00MidiEventSpscQueue& queue, std::uint64_t frame,
    std::uint8_t controller, std::uint8_t value) const noexcept {
    if (controller > 127 || value > 127) return false;
    Swp00ScheduledMidiEvent event{};
    event.type = Swp00MidiEventType::ControlChange;
    event.absoluteFrame = frame;
    event.controller = controller;
    event.value = value;
    return submitPanelEvent(queue, event);
}

bool Cs1xPanelBinding::queuePitchBend(
    Swp00MidiEventSpscQueue& queue, std::uint64_t frame,
    std::uint8_t lsb, std::uint8_t msb) const noexcept {
    if (lsb > 127 || msb > 127) return false;
    Swp00ScheduledMidiEvent event{};
    event.type = Swp00MidiEventType::PitchBend;
    event.absoluteFrame = frame;
    event.valueLsb = lsb;
    event.value = msb;
    return submitPanelEvent(queue, event);
}

bool Cs1xPanelBinding::queueChannelAftertouch(
    Swp00MidiEventSpscQueue& queue, std::uint64_t frame,
    std::uint8_t pressure) const noexcept {
    if (pressure > 127) return false;
    Swp00ScheduledMidiEvent event{};
    event.type = Swp00MidiEventType::ChannelAftertouch;
    event.absoluteFrame = frame;
    event.value = pressure;
    return submitPanelEvent(queue, event);
}

bool Cs1xPanelBinding::queueKeyAftertouch(
    Swp00MidiEventSpscQueue& queue, std::uint64_t frame,
    std::uint8_t note, std::uint8_t pressure) const noexcept {
    if (note > 127 || pressure > 127) return false;
    Swp00ScheduledMidiEvent event{};
    event.type = Swp00MidiEventType::KeyAftertouch;
    event.absoluteFrame = frame;
    event.note = note;
    event.value = pressure;
    return submitPanelEvent(queue, event);
}

bool Cs1xPanelBinding::queueProgramChange(
    Swp00MidiEventSpscQueue& queue, std::uint64_t frame,
    std::uint8_t program) const noexcept {
    if (program > 127) return false;
    Swp00ScheduledMidiEvent event{};
    event.type = Swp00MidiEventType::ProgramChange;
    event.absoluteFrame = frame;
    event.value = program;
    return submitPanelEvent(queue, event);
}

} // namespace cs1x
