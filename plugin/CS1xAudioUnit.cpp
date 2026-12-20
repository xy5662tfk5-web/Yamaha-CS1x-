#include "cs1x/cs1x_runtime_session.hpp"
#include "cs1x/midi_keyboard_state.hpp"

#include <AudioUnitSDK/AUBase.h>
#include <AudioUnitSDK/AUPlugInDispatch.h>
#include <AudioUnitSDK/MusicDeviceBase.h>

#include <AudioToolbox/AudioToolbox.h>
#include <AudioUnit/AudioUnit.h>
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <exception>
#include <cstdio>
#include <limits>
#include <memory>
#include <string>
#include <stdexcept>
#include <vector>

extern "C" void* CS1xAudioUnitFactory(const AudioComponentDescription*);

namespace {
constexpr AudioUnitParameterID kMasterLevel = 0;
constexpr AudioUnitParameterID kAttack = 1;
constexpr AudioUnitParameterID kRelease = 2;
constexpr AudioUnitParameterID kWaveform = 3;
constexpr AudioUnitParameterID kCutoff = 4;
constexpr AudioUnitParameterID kResonance = 5;
constexpr AudioUnitParameterID kAssign1 = 6;
constexpr AudioUnitParameterID kAssign2 = 7;
constexpr AudioUnitParameterID kAssignSelector = 8;
constexpr AudioUnitParameterID kDspPreview = 9;
constexpr AudioUnitParameterID kSceneSelector = 10;
constexpr AudioUnitParameterID kPanelMode = 11;
constexpr AudioUnitParameterID kPartSelector = 12;
constexpr AudioUnitParameterID kParameterCount = 13;
constexpr std::size_t kMaxVoices = 32;
constexpr double kTau = 6.28318530717958647692;

struct Voice {
    bool occupied{};
    bool releasing{};
    UInt8 channel{};
    UInt8 note{};
    UInt8 velocity{};
    UInt32 startFrame{};
    UInt32 releaseFrame{};
    double phase{};
    double frequency{};
    float envelope{};
    UInt64 age{};
};

CFURLRef copyEditorBundleURL() {
    Dl_info location{};
    if (dladdr(reinterpret_cast<const void*>(&CS1xAudioUnitFactory), &location) == 0 ||
        location.dli_fname == nullptr) return nullptr;

    std::string path(location.dli_fname);
    const auto binarySlash = path.find_last_of('/');
    if (binarySlash == std::string::npos) return nullptr;
    path.resize(binarySlash);
    const auto contentsSlash = path.find_last_of('/');
    if (contentsSlash == std::string::npos) return nullptr;
    path.resize(contentsSlash);
    path += "/Resources/CS1xAUView.bundle";

    return CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, reinterpret_cast<const UInt8*>(path.c_str()),
        static_cast<CFIndex>(path.size()), true);
}
} // namespace

class CS1xAudioUnit final : public ausdk::MusicDeviceBase {
    using Base = ausdk::MusicDeviceBase;

public:
    explicit CS1xAudioUnit(AudioComponentInstance instance) : Base(instance, 0, 1) {}

    ~CS1xAudioUnit() override {
        clearFactoryPresetCatalog();
    }

    bool StreamFormatWritable(AudioUnitScope, AudioUnitElement) override { return true; }
    bool CanScheduleParameters() const noexcept AUSDK_RTSAFE override { return true; }

    UInt32 SupportedNumChannels(const AUChannelInfo** outInfo) override {
        static const AUChannelInfo channels[] = {{0, 2}, {0, 1}};
        if (outInfo != nullptr) *outInfo = channels;
        return 2;
    }

    void PostConstructor() override {
        Globals()->UseIndexedParameters(kParameterCount);
        Globals()->SetParameter(kMasterLevel, 96.0f);
        Globals()->SetParameter(kAttack, 12.0f);
        Globals()->SetParameter(kRelease, 48.0f);
        Globals()->SetParameter(kWaveform, 0.0f);
        Globals()->SetParameter(kCutoff, 64.0f);
        Globals()->SetParameter(kResonance, 0.0f);
        Globals()->SetParameter(kAssign1, 64.0f);
        Globals()->SetParameter(kAssign2, 64.0f);
        Globals()->SetParameter(kAssignSelector, 0.0f);
        Globals()->SetParameter(kDspPreview, 0.0f);
        Globals()->SetParameter(kSceneSelector, 2.0f);
        Globals()->SetParameter(kPanelMode, 0.0f);

    }

