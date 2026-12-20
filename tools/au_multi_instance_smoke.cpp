#include <AudioToolbox/AudioToolbox.h>
#include <AudioUnit/AudioUnit.h>
#include <CoreFoundation/CoreFoundation.h>
#include "cs1x/midi_keyboard_state.hpp"
#include "cs1x/panel_binding.hpp"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <sys/stat.h>
#include <vector>

namespace {

int fail(const char* message, OSStatus status = noErr) {
    if (status == noErr)
        std::fprintf(stderr, "AU multi-instance smoke: %s\n", message);
    else
        std::fprintf(stderr, "AU multi-instance smoke: %s (OSStatus %d / 0x%08x)\n",
                     message, static_cast<int>(status),
                     static_cast<unsigned>(status));
    return 1;
}

bool verifyParameterValueStrings(
    AudioUnit unit, AudioUnitParameterID parameter, CFIndex expectedCount) {
    UInt32 propertySize = 0;
    Boolean writable = true;
    OSStatus status = AudioUnitGetPropertyInfo(
        unit, kAudioUnitProperty_ParameterValueStrings,
        kAudioUnitScope_Global, parameter, &propertySize, &writable);
    if (status != noErr)
        return fail("ParameterValueStrings GetPropertyInfo failed", status) == 0;
    if (propertySize != sizeof(CFArrayRef) || writable)
        return fail("ParameterValueStrings property size/writability mismatch") == 0;

    CFArrayRef values = nullptr;
    propertySize = sizeof(values);
    status = AudioUnitGetProperty(
        unit, kAudioUnitProperty_ParameterValueStrings,
        kAudioUnitScope_Global, parameter, &values, &propertySize);
    if (status != noErr)
        return fail("ParameterValueStrings GetProperty failed", status) == 0;
    if (values == nullptr ||
        CFGetTypeID(values) != CFArrayGetTypeID() ||
        CFArrayGetCount(values) != expectedCount) {
        if (values != nullptr) CFRelease(values);
        return fail("ParameterValueStrings returned an unexpected CFArray") == 0;
    }
    for (CFIndex i = 0; i < expectedCount; ++i) {
        const auto value = static_cast<CFStringRef>(CFArrayGetValueAtIndex(values, i));
        if (value == nullptr || CFGetTypeID(value) != CFStringGetTypeID() ||
            CFStringGetLength(value) == 0) {
            CFRelease(values);
            return fail("ParameterValueStrings contains a non-string or empty item") == 0;
        }
    }
    std::fprintf(stderr,
        "AU multi-instance smoke: parameter %u strings count=%ld PASS\\n",
        static_cast<unsigned>(parameter), static_cast<long>(expectedCount));
    CFRelease(values);
    return true;
}

bool verifyParameterValueStrings(
    AudioUnit unit, AudioUnitParameterID parameter, CFIndex expectedCount) {
    UInt32 dataSize = 0;
    Boolean writable = true;
    OSStatus status = AudioUnitGetPropertyInfo(
        unit, kAudioUnitProperty_ParameterValueStrings,
        kAudioUnitScope_Global, parameter, &dataSize, &writable);
    if (status != noErr) {
        fail("ParameterValueStrings GetPropertyInfo failed", status);
        return false;
    }
    if (dataSize != sizeof(CFArrayRef) || writable) {
        fail("ParameterValueStrings property size/writability mismatch");
        return false;
    }

    CFArrayRef strings = nullptr;
    dataSize = sizeof(strings);
    status = AudioUnitGetProperty(
        unit, kAudioUnitProperty_ParameterValueStrings,
        kAudioUnitScope_Global, parameter, &strings, &dataSize);
    if (status != noErr) {
        fail("ParameterValueStrings GetProperty failed", status);
        return false;
    }
    if (strings == nullptr ||
        CFGetTypeID(strings) != CFArrayGetTypeID() ||
        CFArrayGetCount(strings) != expectedCount) {
        if (strings != nullptr) CFRelease(strings);
        fail("ParameterValueStrings returned wrong CFArray/count");
        return false;
    }

    for (CFIndex index = 0; index < expectedCount; ++index) {
        const auto value = static_cast<CFStringRef>(
            CFArrayGetValueAtIndex(strings, index));
        if (value == nullptr ||
            CFGetTypeID(value) != CFStringGetTypeID() ||
            CFStringGetLength(value) == 0) {
            CFRelease(strings);
            fail("ParameterValueStrings contained an invalid CFString");
            return false;
        }
    }

    std::fprintf(stderr,
        "AU multi-instance smoke: parameter %u strings=%ld PASS\\n",
        static_cast<unsigned>(parameter), static_cast<long>(expectedCount));
    CFRelease(strings);
    return true;
}

bool getOutputFormat(AudioUnit unit, AudioStreamBasicDescription& format) {
    UInt32 size = sizeof(format);
    const OSStatus status = AudioUnitGetProperty(
        unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0,
        &format, &size);
    if (status != noErr) {
        fail("AudioUnitGetProperty(StreamFormat) failed", status);
        return false;
    }
    if ((format.mFormatFlags & kAudioFormatFlagIsFloat) == 0 ||
        format.mBitsPerChannel != 32 ||
        format.mChannelsPerFrame == 0 ||
        format.mChannelsPerFrame > 2 ||
        format.mSampleRate < 1.0) {
        std::fprintf(stderr,
            "AU multi-instance smoke: unsupported output format "
            "(rate=%.1f, channels=%u, bits=%u, flags=0x%08x)\n",
            format.mSampleRate, format.mChannelsPerFrame,
            format.mBitsPerChannel, static_cast<unsigned>(format.mFormatFlags));
        return false;
    }
    return true;
}

bool getKeyboardState(
    AudioUnit unit, cs1x::AudioUnitKeyboardStateSnapshot& snapshot) {
    UInt32 size = sizeof(snapshot);
    const OSStatus status = AudioUnitGetProperty(
        unit,
        static_cast<AudioUnitPropertyID>(
            cs1x::kAudioUnitKeyboardStateProperty),
        kAudioUnitScope_Global, 0, &snapshot, &size);
    if (status != noErr || size != sizeof(snapshot)) {
        fail("AU keyboard-state property query failed", status);
        return false;
    }
    return true;
}

bool keyboardNoteActive(
    const cs1x::AudioUnitKeyboardStateSnapshot& snapshot,
    UInt8 note) {
    return (snapshot.noteBits[note / 64U] &
            (std::uint64_t{1} << (note % 64U))) != 0;
}

bool getPanelEditState(
    AudioUnit unit, cs1x::Cs1xPanelEditSnapshot& snapshot) {
    UInt32 size = sizeof(snapshot);
    const OSStatus status = AudioUnitGetProperty(
        unit,
        static_cast<AudioUnitPropertyID>(
            cs1x::kAudioUnitPanelEditStateProperty),
        kAudioUnitScope_Global, 0, &snapshot, &size);
    if (status != noErr || size != sizeof(snapshot)) {
        fail("AU Data Editor state property query failed", status);
        return false;
    }
    return true;
}

bool sendPanelEditCommand(
    AudioUnit unit, cs1x::Cs1xPanelEditCommand command, UInt8 value) {
    cs1x::Cs1xPanelEditCommandMessage message{};
    message.command = static_cast<std::uint8_t>(command);
    message.value = value;
    const OSStatus status = AudioUnitSetProperty(
        unit,
        static_cast<AudioUnitPropertyID>(
            cs1x::kAudioUnitPanelEditCommandProperty),
        kAudioUnitScope_Global, 0, &message, sizeof(message));
    if (status != noErr) {
        fail("AU Data Editor command property set failed", status);
        return false;
    }
    return true;
}


bool render(AudioUnit unit, const AudioStreamBasicDescription& format,
            Float64 sampleTime, std::vector<float>& renderedSamples,
            bool& nonZero) {
    constexpr UInt32 frames = 512;
    const UInt32 channels = format.mChannelsPerFrame;
    const bool nonInterleaved =
        (format.mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0;
    std::vector<float> interleaved;
    std::vector<float> left;
    std::vector<float> right;
    struct TwoBufferList {
        UInt32 count;
        AudioBuffer buffers[2];
    } bufferList{};

    if (nonInterleaved) {
        left.assign(frames, 0.0f);
        if (channels > 1) right.assign(frames, 0.0f);
        bufferList.count = channels;
        bufferList.buffers[0].mNumberChannels = 1;
        bufferList.buffers[0].mDataByteSize = frames * sizeof(float);
        bufferList.buffers[0].mData = left.data();
        if (channels > 1) {
            bufferList.buffers[1].mNumberChannels = 1;
            bufferList.buffers[1].mDataByteSize = frames * sizeof(float);
            bufferList.buffers[1].mData = right.data();
        }
    } else {
        interleaved.assign(static_cast<std::size_t>(frames) * channels, 0.0f);
        bufferList.count = 1;
        bufferList.buffers[0].mNumberChannels = channels;
        bufferList.buffers[0].mDataByteSize =
            static_cast<UInt32>(interleaved.size() * sizeof(float));
        bufferList.buffers[0].mData = interleaved.data();
    }

    AudioTimeStamp timestamp{};
    timestamp.mFlags = kAudioTimeStampSampleTimeValid;
    timestamp.mSampleTime = sampleTime;
    AudioUnitRenderActionFlags flags = 0;
    const OSStatus status = AudioUnitRender(
        unit, &flags, &timestamp, 0, frames,
        reinterpret_cast<AudioBufferList*>(&bufferList));
    if (status != noErr) {
        fail("AudioUnitRender failed", status);
        return false;
    }

    renderedSamples.assign(static_cast<std::size_t>(frames) * channels, 0.0f);
    if (nonInterleaved) {
        for (UInt32 frame = 0; frame < frames; ++frame) {
            renderedSamples[static_cast<std::size_t>(frame) * channels] = left[frame];
            if (channels > 1)
                renderedSamples[static_cast<std::size_t>(frame) * channels + 1] = right[frame];
        }
    } else {
        renderedSamples = interleaved;
    }

    nonZero = false;
    const auto audible = [](float value) {
        return value > 1.0e-7f || value < -1.0e-7f;
    };
    if (nonInterleaved) {
        nonZero = std::any_of(left.begin(), left.end(), audible) ||
                  std::any_of(right.begin(), right.end(), audible);
    } else {
        nonZero = std::any_of(interleaved.begin(), interleaved.end(), audible);
    }
    return true;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2)
        return fail("usage: cs1x_au_multi_instance_smoke /path/to/CS1x.component");

    const std::string bundlePath(argv[1]);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault,
        reinterpret_cast<const UInt8*>(bundlePath.c_str()),
        static_cast<CFIndex>(bundlePath.size()), true);
    if (url == nullptr)
        return fail("could not create AU bundle URL");

