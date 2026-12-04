#include <AudioToolbox/AudioToolbox.h>
#include <AudioUnit/AudioUnit.h>
#include <CoreFoundation/CoreFoundation.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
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

bool configureStereoFloat(AudioUnit unit) {
    AudioStreamBasicDescription format{};
    format.mSampleRate = 44100.0;
    format.mFormatID = kAudioFormatLinearPCM;
    format.mFormatFlags = kAudioFormatFlagsNativeFloatPacked;
    format.mBytesPerPacket = 2 * sizeof(float);
    format.mFramesPerPacket = 1;
    format.mBytesPerFrame = 2 * sizeof(float);
    format.mChannelsPerFrame = 2;
    format.mBitsPerChannel = 8 * sizeof(float);
    return AudioUnitSetProperty(
        unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0,
        &format, sizeof(format)) == noErr;
}

bool render(AudioUnit unit, std::vector<float>& samples, bool& nonZero) {
    constexpr UInt32 frames = 512;
    samples.assign(frames * 2, 0.0f);
    struct OneBufferList {
        UInt32 count;
        AudioBuffer buffer;
    } buffers{};
    buffers.count = 1;
    buffers.buffer.mNumberChannels = 2;
    buffers.buffer.mDataByteSize =
        static_cast<UInt32>(samples.size() * sizeof(float));
    buffers.buffer.mData = samples.data();

    AudioTimeStamp timestamp{};
    timestamp.mFlags = kAudioTimeStampSampleTimeValid;
    timestamp.mSampleTime = 0.0;
    AudioUnitRenderActionFlags flags = 0;
    const OSStatus status = AudioUnitRender(
        unit, &flags, &timestamp, 0, frames,
        reinterpret_cast<AudioBufferList*>(&buffers));
    if (status != noErr) {
        fail("AudioUnitRender failed", status);
        return false;
    }
    nonZero = std::any_of(samples.begin(), samples.end(),
                          [](float value) { return value > 1.0e-7f || value < -1.0e-7f; });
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

    if (!configureStereoFloat(first) || !configureStereoFloat(second)) {
        AudioComponentInstanceDispose(second);
        AudioComponentInstanceDispose(first);
        CFRelease(bundle);
        return fail("could not configure both AU output buses");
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

    // Only instance A receives a note. B must remain silent, proving that the
    // per-instance MIDI/voice/render state is not accidentally shared.
    status = MusicDeviceMIDIEvent(first, 0x90, 60, 110, 0);
    if (status != noErr) {
        AudioUnitUninitialize(first);
        AudioUnitUninitialize(second);
        AudioComponentInstanceDispose(second);
        AudioComponentInstanceDispose(first);
        CFRelease(bundle);
        return fail("could not send MIDI note to first AU", status);
    }

    std::vector<float> firstAudio;
    std::vector<float> secondAudio;
    bool firstAudible = false;
    bool secondAudible = false;
    const bool firstRendered = render(first, firstAudio, firstAudible);
    const bool secondRendered = render(second, secondAudio, secondAudible);
    if (!firstRendered || !secondRendered || !firstAudible || secondAudible) {
        AudioUnitUninitialize(first);
        AudioUnitUninitialize(second);
        AudioComponentInstanceDispose(second);
        AudioComponentInstanceDispose(first);
        CFRelease(bundle);
        return fail("instance A note leaked into B, or A did not render independently");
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
    if (!render(second, secondAudio, secondAudible) || !secondAudible) {
        AudioUnitUninitialize(first);
        AudioUnitUninitialize(second);
        AudioComponentInstanceDispose(second);
        AudioComponentInstanceDispose(first);
        CFRelease(bundle);
        return fail("second AU did not render its own MIDI note");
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