    OSStatus Initialize() override {
        // Keep AU construction cheap. Logic may instantiate several copies while
        // scanning, validating and building tracks; disk I/O, ROM validation and
        // SWP00 address-space materialization belong to Initialize(), not the
        // factory/constructor path. Every AU still owns its own session and DSP.
        const OSStatus status = Base::Initialize();
        if (status != noErr || runtimeLoadAttempted_)
            return status;

        runtimeLoadAttempted_ = true;
        try {
            const auto bundleDirectory = cs1x::defaultCs1xRuntimeBundleDirectory();
            if (!bundleDirectory.empty()) {
                auto session = std::make_unique<cs1x::Cs1xRuntimeSession>();
                std::string loadError;
                // The AU intentionally accepts hypothesis-only cross-model reference
                // bundles as well as evidence-verified CS1x bundles. Keep their ROM, bus,
                // sample, root-pitch and voice-control provenance in the bundle itself;
                // an experimental bundle is not an authenticated CS1x factory map.
                if (session->loadBundleDirectory(bundleDirectory, true, &loadError)) {
                    runtimeSession_ = std::move(session);
                    Globals()->SetParameter(
                        kDspPreview,
                        static_cast<AudioUnitParameterValue>(
                            runtimeSession_->dspPreviewPreset()));
                    const auto userPerformanceDirectory =
                        cs1x::defaultCs1xPerformanceLibraryDirectory();
                    std::string importError;
                    if (!runtimeSession_->loadPerformanceLibraryDirectory(
                            userPerformanceDirectory, &importError)) {
                        std::fprintf(stderr,
                            "CS1x AU: User Performance library import failed: %s\n",
                            importError.c_str());
                    }
                } else {
                    std::fprintf(stderr, "CS1x AU: runtime bundle not activated: %s\n",
                                 loadError.c_str());
                }
            }
        } catch (const std::exception& exception) {
            // Never allow file-system, parser or allocation exceptions from a
            // second AU instance's Runtime Bundle activation to escape into the
            // DAW's Audio Unit lifecycle. The instance remains usable in the
            // clearly-labelled audition fallback mode.
            std::fprintf(stderr,
                         "CS1x AU: runtime bundle activation threw; using audition fallback: %s\n",
                         exception.what());
            runtimeSession_.reset();
        } catch (...) {
            std::fprintf(stderr,
                         "CS1x AU: runtime bundle activation threw an unknown exception; using audition fallback\n");
            runtimeSession_.reset();
        }

        try {
            buildFactoryPresetCatalog();
            if (!factoryPresets_.empty()) {
                // A RuntimeBundle may contain many imported Performance
                // records whose AWM2 selectors are not covered by its voice
                // map. Never replace the bundle's already-validated initial
                // Performance with factoryPresets_.front() blindly: the first
                // visible slot can be present but explicitly unplayable.
                const auto isPlayablePreset = [this](const AUPreset& preset) {
                    if (!runtimeSession_ || preset.presetNumber < 0)
                        return false;
                    const auto number =
                        static_cast<std::uint32_t>(preset.presetNumber);
                    const auto bankIndex = number / 128U;
                    const auto slot = number % 128U;
                    return bankIndex <= 255U &&
                        runtimeSession_->isPerformanceSlotAvailable(
                            bankIndex, slot);
                };

                auto selectedPreset = factoryPresets_.end();
                const auto currentBank =
                    runtimeSession_
                        ? runtimeSession_->currentPerformanceBankIndex() : -1;
                const auto currentSlot =
                    runtimeSession_
                        ? runtimeSession_->currentPerformanceSlot() : -1;

                // Prefer the session's already-resolved compatible selection.
                // This preserves a valid initial single-Performance runtime
                // and prevents the host UI from displaying a different slot.
                if (currentBank >= 0 && currentSlot >= 0) {
                    const auto currentNumber =
                        static_cast<std::uint32_t>(currentBank) * 128U +
                        static_cast<std::uint32_t>(currentSlot);
                    selectedPreset = std::find_if(
                        factoryPresets_.begin(), factoryPresets_.end(),
                        [&isPlayablePreset, currentNumber](const AUPreset& preset) {
                            return preset.presetNumber ==
                                       static_cast<SInt32>(currentNumber) &&
                                   isPlayablePreset(preset);
                        });
                }

                // If the bundle's initial Performance is not represented in
                // its bank catalog, choose the first genuinely mapped slot.
                if (selectedPreset == factoryPresets_.end()) {
                    selectedPreset = std::find_if(
                        factoryPresets_.begin(), factoryPresets_.end(),
                        isPlayablePreset);
                }

                if (selectedPreset != factoryPresets_.end()) {
                    const auto number =
                        static_cast<std::uint32_t>(selectedPreset->presetNumber);
                    const auto selectedBank =
                        static_cast<std::int16_t>(number / 128U);
                    const auto selectedSlot =
                        static_cast<std::int16_t>(number % 128U);
                    if (currentBank == selectedBank &&
                        currentSlot == selectedSlot) {
                        (void)SetAFactoryPresetAsCurrent(*selectedPreset);
                    } else {
                        (void)NewFactoryPresetSet(*selectedPreset);
                    }
                } else {
                    // Keep the RuntimeBundle's initial Performance (validated
                    // during load) rather than forcing an unmapped bank entry.
                    std::fprintf(stderr,
                        "CS1x AU: no playable Performance bank slot was found; "
                        "preserving the bundle's initial Performance instead "
                        "of auto-selecting an AWM2 MAP MISSING slot\n");
                }
                PropertyChanged(kAudioUnitProperty_FactoryPresets,
                                kAudioUnitScope_Global, 0);
            }
        } catch (const std::exception& exception) {
            clearFactoryPresetCatalog();
            std::fprintf(stderr,
                         "CS1x AU: could not build Performance preset list: %s\n",
                         exception.what());
        } catch (...) {
            clearFactoryPresetCatalog();
            std::fprintf(stderr,
                         "CS1x AU: could not build Performance preset list (unknown error)\n");
        }
        return noErr;
    }

    OSStatus GetPresets(CFArrayRef* outData) const override {
        // AUBase asks with a null output pointer first to test support.
        if (outData == nullptr) return noErr;

        CFMutableArrayRef presets = CFArrayCreateMutable(
            kCFAllocatorDefault,
            static_cast<CFIndex>(factoryPresets_.size()),
            nullptr);
        if (presets == nullptr)
            return kAudioUnitErr_InvalidPropertyValue;

        // AUPreset is a POD host ABI structure, not a CF object. Keep the
        // backing vector and each CFString alive for this AU instance.
        for (const auto& preset : factoryPresets_)
            CFArrayAppendValue(presets, &preset);
        *outData = presets;
        return noErr;
    }

    OSStatus NewFactoryPresetSet(
        const AUPreset& requestedPreset) override {
        if (!runtimeSession_ || !runtimeSession_->ready() ||
            requestedPreset.presetNumber < 0)
            return kAudioUnitErr_InvalidPropertyValue;

        const auto found = std::find_if(
            factoryPresets_.begin(), factoryPresets_.end(),
            [&requestedPreset](const AUPreset& preset) {
                return preset.presetNumber == requestedPreset.presetNumber;
            });
        if (found == factoryPresets_.end())
            return kAudioUnitErr_InvalidPropertyValue;

        const auto presetNumber =
            static_cast<std::uint32_t>(found->presetNumber);
        const auto bankIndex = presetNumber / 128U;
        const auto program = static_cast<std::uint8_t>(presetNumber % 128U);
        if (bankIndex > 255U ||
            !runtimeSession_->isPerformanceSlotPresent(bankIndex, program) ||
            !runtimeSession_->requestPerformancePreset(bankIndex, program))
            return kAudioUnitErr_InvalidPropertyValue;

        return SetAFactoryPresetAsCurrent(*found)
            ? noErr : kAudioUnitErr_InvalidPropertyValue;
    }