    CFBundleRef bundle = CFBundleCreate(kCFAllocatorDefault, url);
    CFRelease(url);
    if (bundle == nullptr || !CFBundleLoadExecutable(bundle)) {
        if (bundle != nullptr) CFRelease(bundle);
        return fail("could not load AU bundle executable");
    }

    const auto factory = reinterpret_cast<AudioComponentFactoryFunction>(
        CFBundleGetFunctionPointerForName(bundle, CFSTR("CS1xAudioUnitFactory")));
    if (factory == nullptr) {
        CFBundleUnloadExecutable(bundle);
        CFRelease(bundle);
        return fail("CS1xAudioUnitFactory export is missing");
    }

    AudioComponentDescription description{};
    description.componentType = kAudioUnitType_MusicDevice;
    description.componentSubType = 'CS1X';
    description.componentManufacturer = 'XYTF';
    description.componentFlags = 0;
    description.componentFlagsMask = 0;

    AudioComponent component = AudioComponentRegister(
        &description, CFSTR("CS1x Multi-Instance Smoke Test"), 1, factory);
    if (component == nullptr) {
        CFBundleUnloadExecutable(bundle);
        CFRelease(bundle);
        return fail("AudioComponentRegister failed");
    }

    AudioUnit first = nullptr;
    AudioUnit second = nullptr;
    OSStatus status = AudioComponentInstanceNew(component, &first);
    if (status != noErr || first == nullptr) {
        CFRelease(bundle);
        return fail("could not instantiate first AU", status);
    }

    status = AudioComponentInstanceNew(component, &second);
    if (status != noErr || second == nullptr) {
        AudioComponentInstanceDispose(first);
        CFRelease(bundle);
        return fail("could not instantiate second AU while first is alive", status);
    }
    if (first == second) {
        AudioComponentInstanceDispose(second);
        AudioComponentInstanceDispose(first);
        CFRelease(bundle);
        return fail("factory returned the same instance pointer twice");
    }

    status = AudioUnitInitialize(first);
    if (status == noErr) status = AudioUnitInitialize(second);
    if (status != noErr) {
        AudioUnitUninitialize(first);
        AudioUnitUninitialize(second);
        AudioComponentInstanceDispose(second);
        AudioComponentInstanceDispose(first);
        CFRelease(bundle);
        return fail("both AU instances could not initialize together", status);
    }

    AudioStreamBasicDescription firstFormat{};
    AudioStreamBasicDescription secondFormat{};
    if (!getOutputFormat(first, firstFormat) ||
        !getOutputFormat(second, secondFormat) ||
        firstFormat.mChannelsPerFrame != secondFormat.mChannelsPerFrame ||
        firstFormat.mFormatFlags != secondFormat.mFormatFlags ||
        firstFormat.mSampleRate != secondFormat.mSampleRate) {
        AudioUnitUninitialize(first);
        AudioUnitUninitialize(second);
        AudioComponentInstanceDispose(second);
        AudioComponentInstanceDispose(first);
        CFRelease(bundle);
        return fail("simultaneous AU instances did not expose a consistent supported output format");
    }

    const struct { AudioUnitParameterID parameter; CFIndex count; } valueStringCases[] = {
        {3, 3}, {8, 30}, {9, 5}, {10, 3}, {11, 3}, {12, 16}
    };
    for (const auto test : valueStringCases) {
        if (!verifyParameterValueStrings(first, test.parameter, test.count) ||
            !verifyParameterValueStrings(second, test.parameter, test.count)) {
            AudioUnitUninitialize(first);
            AudioUnitUninitialize(second);
            AudioComponentInstanceDispose(second);
            AudioComponentInstanceDispose(first);
            CFRelease(bundle);
            return fail("indexed parameter string arrays are invalid");
        }
    }