    OSStatus GetParameterInfo(
        AudioUnitScope scope, AudioUnitParameterID parameter,
        AudioUnitParameterInfo& info) override {
        if (scope != kAudioUnitScope_Global || parameter >= kParameterCount)
            return kAudioUnitErr_InvalidParameter;

        std::memset(&info, 0, sizeof(info));
        info.flags = kAudioUnitParameterFlag_IsReadable |
                     kAudioUnitParameterFlag_IsWritable;
        if (parameter == kWaveform || parameter == kDspPreview ||
            parameter == kAssignSelector || parameter == kSceneSelector ||
            parameter == kPanelMode || parameter == kPartSelector)
            info.flags |= kAudioUnitParameterFlag_ValuesHaveStrings;
        info.unit = (parameter == kWaveform || parameter == kDspPreview ||
                     parameter == kAssignSelector || parameter == kSceneSelector ||
                     parameter == kPanelMode || parameter == kPartSelector)
            ? kAudioUnitParameterUnit_Indexed
            : kAudioUnitParameterUnit_Generic;
        info.minValue = 0.0f;
        info.maxValue = parameter == kWaveform ? 2.0f :
                        parameter == kDspPreview ? 4.0f :
                        parameter == kAssignSelector ? 29.0f :
                        (parameter == kSceneSelector || parameter == kPanelMode) ? 2.0f :
                        parameter == kPartSelector ? 15.0f : 127.0f;
        info.defaultValue = parameter == kMasterLevel ? 96.0f :
                            parameter == kAttack ? 12.0f :
                            parameter == kRelease ? 48.0f :
                            parameter == kCutoff ? 64.0f :
                            parameter == kResonance ? 0.0f :
                            parameter == kAssign1 ? 64.0f :
                            parameter == kAssign2 ? 64.0f :
                            parameter == kSceneSelector ? 2.0f : 0.0f;
        const char* name = parameter == kMasterLevel ? "Master Volume" :
                           parameter == kAttack ? "Attack" :
                           parameter == kRelease ? "Release" :
                           parameter == kWaveform ? "Audition Waveform" :
                           parameter == kCutoff ? "Filter Cutoff" :
                           parameter == kResonance ? "Filter Resonance" :
                           parameter == kAssign1 ? "Assign 1" :
                           parameter == kAssign2 ? "Assign 2" :
                           parameter == kDspPreview ? "DSP Preview Effect" :
                           parameter == kAssignSelector ? "Assign 1 Target" :
                           parameter == kSceneSelector ? "Scene Select" :
                           parameter == kPanelMode ? "Panel Mode" :
                           parameter == kPartSelector ? "Selected Part" : "Unknown";
        // Use the modern CFString parameter name. When this flag is set,
        // the legacy fixed-size C string must remain empty.
        info.name[0] = 0;
        info.cfNameString = CFStringCreateWithCString(
            kCFAllocatorDefault, name, kCFStringEncodingUTF8);
        if (info.cfNameString == nullptr)
            return kAudioUnitErr_InvalidPropertyValue;
        info.flags |= kAudioUnitParameterFlag_HasCFNameString |
                      kAudioUnitParameterFlag_CFNameRelease;
        return noErr;
    }

    OSStatus SetParameter(
        AudioUnitParameterID parameter, AudioUnitScope scope,
        AudioUnitElement element, AudioUnitParameterValue value,
        UInt32 bufferOffsetInFrames) AUSDK_RTSAFE override {
        const OSStatus status = Base::SetParameter(
            parameter, scope, element, value, bufferOffsetInFrames);
        if (status != noErr) return status;
        if (scope != kAudioUnitScope_Global || element != 0 ||
            !runtimeSession_ || !runtimeSession_->ready())
            return noErr;

        if (parameter == kDspPreview) {
            const auto preset = static_cast<cs1x::DspPreviewPreset>(
                std::clamp<long>(std::lround(value), 0, 4));
            runtimeSession_->setDspPreview(
                preset, runtimeSession_->dspPreviewWetPercent());
            return noErr;
        }

        const char* panelControl = nullptr;
        switch (parameter) {
        case kMasterLevel: panelControl = "master_volume"; break;
        case kAttack: panelControl = "attack"; break;
        case kRelease: panelControl = "release"; break;
        case kCutoff: panelControl = "cutoff"; break;
        case kResonance: panelControl = "resonance"; break;
        case kAssign1: panelControl = "assign1"; break;
        case kAssign2: panelControl = "assign2"; break;
        case kAssignSelector: panelControl = "assign1_selector"; break;
        case kSceneSelector: panelControl = "scene"; break;
        case kPanelMode: panelControl = "mode"; break;
        case kPartSelector: panelControl = "part"; break;
        default: break;
        }
        if (panelControl != nullptr) {
            const auto panelValue = static_cast<std::uint8_t>(
                std::clamp<long>(std::lround(value), 0,
                    parameter == kAssignSelector ? 29 :
                    (parameter == kSceneSelector || parameter == kPanelMode) ? 2 :
                    parameter == kPartSelector ? 15 : 127));
            return enqueueRuntimePanelControl(
                panelControl, panelValue, bufferOffsetInFrames);
        }
        return noErr;
    }