    const struct { AudioUnitParameterID parameter; CFIndex count; } valueStringCases[] = {
        {3, 3}, {8, 30}, {9, 5}, {10, 3}, {11, 3}, {12, 16}
    };
    for (const auto test : valueStringCases) {
        if (!verifyParameterValueStrings(first, test.parameter, test.count) ||
            !verifyParameterValueStrings(second, test.parameter, test.count)) {
            AudioUnitUninitialize(first);
            AudioUnitUninitialize(second);
            AudioComponentInstanceDispose(second);
            AudioComponentInstanceDispose(first);
            CFRelease(bundle);
            return fail("indexed parameter strings failed for simultaneous AU instances");
        }
    }

    // Factory Presets must enumerate the compatible bank/slot pairs for
    // each AU instance independently. Bank 1 slot 6 and bank 0 slot 3 are
    // selected on different instances to prove preset state is not shared.
    CFArrayRef firstFactoryPresets = nullptr;
    CFArrayRef secondFactoryPresets = nullptr;
    UInt32 presetListSize = sizeof(CFArrayRef);
    status = AudioUnitGetProperty(
        first, kAudioUnitProperty_FactoryPresets, kAudioUnitScope_Global, 0,
        &firstFactoryPresets, &presetListSize);
    if (status == noErr) {
        presetListSize = sizeof(CFArrayRef);
        status = AudioUnitGetProperty(
            second, kAudioUnitProperty_FactoryPresets, kAudioUnitScope_Global, 0,
            &secondFactoryPresets, &presetListSize);
    }
    // Do not infer runtime activation from the directory existing: the
    // fallback test deliberately points at a path that may be created by the
    // runner but contains no RuntimeBundle. The workflow declares which case
    // is under test explicitly, so edit commands are only sent when the AU
    // must have activated the synthetic ROM/runtime fixture.
    const char* expectRuntimeEnv = std::getenv("CS1X_EXPECT_RUNTIME_BUNDLE");
    const bool expectFactoryPresets =
        expectRuntimeEnv != nullptr && std::string(expectRuntimeEnv) == "1";
    const char* userPerformancePath =
        std::getenv("CS1X_USER_PERFORMANCE_LIBRARY");
    struct stat userPerformanceStat {};
    const bool expectUserPerformance =
        userPerformancePath != nullptr &&
        ::stat(userPerformancePath, &userPerformanceStat) == 0 &&
        S_ISDIR(userPerformanceStat.st_mode);
    const std::string factoryPresetBankPath =
        userPerformancePath != nullptr
            ? std::string(userPerformancePath) + "/00_CS1x_Factory_Preset_Bank.bank"
            : std::string();
    struct stat factoryPresetBankStat {};
    const bool expectFactoryPresetBank =
        !factoryPresetBankPath.empty() &&
        ::stat(factoryPresetBankPath.c_str(), &factoryPresetBankStat) == 0 &&
        S_ISREG(factoryPresetBankStat.st_mode);
    const CFIndex expectedPresetCount = expectFactoryPresets
        ? (257 + (expectUserPerformance ? 1 : 0) +
           (expectFactoryPresetBank ? 128 : 0)) : 0;
    const CFIndex firstPresetCount = firstFactoryPresets != nullptr
        ? CFArrayGetCount(firstFactoryPresets) : -1;
    const CFIndex secondPresetCount = secondFactoryPresets != nullptr
        ? CFArrayGetCount(secondFactoryPresets) : -1;
    const bool correctPresetCount =
        firstPresetCount == expectedPresetCount &&
        secondPresetCount == expectedPresetCount;
    if (status != noErr || firstFactoryPresets == nullptr ||
        secondFactoryPresets == nullptr ||
        firstPresetCount != secondPresetCount || !correctPresetCount) {
        if (firstFactoryPresets != nullptr) CFRelease(firstFactoryPresets);
        if (secondFactoryPresets != nullptr) CFRelease(secondFactoryPresets);
        AudioUnitUninitialize(first);
        AudioUnitUninitialize(second);
        AudioComponentInstanceDispose(second);
        AudioComponentInstanceDispose(first);
        CFRelease(bundle);
        std::fprintf(stderr,
            "AU multi-instance smoke: first preset count=%ld, second=%ld, expected=%ld, "
            "runtime=%d, user-library=%d, factory-bank=%d\\n",
            static_cast<long>(firstPresetCount),
            static_cast<long>(secondPresetCount),
            static_cast<long>(expectedPresetCount),
            expectFactoryPresets ? 1 : 0,
            expectUserPerformance ? 1 : 0,
            expectFactoryPresetBank ? 1 : 0);
        return fail(expectFactoryPresets
                        ? "both AU instances must expose every RuntimeBundle and imported bank slot"
                        : "fallback AU instances must expose an empty Factory Preset list",
                    status);
    }

    if (expectFactoryPresets) {
        // Slot P001 is deliberately unmapped in the synthetic runtime fixture.
        // AU Initialize() must retain/select the first playable slot (P002)
        // rather than overwriting RuntimeSession's compatible selection with
        // the first visible, but silent, bank entry.
        AUPreset firstInitialPreset{};
        AUPreset secondInitialPreset{};
        UInt32 initialPresetSize = sizeof(AUPreset);
        status = AudioUnitGetProperty(
            first, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0,
            &firstInitialPreset, &initialPresetSize);
        if (status == noErr) {
            initialPresetSize = sizeof(AUPreset);
            status = AudioUnitGetProperty(
                second, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0,
                &secondInitialPreset, &initialPresetSize);
        }
        char firstInitialName[512] = {};
        char secondInitialName[512] = {};
        const bool firstInitialMapped =
            status == noErr &&
            firstInitialPreset.presetNumber == 1 &&
            firstInitialPreset.presetName != nullptr &&
            CFStringGetCString(firstInitialPreset.presetName,
                               firstInitialName, sizeof(firstInitialName),
                               kCFStringEncodingUTF8) &&
            std::strstr(firstInitialName, "AWM2 MAP MISSING") == nullptr;
        const bool secondInitialMapped =
            status == noErr &&
            secondInitialPreset.presetNumber == 1 &&
            secondInitialPreset.presetName != nullptr &&
            CFStringGetCString(secondInitialPreset.presetName,
                               secondInitialName, sizeof(secondInitialName),
                               kCFStringEncodingUTF8) &&
            std::strstr(secondInitialName, "AWM2 MAP MISSING") == nullptr;
        if (firstInitialPreset.presetName != nullptr)
            CFRelease(firstInitialPreset.presetName);
        if (secondInitialPreset.presetName != nullptr)
            CFRelease(secondInitialPreset.presetName);
        if (!firstInitialMapped || !secondInitialMapped) {
            CFRelease(firstFactoryPresets);
            CFRelease(secondFactoryPresets);
            AudioUnitUninitialize(first);
            AudioUnitUninitialize(second);
            AudioComponentInstanceDispose(second);
            AudioComponentInstanceDispose(first);
            CFRelease(bundle);
            return fail("AU must auto-select the first AWM2-mapped Performance, not P001");
        }
    }
    if (expectFactoryPresets) {
    const CFIndex finalPresetIndex = expectedPresetCount - 1;
    const auto* firstSelection =
        static_cast<const AUPreset*>(CFArrayGetValueAtIndex(
            firstFactoryPresets, finalPresetIndex));
    const auto* secondSelection =
        static_cast<const AUPreset*>(CFArrayGetValueAtIndex(secondFactoryPresets, 2));
    const SInt32 expectedFinalPresetNumber =
        expectUserPerformance
            ? (expectFactoryPresetBank ? 555 : 427)
            : (expectFactoryPresetBank ? 511 : 299);
    bool importedMegaHookNameMatches = !expectUserPerformance;
    bool factoryBankNamesMatch = !expectFactoryPresetBank;
    if (expectFactoryPresetBank) {
        const auto findPreset = [](CFArrayRef presets, SInt32 number) -> const AUPreset* {
            if (presets == nullptr) return nullptr;
            for (CFIndex index = 0; index < CFArrayGetCount(presets); ++index) {
                const auto* candidate = static_cast<const AUPreset*>(
                    CFArrayGetValueAtIndex(presets, index));
                if (candidate != nullptr && candidate->presetNumber == number)
                    return candidate;
            }
            return nullptr;
        };
        const auto* firstFactory = findPreset(firstFactoryPresets, 384);
        const auto* lastFactory = findPreset(firstFactoryPresets, 511);
        char firstFactoryName[512] = {};
        char lastFactoryName[512] = {};
        factoryBankNamesMatch =
            firstFactory != nullptr && lastFactory != nullptr &&
            firstFactory->presetName != nullptr && lastFactory->presetName != nullptr &&
            CFStringGetCString(firstFactory->presetName, firstFactoryName,
                               sizeof(firstFactoryName), kCFStringEncodingUTF8) &&
            CFStringGetCString(lastFactory->presetName, lastFactoryName,
                               sizeof(lastFactoryName), kCFStringEncodingUTF8) &&
            std::strstr(firstFactoryName, "um Trax1") != nullptr &&
            std::strstr(lastFactoryName, "Electric") != nullptr;
    }
    if (expectUserPerformance && firstSelection != nullptr &&
        firstSelection->presetName != nullptr) {
        char importedName[512] = {};
        importedMegaHookNameMatches = CFStringGetCString(
            firstSelection->presetName, importedName, sizeof(importedName),
            kCFStringEncodingUTF8) &&
            std::strstr(importedName, "MegaHook") != nullptr &&
            std::strstr(importedName, "AWM2 MAP MISSING") != nullptr;
    }
    if (firstSelection == nullptr || secondSelection == nullptr ||
        firstSelection->presetNumber != expectedFinalPresetNumber ||
        secondSelection->presetNumber != 2 ||
        !importedMegaHookNameMatches || !factoryBankNamesMatch) {
        CFRelease(firstFactoryPresets);
        CFRelease(secondFactoryPresets);
        AudioUnitUninitialize(first);
        AudioUnitUninitialize(second);
        AudioComponentInstanceDispose(second);
        AudioComponentInstanceDispose(first);
        CFRelease(bundle);
        return fail("Factory Preset list must expose bank*128+slot, Preset bank endpoints, and P044");
    }

    status = AudioUnitSetProperty(
        first, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0,
        firstSelection, sizeof(AUPreset));
    if (status == noErr) {
        status = AudioUnitSetProperty(
            second, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0,
            secondSelection, sizeof(AUPreset));
    }
    if (status != noErr) {
        CFRelease(firstFactoryPresets);
        CFRelease(secondFactoryPresets);
        AudioUnitUninitialize(first);
        AudioUnitUninitialize(second);
        AudioComponentInstanceDispose(second);
        AudioComponentInstanceDispose(first);
        CFRelease(bundle);
        return fail("host could not select independent Factory Presets", status);
    }

    AUPreset firstCurrentPreset{};
    AUPreset secondCurrentPreset{};
    UInt32 currentPresetSize = sizeof(AUPreset);
    status = AudioUnitGetProperty(
        first, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0,
        &firstCurrentPreset, &currentPresetSize);
    if (status == noErr) {
        currentPresetSize = sizeof(AUPreset);
        status = AudioUnitGetProperty(
            second, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0,
            &secondCurrentPreset, &currentPresetSize);
    }
    const bool independentPresetState =
        status == noErr &&
        firstCurrentPreset.presetNumber == expectedFinalPresetNumber &&
        secondCurrentPreset.presetNumber == 2;
    if (firstCurrentPreset.presetName != nullptr)
        CFRelease(firstCurrentPreset.presetName);
    if (secondCurrentPreset.presetName != nullptr)
        CFRelease(secondCurrentPreset.presetName);
    if (!independentPresetState) {
        AudioUnitUninitialize(first);
        AudioUnitUninitialize(second);
        AudioComponentInstanceDispose(second);
        AudioComponentInstanceDispose(first);
        CFRelease(bundle);
        return fail("Factory Preset selection must remain isolated per AU instance",
                    status);
    }

    // The imported MegaHook selection above verifies that the actual P044
    // SysEx is enumerable and selectable in AU. Its voice selectors are not
    // mapped in the current reference Runtime, so restore a mapped fixture
    // Performance before the audio-isolation assertions below.
    if (expectUserPerformance) {
        const auto* mappedFirstSelection =
            static_cast<const AUPreset*>(
                CFArrayGetValueAtIndex(firstFactoryPresets, 2));
        if (mappedFirstSelection == nullptr) {
            AudioUnitUninitialize(first);
            AudioUnitUninitialize(second);
            AudioComponentInstanceDispose(second);
            AudioComponentInstanceDispose(first);
            CFRelease(bundle);
            return fail("mapped fixture Performance is missing from AU preset list");
        }
        status = AudioUnitSetProperty(
            first, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0,
            mappedFirstSelection, sizeof(AUPreset));
        if (status != noErr) {
            AudioUnitUninitialize(first);
            AudioUnitUninitialize(second);
            AudioComponentInstanceDispose(second);
            AudioComponentInstanceDispose(first);
            CFRelease(bundle);
            return fail("could not restore mapped fixture Performance for audio smoke", status);
        }
    }
    } // expectFactoryPresets
    CFRelease(firstFactoryPresets);
    CFRelease(secondFactoryPresets);