    OSStatus GetParameterValueStrings(
        AudioUnitScope scope, AudioUnitParameterID parameter,
        CFArrayRef* outStrings) override {
        std::fprintf(stderr, "CS1xAU GetParameterValueStrings scope=%u parameter=%u out=%p\\n",
                     static_cast<unsigned>(scope), static_cast<unsigned>(parameter),
                     static_cast<void*>(outStrings));
        (void)scope; // ParameterValueStrings is valid on every AU scope.
        const bool supportedParameter =
            parameter == kWaveform || parameter == kAssignSelector ||
            parameter == kDspPreview || parameter == kSceneSelector ||
            parameter == kPanelMode || parameter == kPartSelector;
        if (!supportedParameter)
            return Base::GetParameterValueStrings(scope, parameter, outStrings);

        // AudioComponent hosts first probe this property with a null output
        // pointer. Report support without allocating; the subsequent property
        // read below returns the owned CFArrayRef.
        if (outStrings == nullptr) {
            std::fprintf(stderr, "CS1xAU value-string probe parameter=%u -> noErr\\n",
                         static_cast<unsigned>(parameter));
            return noErr;
        }
        if (parameter == kSceneSelector) {
            const void* labels[] = {CFSTR("Scene 1"), CFSTR("Scene 2"), CFSTR("Live")};
            *outStrings = CFArrayCreate(
                kCFAllocatorDefault, labels, 3, &kCFTypeArrayCallBacks);
            const OSStatus result = *outStrings != nullptr ? noErr : kAudioUnitErr_InvalidPropertyValue;
            const CFIndex actualCount = *outStrings != nullptr ? CFArrayGetCount(*outStrings) : 0;
            std::fprintf(stderr, "CS1xAU array parameter=%u array=%p count=%ld result=%d\\n",
                         static_cast<unsigned>(parameter), static_cast<const void*>(*outStrings),
                         static_cast<long>(actualCount), static_cast<int>(result));
            return result;
        }
        if (parameter == kPanelMode) {
            const void* labels[] = {CFSTR("Performance"), CFSTR("Multi"), CFSTR("Utility")};
            *outStrings = CFArrayCreate(
                kCFAllocatorDefault, labels, 3, &kCFTypeArrayCallBacks);
            {
                const OSStatus result = *outStrings != nullptr ? noErr : kAudioUnitErr_InvalidPropertyValue;
                const CFIndex actualCount = *outStrings != nullptr ? CFArrayGetCount(*outStrings) : 0;
                std::fprintf(stderr, "CS1xAU array parameter=%u array=%p count=%ld result=%d\\n",
                             static_cast<unsigned>(parameter), static_cast<const void*>(*outStrings),
                             static_cast<long>(actualCount), static_cast<int>(result));
                return result;
            }
        }
        if (parameter == kPartSelector) {
            const void* labels[] = {
                CFSTR("Part 1"), CFSTR("Part 2"), CFSTR("Part 3"), CFSTR("Part 4"),
                CFSTR("Part 5"), CFSTR("Part 6"), CFSTR("Part 7"), CFSTR("Part 8"),
                CFSTR("Part 9"), CFSTR("Part 10"), CFSTR("Part 11"), CFSTR("Part 12"),
                CFSTR("Part 13"), CFSTR("Part 14"), CFSTR("Part 15"), CFSTR("Part 16")
            };
            *outStrings = CFArrayCreate(
                kCFAllocatorDefault, labels, 16, &kCFTypeArrayCallBacks);
            {
                const OSStatus result = *outStrings != nullptr ? noErr : kAudioUnitErr_InvalidPropertyValue;
                const CFIndex actualCount = *outStrings != nullptr ? CFArrayGetCount(*outStrings) : 0;
                std::fprintf(stderr, "CS1xAU array parameter=%u array=%p count=%ld result=%d\\n",
                             static_cast<unsigned>(parameter), static_cast<const void*>(*outStrings),
                             static_cast<long>(actualCount), static_cast<int>(result));
                return result;
            }
        }
        if (parameter == kAssignSelector) {
            const void* labels[] = {
                CFSTR("Off"),
                CFSTR("Performance Level"),
                CFSTR("Arpeggiator Tempo"),
                CFSTR("Arpeggiator Type"),
                CFSTR("Arpeggiator Subdivision"),
                CFSTR("MW Filter Control"),
                CFSTR("MW LFO Pitch Depth"),
                CFSTR("MW LFO Filter Depth"),
                CFSTR("Pitch Bend Control"),
                CFSTR("Foot Filter Control"),
                CFSTR("Foot LFO Filter Depth"),
                CFSTR("Foot Variation Depth"),
                CFSTR("Portamento Time"),
                CFSTR("FEG Decay Time"),
                CFSTR("AEG Decay Time"),
                CFSTR("Chorus to Reverb Send"),
                CFSTR("Variation Control (not mapped)"),
                CFSTR("Combined Reverb/Chorus Send"),
                CFSTR("Chorus Send"),
                CFSTR("Reverb Send"),
                CFSTR("Pan"),
                CFSTR("LFO Speed"),
                CFSTR("LFO Pitch Modulation"),
                CFSTR("Vibrato Delay (not mapped)"),
                CFSTR("LFO Amplitude Modulation"),
                CFSTR("LFO Filter Modulation"),
                CFSTR("FEG Attack"),
                CFSTR("FEG Sustain"),
                CFSTR("FEG Velocity Sensitivity (not mapped)"),
                CFSTR("Oscillator Pitch (read-only)")
            };
            *outStrings = CFArrayCreate(
                kCFAllocatorDefault, labels, 30, &kCFTypeArrayCallBacks);
            {
                const OSStatus result = *outStrings != nullptr ? noErr : kAudioUnitErr_InvalidPropertyValue;
                const CFIndex actualCount = *outStrings != nullptr ? CFArrayGetCount(*outStrings) : 0;
                std::fprintf(stderr, "CS1xAU array parameter=%u array=%p count=%ld result=%d\\n",
                             static_cast<unsigned>(parameter), static_cast<const void*>(*outStrings),
                             static_cast<long>(actualCount), static_cast<int>(result));
                return result;
            }
        }
        if (parameter == kDspPreview) {
            const void* labels[] = {CFSTR("Off"), CFSTR("Room Preview"),
                                    CFSTR("Hall Preview"),
                                    CFSTR("Hall + Chorus Preview"),
                                    CFSTR("Chorus Preview")};
            *outStrings = CFArrayCreate(
                kCFAllocatorDefault, labels, 5, &kCFTypeArrayCallBacks);
            {
                const OSStatus result = *outStrings != nullptr ? noErr : kAudioUnitErr_InvalidPropertyValue;
                const CFIndex actualCount = *outStrings != nullptr ? CFArrayGetCount(*outStrings) : 0;
                std::fprintf(stderr, "CS1xAU array parameter=%u array=%p count=%ld result=%d\\n",
                             static_cast<unsigned>(parameter), static_cast<const void*>(*outStrings),
                             static_cast<long>(actualCount), static_cast<int>(result));
                return result;
            }
        }
        if (parameter != kWaveform)
            return Base::GetParameterValueStrings(scope, parameter, outStrings);
        const void* labels[] = {CFSTR("Sine"), CFSTR("Saw"), CFSTR("Square")};
        *outStrings = CFArrayCreate(
            kCFAllocatorDefault, labels, 3, &kCFTypeArrayCallBacks);
        return *outStrings != nullptr ? noErr : kAudioUnitErr_InvalidPropertyValue;
    }

    OSStatus GetPropertyInfo(
        AudioUnitPropertyID property, AudioUnitScope scope,
        AudioUnitElement element, UInt32& dataSize, bool& writable) override {
        if (property == kAudioUnitProperty_ParameterValueStrings) {
            const OSStatus valueStatus = GetParameterValueStrings(
                scope, element, nullptr);
            if (valueStatus != noErr) return valueStatus;
            dataSize = sizeof(CFArrayRef);
            writable = false;
            return noErr;
        }
        if (property == cs1x::kAudioUnitKeyboardStateProperty &&
            scope == kAudioUnitScope_Global && element == 0) {
            dataSize = sizeof(cs1x::AudioUnitKeyboardStateSnapshot);
            writable = false;
            return noErr;
        }
        if (property == cs1x::kAudioUnitPanelEditStateProperty &&
            scope == kAudioUnitScope_Global && element == 0) {
            dataSize = sizeof(cs1x::Cs1xPanelEditSnapshot);
            writable = false;
            return noErr;
        }
        if (property == cs1x::kAudioUnitPanelEditCommandProperty &&
            scope == kAudioUnitScope_Global && element == 0) {
            dataSize = sizeof(cs1x::Cs1xPanelEditCommandMessage);
            writable = true;
            return noErr;
        }
        if (property == kAudioUnitProperty_CocoaUI &&
            scope == kAudioUnitScope_Global && element == 0) {
            dataSize = sizeof(AudioUnitCocoaViewInfo);
            writable = false;
            return noErr;
        }
        return Base::GetPropertyInfo(property, scope, element, dataSize, writable);
    }