    // Both independent tracks receive different notes before their first
    // render callback, matching Logic's normal multitrack scheduling path.
    status = MusicDeviceMIDIEvent(first, 0x90, 60, 110, 0);
    if (status != noErr) {
        AudioUnitUninitialize(first);
        AudioUnitUninitialize(second);
        AudioComponentInstanceDispose(second);
        AudioComponentInstanceDispose(first);
        CFRelease(bundle);
        return fail("could not send MIDI note to first AU", status);
    }
    status = MusicDeviceMIDIEvent(second, 0x90, 67, 110, 0);
    if (status != noErr) {
        AudioUnitUninitialize(first);
        AudioUnitUninitialize(second);
        AudioComponentInstanceDispose(second);
        AudioComponentInstanceDispose(first);
        CFRelease(bundle);
        return fail("could not send MIDI note to second AU", status);
    }

    // Logic can deliver bursts of controller automation around region/track
    // changes. Deliberately exceed the fixed MIDI ingress capacity on BOTH
    // instances. A full/busy per-instance queue must be accounted for locally
    // and must never be surfaced as an Audio Unit error to the host.
    for (UInt32 event = 0; event < 600; ++event) {
        const UInt8 value = static_cast<UInt8>(event & 0x7fU);
        status = MusicDeviceMIDIEvent(first, 0xb0, 1, value, 0);
        if (status != noErr) {
            AudioUnitUninitialize(first);
            AudioUnitUninitialize(second);
            AudioComponentInstanceDispose(second);
            AudioComponentInstanceDispose(first);
            CFRelease(bundle);
            return fail("first AU rejected a dense MIDI controller burst", status);
        }
        status = MusicDeviceMIDIEvent(second, 0xb0, 1, value, 0);
        if (status != noErr) {
            AudioUnitUninitialize(first);
            AudioUnitUninitialize(second);
            AudioComponentInstanceDispose(second);
            AudioComponentInstanceDispose(first);
            CFRelease(bundle);
            return fail("second AU rejected a dense MIDI controller burst", status);
        }
    }

    std::vector<float> firstSamples;
    std::vector<float> secondSamples;
    bool firstAudible = false;
    bool secondAudible = false;
    const bool firstRendered =
        render(first, firstFormat, 0.0, firstSamples, firstAudible);
    const bool secondRendered =
        render(second, secondFormat, 0.0, secondSamples, secondAudible);
    if (!firstRendered || !secondRendered || !firstAudible || !secondAudible ||
        firstSamples.size() != secondSamples.size()) {
        AudioUnitUninitialize(first);
        AudioUnitUninitialize(second);
        AudioComponentInstanceDispose(second);
        AudioComponentInstanceDispose(first);
        CFRelease(bundle);
        return fail("both simultaneous AU instances must produce audible output");
    }

    // The private read-only keyboard bitmap must track incoming MIDI in
    // each AU instance independently. Query after rendering, when the two
    // Note On events have passed through the AU MIDI callbacks.
    cs1x::AudioUnitKeyboardStateSnapshot firstKeyboard{};
    cs1x::AudioUnitKeyboardStateSnapshot secondKeyboard{};
    if (!getKeyboardState(first, firstKeyboard) ||
        !getKeyboardState(second, secondKeyboard) ||
        !keyboardNoteActive(firstKeyboard, 60) ||
        keyboardNoteActive(firstKeyboard, 67) ||
        !keyboardNoteActive(secondKeyboard, 67) ||
        keyboardNoteActive(secondKeyboard, 60)) {
        AudioUnitUninitialize(first);
        AudioUnitUninitialize(second);
        AudioComponentInstanceDispose(second);
        AudioComponentInstanceDispose(first);
        CFRelease(bundle);
        return fail("AU keyboard activity must be accurate and isolated per instance");
    }

    status = MusicDeviceMIDIEvent(first, 0x80, 60, 0, 0);
    if (status == noErr)
        status = MusicDeviceMIDIEvent(second, 0x80, 67, 0, 0);
    if (status != noErr ||
        !getKeyboardState(first, firstKeyboard) ||
        !getKeyboardState(second, secondKeyboard) ||
        keyboardNoteActive(firstKeyboard, 60) ||
        keyboardNoteActive(secondKeyboard, 67)) {
        AudioUnitUninitialize(first);
        AudioUnitUninitialize(second);
        AudioComponentInstanceDispose(second);
        AudioComponentInstanceDispose(first);
        CFRelease(bundle);
        return fail("AU keyboard activity must clear on MIDI Note Off", status);
    }