    OSStatus GetProperty(
        AudioUnitPropertyID property, AudioUnitScope scope,
        AudioUnitElement element, void* outData) override {
        if (property == kAudioUnitProperty_ParameterValueStrings &&
            outData != nullptr) {
            return GetParameterValueStrings(
                scope, element, static_cast<CFArrayRef*>(outData));
        }
        if (property == cs1x::kAudioUnitKeyboardStateProperty &&
            scope == kAudioUnitScope_Global && element == 0 && outData != nullptr) {
            const auto bits = keyboardState_.snapshotBits();
            cs1x::AudioUnitKeyboardStateSnapshot snapshot{};
            snapshot.noteBits[0] = bits[0];
            snapshot.noteBits[1] = bits[1];
            std::memcpy(outData, &snapshot, sizeof(snapshot));
            return noErr;
        }
        if (property == cs1x::kAudioUnitPanelEditStateProperty &&
            scope == kAudioUnitScope_Global && element == 0 && outData != nullptr) {
            const auto snapshot = runtimeSession_ && runtimeSession_->ready()
                ? runtimeSession_->panelEditSnapshot()
                : cs1x::Cs1xPanelEditSnapshot{};
            std::memcpy(outData, &snapshot, sizeof(snapshot));
            return noErr;
        }
        if (property == kAudioUnitProperty_CocoaUI &&
            scope == kAudioUnitScope_Global && element == 0 && outData != nullptr) {
            static CFURLRef editorURL = copyEditorBundleURL();
            static CFStringRef editorClass = CFStringCreateWithCString(
                kCFAllocatorDefault, "CS1xAUViewFactory", kCFStringEncodingUTF8);
            if (editorURL == nullptr || editorClass == nullptr)
                return kAudioUnitErr_InvalidProperty;

            AudioUnitCocoaViewInfo info{};
            info.mCocoaAUViewBundleLocation = editorURL;
            info.mCocoaAUViewClass[0] = editorClass;
            std::memcpy(outData, &info, sizeof(info));
            return noErr;
        }
        return Base::GetProperty(property, scope, element, outData);
    }

    OSStatus SetProperty(
        AudioUnitPropertyID property, AudioUnitScope scope,
        AudioUnitElement element, const void* inData, UInt32 inDataSize) override {
        if (property != cs1x::kAudioUnitPanelEditCommandProperty)
            return Base::SetProperty(property, scope, element, inData, inDataSize);
        if (scope != kAudioUnitScope_Global || element != 0)
            return kAudioUnitErr_InvalidScope;
        if (inData == nullptr ||
            inDataSize != sizeof(cs1x::Cs1xPanelEditCommandMessage) ||
            !runtimeSession_ || !runtimeSession_->ready())
            return kAudioUnitErr_InvalidPropertyValue;

        cs1x::Cs1xPanelEditCommandMessage message{};
        std::memcpy(&message, inData, sizeof(message));
        const char* control = nullptr;
        switch (static_cast<cs1x::Cs1xPanelEditCommand>(message.command)) {
        case cs1x::Cs1xPanelEditCommand::SelectParameter:
            control = "data_parameter"; break;
        case cs1x::Cs1xPanelEditCommand::EncoderUp:
            control = "data_encoder_up"; break;
        case cs1x::Cs1xPanelEditCommand::EncoderDown:
            control = "data_encoder_down"; break;
        case cs1x::Cs1xPanelEditCommand::SelectLayer:
            control = "layer"; break;
        default:
            return kAudioUnitErr_InvalidPropertyValue;
        }
        return runtimeSession_->enqueuePanelControl(control, message.value) ==
                       cs1x::Swp00HostInputStatus::Accepted
            ? noErr : kAudioUnitErr_InvalidPropertyValue;
    }

    OSStatus HandleNoteOn(
        UInt8 channel, UInt8 note, UInt8 velocity, UInt32 startFrame)
        AUSDK_RTSAFE override {
        keyboardState_.noteOn(channel, note, velocity);
        const auto status = static_cast<std::uint8_t>(
            (velocity == 0 ? 0x80U : 0x90U) | channel);
        return enqueueRuntimeMidi(status, note, velocity, startFrame);
    }

    OSStatus HandleNoteOff(
        UInt8 channel, UInt8 note, UInt8, UInt32 startFrame)
        AUSDK_RTSAFE override {
        keyboardState_.noteOff(channel, note);
        return enqueueRuntimeMidi(
            static_cast<std::uint8_t>(0x80U | channel), note, 0, startFrame);
    }

    OSStatus HandleControlChange(
        UInt8 channel, UInt8 controller, UInt8 value, UInt32 startFrame)
        AUSDK_RTSAFE override {
        // Optional Runtime Bundle library navigation: CC0 value 0..N-1
        // selects the sorted bank directory entry in Performance mode.
        // Multi mode and ordinary MIDI control changes keep the normal path.
        if (controller == 120 || controller == 123)
            keyboardState_.allNotesOff(channel);
        if (controller == 0 && runtimeSession_ && runtimeSession_->ready() &&
            runtimeSession_->requestPerformanceBankSelect(value))
            return noErr;
        return enqueueRuntimeMidi(
            static_cast<std::uint8_t>(0xb0U | channel),
            controller, value, startFrame);
    }

    OSStatus HandlePitchWheel(
        UInt8 channel, UInt8 pitchLSB, UInt8 pitchMSB, UInt32 startFrame)
        AUSDK_RTSAFE override {
        if (runtimeSession_ && runtimeSession_->ready()) {
            return enqueueRuntimeMidi(
                static_cast<std::uint8_t>(0xe0U | channel),
                pitchLSB, pitchMSB, startFrame);
        }
        return noErr;
    }

    OSStatus HandleChannelPressure(
        UInt8 channel, UInt8 pressure, UInt32 startFrame)
        AUSDK_RTSAFE override {
        if (runtimeSession_ && runtimeSession_->ready()) {
            return enqueueRuntimeMidi(
                static_cast<std::uint8_t>(0xd0U | channel), pressure, 0, startFrame);
        }
        return noErr;
    }

    OSStatus HandleProgramChange(UInt8 channel, UInt8 program)
        AUSDK_RTSAFE override {
        // In Performance mode Program Change selects one of the 128 slots.
        // If no compatible runtime bank is loaded, preserve the legacy
        // channel-event route (used by Multi mode) and let the core decide.
        if (runtimeSession_ && runtimeSession_->ready() &&
            runtimeSession_->requestPerformanceProgramChange(program))
            return noErr;
        return enqueueRuntimeMidi(
            static_cast<std::uint8_t>(0xc0U | channel), program, 0, 0);
    }

    OSStatus HandlePolyPressure(
        UInt8 channel, UInt8 note, UInt8 pressure, UInt32 startFrame)
        AUSDK_RTSAFE override {
        if (runtimeSession_ && runtimeSession_->ready()) {
            return enqueueRuntimeMidi(
                static_cast<std::uint8_t>(0xa0U | channel), note, pressure, startFrame);
        }
        return noErr;
    }

    OSStatus HandleResetAllControllers(UInt8 channel)
        AUSDK_RTSAFE override {
        if (runtimeSession_ && runtimeSession_->ready()) {
            return enqueueRuntimeMidi(
                static_cast<std::uint8_t>(0xb0U | channel), 121, 0, 0);
        }
        return noErr;
    }

    OSStatus HandleAllNotesOff(UInt8 channel)
        AUSDK_RTSAFE override {
        keyboardState_.allNotesOff(channel);
        return enqueueRuntimeMidi(
            static_cast<std::uint8_t>(0xb0U | channel), 123, 0, 0);
    }

    OSStatus HandleAllSoundOff(UInt8 channel)
        AUSDK_RTSAFE override {
        keyboardState_.allNotesOff(channel);
        return enqueueRuntimeMidi(
            static_cast<std::uint8_t>(0xb0U | channel), 120, 0, 0);
    }

    OSStatus Render(
        AudioUnitRenderActionFlags& actionFlags,
        const AudioTimeStamp&, UInt32 frameCount) AUSDK_RTSAFE override {
        if (runtimeSession_ && runtimeSession_->ready())
            return RenderRuntime(actionFlags, frameCount);

        auto& output = GetOutput0();
        auto& buffers = output.GetBufferList();
        const auto& format = output.GetStreamFormat();
        const UInt32 channels = std::max<UInt32>(1, format.mChannelsPerFrame);
        const bool interleaved =
            (format.mFormatFlags & kAudioFormatFlagIsNonInterleaved) == 0;
        const double sampleRate =
            format.mSampleRate > 1.0 ? format.mSampleRate : 44100.0;
        const float master = GetParameterRT(kMasterLevel) / 127.0f;
        const double attackMs = 1.0 + (GetParameterRT(kAttack) / 127.0) * 1499.0;
        const double releaseMs = 5.0 + (GetParameterRT(kRelease) / 127.0) * 3995.0;
        const auto waveform = static_cast<unsigned>(
            std::clamp(GetParameterRT(kWaveform), 0.0f, 2.0f));
        const float attackStep =
            static_cast<float>(1.0 / (attackMs * 0.001 * sampleRate));
        const float releaseStep =
            static_cast<float>(1.0 / (releaseMs * 0.001 * sampleRate));
        bool anySound = false;
        const std::uint64_t blockStart =
            fallbackFrameCursor_.fetch_add(frameCount, std::memory_order_acq_rel);
        cs1x::Swp00ScheduledMidiEvent pendingMidi{};
        bool hasPendingMidi = fallbackMidiIngress_.peek(pendingMidi);

        for (UInt32 frame = 0; frame < frameCount; ++frame) {
            const std::uint64_t absoluteFrame = blockStart + frame;
            while (hasPendingMidi && pendingMidi.absoluteFrame <= absoluteFrame) {
                fallbackMidiIngress_.discard();
                const UInt32 eventFrame = pendingMidi.absoluteFrame <= blockStart
                    ? 0U
                    : static_cast<UInt32>(pendingMidi.absoluteFrame - blockStart);
                applyFallbackMidiEvent(pendingMidi, eventFrame);
                hasPendingMidi = fallbackMidiIngress_.peek(pendingMidi);
            }

            float mixed = 0.0f;
            for (auto& voice : voices_) {
                if (!voice.occupied || frame < voice.startFrame) continue;

                if (voice.releasing && frame >= voice.releaseFrame) {
                    voice.envelope -= releaseStep;
                    if (voice.envelope <= 0.0f) {
                        voice = {};
                        continue;
                    }
                } else {
                    voice.envelope = std::min(1.0f, voice.envelope + attackStep);
                }

                float sample = 0.0f;
                if (waveform == 0)
                    sample = static_cast<float>(std::sin(voice.phase * kTau));
                else if (waveform == 1)
                    sample = static_cast<float>(2.0 * voice.phase - 1.0);
                else
                    sample = voice.phase < 0.5 ? 0.8f : -0.8f;

                mixed += sample * voice.envelope *
                         (static_cast<float>(voice.velocity) / 127.0f);
                voice.phase += voice.frequency / sampleRate;
                if (voice.phase >= 1.0) voice.phase -= std::floor(voice.phase);
            }

            mixed = std::clamp(mixed * master * 0.16f, -0.98f, 0.98f);
            anySound = anySound || std::abs(mixed) > 0.000001f;
            if (interleaved) {
                if (buffers.mNumberBuffers == 0 || buffers.mBuffers[0].mData == nullptr)
                    return kAudioUnitErr_InvalidPropertyValue;
                auto* destination = static_cast<float*>(buffers.mBuffers[0].mData);
                for (UInt32 channel = 0; channel < channels; ++channel)
                    destination[static_cast<std::size_t>(frame) * channels + channel] = mixed;
            } else {
                for (UInt32 channel = 0;
                     channel < channels && channel < buffers.mNumberBuffers; ++channel) {
                    if (buffers.mBuffers[channel].mData == nullptr)
                        return kAudioUnitErr_InvalidPropertyValue;
                    auto* destination =
                        static_cast<float*>(buffers.mBuffers[channel].mData);
                    destination[frame] = mixed;
                }
            }
        }

        // Convert event offsets to the next render slice/callback's local frame domain.
        for (auto& voice : voices_) {
            if (!voice.occupied) continue;
            voice.startFrame = voice.startFrame > frameCount
                ? voice.startFrame - frameCount : 0;
            if (voice.releasing) {
                voice.releaseFrame = voice.releaseFrame > frameCount
                    ? voice.releaseFrame - frameCount : 0;
            }
        }

        if (!anySound) actionFlags |= kAudioUnitRenderAction_OutputIsSilence;
        else actionFlags &= ~kAudioUnitRenderAction_OutputIsSilence;
        return noErr;
    }

private:
    void clearFactoryPresetCatalog() noexcept {
        for (const auto name : factoryPresetNames_)
            if (name != nullptr) CFRelease(name);
        factoryPresetNames_.clear();
        factoryPresets_.clear();
    }