    // The Data Editor command is only actionable when a RuntimeBundle has
    // been activated. The first CI pass intentionally tests the no-runtime
    // fallback path, so it checks read-only state but skips edit commands.
    cs1x::Cs1xPanelEditSnapshot firstEdit{};
    cs1x::Cs1xPanelEditSnapshot secondEdit{};
    if (!getPanelEditState(first, firstEdit) ||
        !getPanelEditState(second, secondEdit)) {
        AudioUnitUninitialize(first);
        AudioUnitUninitialize(second);
        AudioComponentInstanceDispose(second);
        AudioComponentInstanceDispose(first);
        CFRelease(bundle);
        return fail("AU Data Editor state property must be available");
    }
    if (expectFactoryPresets) {
        // With a real/synthetic RuntimeBundle, edits must remain local to
        // the selected Logic track. Select Filter Cutoff (Data List offset
        // 17), then turn the encoder by one detent on the first instance.
        if (!sendPanelEditCommand(first,
                cs1x::Cs1xPanelEditCommand::SelectParameter, 17)) {
            AudioUnitUninitialize(first);
            AudioUnitUninitialize(second);
            AudioComponentInstanceDispose(second);
            AudioComponentInstanceDispose(first);
            CFRelease(bundle);
            return 1;
        }
        std::vector<float> editorSamples;
        bool editorAudible = false;
        if (!render(first, firstFormat, 1024.0, editorSamples, editorAudible) ||
            !getPanelEditState(first, firstEdit) ||
            !getPanelEditState(second, secondEdit) ||
            firstEdit.parameterOffset != 17 ||
            secondEdit.parameterOffset == 17) {
            AudioUnitUninitialize(first);
            AudioUnitUninitialize(second);
            AudioComponentInstanceDispose(second);
            AudioComponentInstanceDispose(first);
            CFRelease(bundle);
            return fail("AU Data Editor selection must be applied and isolated per instance");
        }

        const bool increment = firstEdit.parameterValue < 127;
        const auto expectedEditValue = static_cast<std::uint8_t>(
            firstEdit.parameterValue + (increment ? 1 : -1));
        if (!sendPanelEditCommand(first,
                increment ? cs1x::Cs1xPanelEditCommand::EncoderUp
                          : cs1x::Cs1xPanelEditCommand::EncoderDown, 1) ||
            !render(first, firstFormat, 1536.0, editorSamples, editorAudible) ||
            !getPanelEditState(first, firstEdit) ||
            !getPanelEditState(second, secondEdit) ||
            firstEdit.parameterOffset != 17 ||
            firstEdit.parameterValue != expectedEditValue ||
            secondEdit.parameterOffset == 17) {
            AudioUnitUninitialize(first);
            AudioUnitUninitialize(second);
            AudioComponentInstanceDispose(second);
            AudioComponentInstanceDispose(first);
            CFRelease(bundle);
            return fail("AU Data Encoder must change the selected byte in one instance only");
        }
    }

    double outputDifference = 0.0;
    for (std::size_t i = 0; i < firstSamples.size(); ++i)
        outputDifference += std::abs(
            static_cast<double>(firstSamples[i]) -
            static_cast<double>(secondSamples[i]));
    if (outputDifference < 0.01) {
        AudioUnitUninitialize(first);
        AudioUnitUninitialize(second);
        AudioComponentInstanceDispose(second);
        AudioComponentInstanceDispose(first);
        CFRelease(bundle);
        return fail("two AU instances rendered identical audio despite different MIDI notes");
    }

    // Exercise the actual callback concurrency that occurs when Logic's
    // MIDI scheduler feeds a track while its audio render thread is active.
    // Both AU instances receive note-on/off bursts from a producer thread as
    // the main thread continues rendering each track.
    std::atomic<bool> producerFailed{false};
    std::thread midiProducer([&]() {
        for (UInt32 event = 0; event < 800; ++event) {
            const UInt8 noteA = static_cast<UInt8>(48 + (event % 24));
            const UInt8 noteB = static_cast<UInt8>(60 + (event % 24));
            const UInt32 statusA = (event & 1U) ? 0x80U : 0x90U;
            const UInt32 statusB = (event & 1U) ? 0x80U : 0x90U;
            if (MusicDeviceMIDIEvent(first, statusA, noteA,
                                     (event & 1U) ? 0U : 90U, 0) != noErr)
                producerFailed.store(true, std::memory_order_relaxed);
            if (MusicDeviceMIDIEvent(second, statusB, noteB,
                                     (event & 1U) ? 0U : 100U, 0) != noErr)
                producerFailed.store(true, std::memory_order_relaxed);
        }
    });

    bool concurrentRenderFailed = false;
    for (UInt32 block = 1; block <= 32; ++block) {
        bool ignoredAudibleA = false;
        bool ignoredAudibleB = false;
        std::vector<float> concurrentA;
        std::vector<float> concurrentB;
        if (!render(first, firstFormat, 512.0 * block,
                    concurrentA, ignoredAudibleA) ||
            !render(second, secondFormat, 512.0 * block,
                    concurrentB, ignoredAudibleB)) {
            concurrentRenderFailed = true;
            break;
        }
    }
    midiProducer.join();
    if (producerFailed.load(std::memory_order_relaxed) || concurrentRenderFailed) {
        AudioUnitUninitialize(first);
        AudioUnitUninitialize(second);
        AudioComponentInstanceDispose(second);
        AudioComponentInstanceDispose(first);
        CFRelease(bundle);
        return fail("concurrent MIDI scheduling and AU rendering failed");
    }

    AudioUnitUninitialize(second);
    AudioUnitUninitialize(first);
    AudioComponentInstanceDispose(second);
    AudioComponentInstanceDispose(first);
    CFBundleUnloadExecutable(bundle);
    CFRelease(bundle);

    std::puts("PASS: two independent CS1x AU instances initialized simultaneously; "
              "MIDI/render state is isolated per track.");
    return 0;
}