    void buildFactoryPresetCatalog() {
        clearFactoryPresetCatalog();
        if (!runtimeSession_ || !runtimeSession_->ready() ||
            !runtimeSession_->hasPerformanceBank())
            return;

        std::size_t compatiblePresetCount = 0;
        const auto bankCount = runtimeSession_->performanceBankCount();
        for (std::size_t bank = 0; bank < bankCount && bank < 256; ++bank)
            for (std::size_t slot = 0; slot < 128; ++slot)
                if (runtimeSession_->isPerformanceSlotPresent(bank, slot))
                    ++compatiblePresetCount;

        factoryPresets_.reserve(compatiblePresetCount);
        factoryPresetNames_.reserve(compatiblePresetCount);
        try {
            for (std::size_t bank = 0; bank < bankCount && bank < 256; ++bank) {
                for (std::size_t slot = 0; slot < 128; ++slot) {
                    if (!runtimeSession_->isPerformanceSlotPresent(bank, slot))
                        continue;

                    const auto bankName =
                        runtimeSession_->performanceBankName(bank);
                    const auto presetName =
                        runtimeSession_->performancePresetName(bank, slot);
                    const auto evidenceLabel =
                        runtimeSession_->hasHypothesisOnlyData()
                            ? std::string(" [HYPOTHESIS / CROSS-MODEL]") : std::string{};
                    const auto displayName = bankName + evidenceLabel + " / " + presetName +
                        (runtimeSession_->isPerformanceSlotAvailable(bank, slot)
                            ? std::string{} : std::string(" [AWM2 MAP MISSING]"));
                    CFStringRef name = CFStringCreateWithCString(
                        kCFAllocatorDefault, displayName.c_str(),
                        kCFStringEncodingUTF8);
                    if (name == nullptr)
                        throw std::runtime_error(
                            "Core Foundation could not allocate a preset name");

                    AUPreset preset{};
                    preset.presetNumber =
                        static_cast<SInt32>(bank * 128U + slot);
                    preset.presetName = name;
                    factoryPresetNames_.push_back(name);
                    factoryPresets_.push_back(preset);
                }
            }
        } catch (...) {
            clearFactoryPresetCatalog();
            throw;
        }
    }

    // A MIDI event callback must never turn a transient real-time queue
    // condition into an Audio Unit property error. Logic can deliver dense
    // MIDI from multiple tracks/controllers in short bursts; if this
    // instance's fixed-capacity ingress is busy/full, count the dropped event
    // and return noErr so the host continues rendering instead of treating
    // the instrument as a failed AU.
    void applyFallbackMidiEvent(
        const cs1x::Swp00ScheduledMidiEvent& event,
        UInt32 frameOffset) AUSDK_RTSAFE {
        const auto releaseNote = [this, &event, frameOffset]() {
            for (auto& voice : voices_) {
                if (voice.occupied && voice.channel == event.midiChannel &&
                    voice.note == event.note && !voice.releasing) {
                    voice.releaseFrame = frameOffset;
                    voice.releasing = true;
                    break;
                }
            }
        };

        switch (event.type) {
        case cs1x::Swp00MidiEventType::NoteOn:
            if (event.value == 0) {
                releaseNote();
                return;
            }
            if (event.note > 127 || event.value > 127)
                return;
            {
                Voice* selected = nullptr;
                for (auto& voice : voices_) {
                    if (voice.occupied && voice.channel == event.midiChannel &&
                        voice.note == event.note) {
                        selected = &voice;
                        break;
                    }
                    if (!voice.occupied && selected == nullptr)
                        selected = &voice;
                }
                if (selected == nullptr) {
                    selected = &voices_[0];
                    for (auto& voice : voices_)
                        if (voice.age < selected->age) selected = &voice;
                }
                *selected = {};
                selected->occupied = true;
                selected->channel = event.midiChannel;
                selected->note = event.note;
                selected->velocity = event.value;
                selected->startFrame = frameOffset;
                selected->frequency = 440.0 *
                    std::pow(2.0, (static_cast<int>(event.note) - 69) / 12.0);
                selected->age = ++ageCounter_;
            }
            return;

        case cs1x::Swp00MidiEventType::NoteOff:
            releaseNote();
            return;

        case cs1x::Swp00MidiEventType::ControlChange:
            if (event.controller == 120) {
                for (auto& voice : voices_)
                    if (voice.occupied && voice.channel == event.midiChannel)
                        voice = {};
            } else if (event.controller == 123) {
                for (auto& voice : voices_) {
                    if (voice.occupied && voice.channel == event.midiChannel &&
                        !voice.releasing) {
                        voice.releaseFrame = frameOffset;
                        voice.releasing = true;
                    }
                }
            }
            return;

        default:
            return;
        }
    }

    OSStatus enqueueFallbackMidi(
        std::uint8_t status, std::uint8_t data1,
        std::uint8_t data2, UInt32 frameOffset) AUSDK_RTSAFE {
        if ((status & 0x80U) == 0 || data1 > 0x7f || data2 > 0x7f)
            return noErr;
        if (fallbackMidiProducerLock_.test_and_set(std::memory_order_acquire)) {
            droppedMidiEvents_.fetch_add(1, std::memory_order_relaxed);
            return noErr;
        }

        cs1x::Swp00ScheduledMidiEvent event{};
        event.midiChannel = static_cast<std::uint8_t>(status & 0x0fU);
        const auto command = static_cast<std::uint8_t>(status & 0xf0U);
        switch (command) {
        case 0x80:
            event.type = cs1x::Swp00MidiEventType::NoteOff;
            event.note = data1;
            break;
        case 0x90:
            event.type = cs1x::Swp00MidiEventType::NoteOn;
            event.note = data1;
            event.value = data2;
            break;
        case 0xa0:
            event.type = cs1x::Swp00MidiEventType::KeyAftertouch;
            event.note = data1;
            event.value = data2;
            break;
        case 0xb0:
            event.controller = data1;
            event.value = data2;
            event.type = data1 == 64
                ? cs1x::Swp00MidiEventType::SustainPedal
                : cs1x::Swp00MidiEventType::ControlChange;
            break;
        case 0xc0:
            event.type = cs1x::Swp00MidiEventType::ProgramChange;
            event.value = data1;
            break;
        case 0xd0:
            event.type = cs1x::Swp00MidiEventType::ChannelAftertouch;
            event.value = data1;
            break;
        case 0xe0:
            event.type = cs1x::Swp00MidiEventType::PitchBend;
            event.valueLsb = data1;
            event.value = data2;
            break;
        default:
            fallbackMidiProducerLock_.clear(std::memory_order_release);
            return noErr;
        }

        const auto frame = fallbackFrameCursor_.load(std::memory_order_acquire);
        if (frameOffset > std::numeric_limits<std::uint64_t>::max() - frame) {
            droppedMidiEvents_.fetch_add(1, std::memory_order_relaxed);
        } else {
            event.absoluteFrame = frame + frameOffset;
            if (!fallbackMidiIngress_.enqueue(event))
                droppedMidiEvents_.fetch_add(1, std::memory_order_relaxed);
        }
        fallbackMidiProducerLock_.clear(std::memory_order_release);
        return noErr;
    }

    OSStatus enqueueRuntimeMidi(
        std::uint8_t status, std::uint8_t data1,
        std::uint8_t data2, UInt32 frameOffset) AUSDK_RTSAFE {
        if (runtimeSession_ && runtimeSession_->ready()) {
            const auto queued = runtimeSession_->enqueueMidiAtFrameOffsetNonBlocking(
                status, data1, data2, frameOffset);
            if (queued != cs1x::Swp00HostInputStatus::Accepted)
                droppedMidiEvents_.fetch_add(1, std::memory_order_relaxed);
            return noErr;
        }
        return enqueueFallbackMidi(status, data1, data2, frameOffset);
    }

    OSStatus enqueueRuntimePanelControl(
        const char* control, std::uint8_t value,
        UInt32 frameOffset) AUSDK_RTSAFE {
        if (!runtimeSession_ || !runtimeSession_->ready())
            return noErr;
        const auto queued =
            runtimeSession_->enqueuePanelControlAtFrameOffsetNonBlocking(
                control, value, frameOffset);
        if (queued != cs1x::Swp00HostInputStatus::Accepted)
            droppedPanelEvents_.fetch_add(1, std::memory_order_relaxed);
        return noErr;
    }

    OSStatus RenderRuntime(
        AudioUnitRenderActionFlags& actionFlags,
        UInt32 frameCount) AUSDK_RTSAFE {
        auto& output = GetOutput0();
        auto& buffers = output.GetBufferList();
        const auto& format = output.GetStreamFormat();
        const UInt32 channels = format.mChannelsPerFrame;
        const bool interleaved =
            (format.mFormatFlags & kAudioFormatFlagIsNonInterleaved) == 0;

        // SWP00 currently renders at its native 44.1 kHz rate and emits float32.
        if (std::abs(format.mSampleRate -
                     static_cast<double>(cs1x::Swp00::sample_rate)) > 0.5 ||
            (format.mFormatFlags & kAudioFormatFlagIsFloat) == 0 ||
            format.mBitsPerChannel != 32 ||
            channels == 0 || channels > 2)
            return kAudioUnitErr_FormatNotSupported;

        if (interleaved) {
            const auto required = static_cast<std::size_t>(frameCount) *
                                  channels * sizeof(float);
            if (buffers.mNumberBuffers == 0 ||
                buffers.mBuffers[0].mData == nullptr ||
                buffers.mBuffers[0].mDataByteSize < required)
                return kAudioUnitErr_InvalidPropertyValue;
        } else {
            if (buffers.mNumberBuffers < channels)
                return kAudioUnitErr_InvalidPropertyValue;
            for (UInt32 channel = 0; channel < channels; ++channel) {
                if (buffers.mBuffers[channel].mData == nullptr ||
                    buffers.mBuffers[channel].mDataByteSize <
                        static_cast<std::size_t>(frameCount) * sizeof(float))
                    return kAudioUnitErr_InvalidPropertyValue;
            }
        }

        std::array<float, cs1x::Cs1xSwp00AudioHost::maxRenderChunkFrames * 2> block{};
        UInt32 rendered = 0;
        bool audible = false;
        while (rendered < frameCount) {
            const auto chunk = std::min<UInt32>(
                static_cast<UInt32>(cs1x::Cs1xSwp00AudioHost::maxRenderChunkFrames),
                frameCount - rendered);
            const auto result =
                runtimeSession_->renderInterleaved(block.data(), chunk);
            if (result.status != cs1x::Swp00MidiBlockStatus::Rendered)
                return kAudioUnitErr_InvalidPropertyValue;

            if (interleaved) {
                auto* destination =
                    static_cast<float*>(buffers.mBuffers[0].mData) +
                    static_cast<std::size_t>(rendered) * channels;
                for (UInt32 frame = 0; frame < chunk; ++frame) {
                    const float left = block[frame * 2];
                    const float right = block[frame * 2 + 1];
                    audible = audible || std::abs(left) > 0.000001f ||
                              std::abs(right) > 0.000001f;
                    if (channels == 1)
                        destination[frame] = (left + right) * 0.5f;
                    else {
                        destination[frame * 2] = left;
                        destination[frame * 2 + 1] = right;
                    }
                }
            } else {
                auto* left = static_cast<float*>(buffers.mBuffers[0].mData) + rendered;
                auto* right = channels > 1
                    ? static_cast<float*>(buffers.mBuffers[1].mData) + rendered
                    : nullptr;
                for (UInt32 frame = 0; frame < chunk; ++frame) {
                    const float l = block[frame * 2];
                    const float r = block[frame * 2 + 1];
                    audible = audible || std::abs(l) > 0.000001f ||
                              std::abs(r) > 0.000001f;
                    left[frame] = channels == 1 ? (l + r) * 0.5f : l;
                    if (right != nullptr) right[frame] = r;
                }
            }
            rendered += chunk;
        }

        if (!audible) actionFlags |= kAudioUnitRenderAction_OutputIsSilence;
        else actionFlags &= ~kAudioUnitRenderAction_OutputIsSilence;
        return noErr;
    }

    cs1x::MidiKeyboardState keyboardState_;
    std::unique_ptr<cs1x::Cs1xRuntimeSession> runtimeSession_;
    std::vector<AUPreset> factoryPresets_;
    std::vector<CFStringRef> factoryPresetNames_;
    bool runtimeLoadAttempted_{};
    std::atomic<std::uint64_t> droppedMidiEvents_{0};
    std::atomic<std::uint64_t> droppedPanelEvents_{0};
    cs1x::Swp00MidiEventSpscQueue fallbackMidiIngress_;
    std::atomic_flag fallbackMidiProducerLock_ = ATOMIC_FLAG_INIT;
    std::atomic<std::uint64_t> fallbackFrameCursor_{0};
    std::array<Voice, kMaxVoices> voices_{};
    UInt64 ageCounter_{};
};

AUSDK_COMPONENT_ENTRY(ausdk::AUMusicDeviceFactory, CS1xAudioUnit)
