#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>
#import <AudioToolbox/AudioToolbox.h>
#import <CoreMIDI/CoreMIDI.h>
#import <CoreAudio/CoreAudio.h>

#include "cs1x/cs1x_runtime_session.hpp"
#include "cs1x/midi1_byte_stream_parser.hpp"
#include "cs1x/midi_keyboard_state.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {
constexpr std::size_t kVoiceCount = 32;
constexpr std::size_t kQueueSize = 1024;
constexpr double kTau = 6.28318530717958647692;

struct MidiEvent { UInt8 status{}, data1{}, data2{}; };
struct Voice {
    bool active{}, releasing{};
    UInt8 channel{}, note{}, velocity{};
    double phase{}, frequency{};
    float envelope{};
    UInt64 age{};
};

struct AudioDeviceDescriptor {
    AudioDeviceID deviceID{};
    std::string uid;
    std::string name;
    UInt32 bufferFrames{};
    UInt32 bufferMinimum{};
    UInt32 bufferMaximum{};
    Float64 nominalSampleRate{};
    bool canSetBufferSize{};
};

struct MidiInputDescriptor {
    MIDIEndpointRef endpoint{};
    SInt32 uniqueID{};
    std::string name;
};

std::string cfStringToUtf8(CFStringRef value) {
    if (value == nullptr) return {};
    const CFIndex capacity =
        CFStringGetMaximumSizeForEncoding(CFStringGetLength(value),
                                          kCFStringEncodingUTF8) + 1;
    if (capacity <= 1) return {};
    std::vector<char> buffer(static_cast<std::size_t>(capacity), '\0');
    if (!CFStringGetCString(value, buffer.data(), capacity,
                            kCFStringEncodingUTF8))
        return {};
    return std::string(buffer.data());
}

std::string audioDeviceStringProperty(
    AudioDeviceID deviceID, AudioObjectPropertySelector selector) {
    AudioObjectPropertyAddress address{
        selector, kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain
    };
    CFStringRef value = nullptr;
    UInt32 size = sizeof(value);
    if (AudioObjectGetPropertyData(deviceID, &address, 0, nullptr,
                                   &size, &value) != noErr ||
        value == nullptr)
        return {};
    const auto text = cfStringToUtf8(value);
    CFRelease(value);
    return text;
}

bool audioDeviceHasOutput(AudioDeviceID deviceID) {
    AudioObjectPropertyAddress address{
        kAudioDevicePropertyStreamConfiguration,
        kAudioDevicePropertyScopeOutput,
        kAudioObjectPropertyElementMain
    };
    UInt32 size = 0;
    if (AudioObjectGetPropertyDataSize(deviceID, &address, 0, nullptr,
                                       &size) != noErr ||
        size < sizeof(AudioBufferList))
        return false;

    std::vector<std::uint8_t> storage(size);
    auto* list = reinterpret_cast<AudioBufferList*>(storage.data());
    if (AudioObjectGetPropertyData(deviceID, &address, 0, nullptr,
                                   &size, list) != noErr)
        return false;
    for (UInt32 i = 0; i < list->mNumberBuffers; ++i)
        if (list->mBuffers[i].mNumberChannels > 0)
            return true;
    return false;
}

UInt32 audioDeviceBufferFrames(AudioDeviceID deviceID) {
    AudioObjectPropertyAddress address{
        kAudioDevicePropertyBufferFrameSize,
        kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain
    };
    UInt32 value = 0;
    UInt32 size = sizeof(value);
    if (AudioObjectGetPropertyData(deviceID, &address, 0, nullptr,
                                   &size, &value) != noErr)
        return 0;
    return value;
}

bool audioDeviceBufferRange(
    AudioDeviceID deviceID, UInt32& minimum, UInt32& maximum,
    bool& settable) {
    AudioObjectPropertyAddress address{
        kAudioDevicePropertyBufferFrameSize,
        kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain
    };
    Boolean writable = false;
    if (AudioObjectIsPropertySettable(deviceID, &address,
                                      &writable) != noErr)
        writable = false;
    settable = writable == true;

    AudioObjectPropertyAddress rangeAddress{
        kAudioDevicePropertyBufferFrameSizeRange,
        kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain
    };
    AudioValueRange range{};
    UInt32 size = sizeof(range);
    if (AudioObjectGetPropertyData(deviceID, &rangeAddress, 0, nullptr,
                                   &size, &range) != noErr)
        return false;
    minimum = static_cast<UInt32>(std::max<Float64>(1.0, range.mMinimum));
    maximum = static_cast<UInt32>(std::max<Float64>(range.mMinimum,
                                                    range.mMaximum));
    return maximum >= minimum;
}

Float64 audioDeviceNominalRate(AudioDeviceID deviceID) {
    AudioObjectPropertyAddress address{
        kAudioDevicePropertyNominalSampleRate,
        kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain
    };
    Float64 value = 0.0;
    UInt32 size = sizeof(value);
    if (AudioObjectGetPropertyData(deviceID, &address, 0, nullptr,
                                   &size, &value) != noErr)
        return 0.0;
    return value;
}

std::vector<AudioDeviceDescriptor> enumerateAudioOutputDevices() {
    std::vector<AudioDeviceDescriptor> result;
    AudioObjectPropertyAddress address{
        kAudioHardwarePropertyDevices,
        kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain
    };
    UInt32 size = 0;
    if (AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &address,
                                       0, nullptr, &size) != noErr ||
        size < sizeof(AudioDeviceID))
        return result;

    std::vector<AudioDeviceID> ids(size / sizeof(AudioDeviceID));
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &address,
                                   0, nullptr, &size, ids.data()) != noErr)
        return result;

    for (const auto deviceID : ids) {
        if (deviceID == kAudioObjectUnknown ||
            !audioDeviceHasOutput(deviceID))
            continue;
        AudioDeviceDescriptor item;
        item.deviceID = deviceID;
        item.uid = audioDeviceStringProperty(deviceID,
                                             kAudioDevicePropertyDeviceUID);
        item.name = audioDeviceStringProperty(deviceID,
                                              kAudioObjectPropertyName);
        if (item.uid.empty()) continue;
        if (item.name.empty())
            item.name = "Audio Device " + std::to_string(deviceID);
        item.bufferFrames = audioDeviceBufferFrames(deviceID);
        (void)audioDeviceBufferRange(deviceID, item.bufferMinimum,
                                     item.bufferMaximum,
                                     item.canSetBufferSize);
        item.nominalSampleRate = audioDeviceNominalRate(deviceID);
        result.push_back(std::move(item));
    }
    return result;
}

std::vector<MidiInputDescriptor> enumerateMidiInputs() {
    std::vector<MidiInputDescriptor> result;
    const ItemCount count = MIDIGetNumberOfSources();
    result.reserve(static_cast<std::size_t>(count));
    for (ItemCount index = 0; index < count; ++index) {
        const MIDIEndpointRef endpoint = MIDIGetSource(index);
        if (endpoint == 0) continue;
        SInt32 uniqueID = 0;
        if (MIDIObjectGetIntegerProperty(endpoint, kMIDIPropertyUniqueID,
                                         &uniqueID) != noErr)
            continue;
        CFStringRef displayName = nullptr;
        if (MIDIObjectGetStringProperty(endpoint, kMIDIPropertyDisplayName,
                                        &displayName) != noErr ||
            displayName == nullptr) {
            if (displayName != nullptr) CFRelease(displayName);
            displayName = nullptr;
            (void)MIDIObjectGetStringProperty(endpoint, kMIDIPropertyName,
                                              &displayName);
        }
        MidiInputDescriptor item;
        item.endpoint = endpoint;
        item.uniqueID = uniqueID;
        item.name = cfStringToUtf8(displayName);
        if (displayName != nullptr) CFRelease(displayName);
        if (item.name.empty())
            item.name = "MIDI Input " + std::to_string(uniqueID);
        result.push_back(std::move(item));
    }
    return result;
}

AudioDeviceID defaultAudioOutputDevice() {
    AudioObjectPropertyAddress address{
        kAudioHardwarePropertyDefaultOutputDevice,
        kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain
    };
    AudioDeviceID deviceID = kAudioObjectUnknown;
    UInt32 size = sizeof(deviceID);
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &address,
                                   0, nullptr, &size, &deviceID) != noErr)
        return kAudioObjectUnknown;
    return deviceID;
}

class StandaloneEngine {
public:
    StandaloneEngine() {
        const float defaults[13] = {96,12,48,0,64,0,64,64,0,3,2,0,0};
        for (std::size_t i=0;i<13;++i) parameters_[i].store(defaults[i]);

        const auto bundleDirectory = cs1x::defaultCs1xRuntimeBundleDirectory();
        if (!bundleDirectory.empty()) {
            std::string loadError;
            if (!loadRuntimeBundle(bundleDirectory, false, &loadError)) {
                NSLog(@"CS1x Standalone: runtime bundle not activated: %s",
                      loadError.c_str());
            }
        }
    }

    // Prepare a replacement session off the audio path. The native app stops
    // CoreAudio and disconnects CoreMIDI before calling this method, so the
    // owning pointer is never replaced while a host callback can access it.
    bool loadRuntimeBundle(const std::string& directory,
                           bool allowHypothesis,
                           std::string* error = nullptr) {
        if (directory.empty()) {
            if (error) *error = "Runtime bundle directory is empty";
            return false;
        }
        auto candidate = std::make_unique<cs1x::Cs1xRuntimeSession>();
        if (!candidate->loadBundleDirectory(directory, allowHypothesis, error))
            return false;
        const auto userPerformanceDirectory =
            cs1x::defaultCs1xPerformanceLibraryDirectory();
        std::string importError;
        if (!candidate->loadPerformanceLibraryDirectory(
                userPerformanceDirectory, &importError)) {
            NSLog(@"CS1x Standalone: User Performance import failed: %s",
                  importError.c_str());
        }
        runtime_ = std::move(candidate);
        referenceRuntimeMode_ = allowHypothesis;
        return true;
    }

    std::array<std::uint8_t, 128> keyboardStateSnapshot() const noexcept {
        return keyboardState_.snapshot();
    }

    bool runtimeReady() const noexcept {
        return runtime_ && runtime_->ready();
    }

    bool referenceRuntimeMode() const noexcept {
        return runtimeReady() && referenceRuntimeMode_;
    }

    std::size_t performanceBankCount() const noexcept {
        return runtimeReady() ? runtime_->performanceBankCount() : 0U;
    }

    std::string performanceBankName(std::size_t bank) const {
        return runtimeReady() ? runtime_->performanceBankName(bank) : std::string{};
    }

    std::size_t performancePresetCount(std::size_t bank) const noexcept {
        if (!runtimeReady()) return 0U;
        std::size_t count = 0;
        for (std::size_t slot = 0; slot < 128; ++slot)
            if (runtime_->isPerformanceSlotAvailable(bank, slot)) ++count;
        return count;
    }

    bool isPerformanceSlotPresent(std::size_t bank,
                                  std::size_t slot) const noexcept {
        return runtimeReady() &&
               runtime_->isPerformanceSlotPresent(bank, slot);
    }

    bool isPerformanceSlotAvailable(std::size_t bank,
                                    std::size_t slot) const noexcept {
        return runtimeReady() &&
               runtime_->isPerformanceSlotAvailable(bank, slot);
    }

    std::string performancePresetName(std::size_t bank,
                                      std::size_t slot) const {
        return runtimeReady()
            ? runtime_->performancePresetName(bank, slot) : std::string{};
    }

    std::int16_t currentPerformanceBankIndex() const noexcept {
        return runtimeReady() ? runtime_->currentPerformanceBankIndex() : -1;
    }

    std::int16_t currentPerformanceSlot() const noexcept {
        return runtimeReady() ? runtime_->currentPerformanceSlot() : -1;
    }

    bool performanceSelectionPending() const noexcept {
        return runtimeReady() && runtime_->hasPendingPerformanceSelection();
    }

    std::uint64_t droppedMidiEvents() const noexcept {
        return droppedMidiEvents_.load(std::memory_order_acquire);
    }

    std::uint64_t rejectedMidiEvents() const noexcept {
        return rejectedMidiEvents_.load(std::memory_order_acquire);
    }

    std::uint64_t stolenReleaseTailCount() const noexcept {
        return runtimeReady() ? runtime_->stolenReleaseTailCount() : 0U;
    }

    cs1x::DspPreviewPreset dspPreviewPreset() const noexcept {
        return runtimeReady() ? runtime_->dspPreviewPreset() : cs1x::DspPreviewPreset::Off;
    }
    std::uint8_t dspPreviewWetPercent() const noexcept {
        return runtimeReady() ? runtime_->dspPreviewWetPercent() : 0U;
    }

    bool selectPerformancePreset(std::size_t bank,
                                 std::size_t slot) noexcept {
        return runtimeReady() &&
               runtime_->requestPerformancePreset(bank, slot);
    }

    std::array<float, 13> parameterSnapshot() const noexcept {
        std::array<float, 13> result{};
        for (std::size_t i = 0; i < result.size(); ++i)
            result[i] = parameters_[i].load(std::memory_order_acquire);
        return result;
    }

    cs1x::Cs1xPanelEditSnapshot panelEditSnapshot() const noexcept {
        return runtimeReady() ? runtime_->panelEditSnapshot()
                              : cs1x::Cs1xPanelEditSnapshot{};
    }

    bool enqueuePanelEditControl(const char* control, std::uint8_t value) noexcept {
        return runtimeReady() &&
            runtime_->enqueuePanelControl(control, value) ==
                cs1x::Swp00HostInputStatus::Accepted;
    }

    void setParameter(UInt32 id,float value) noexcept {
        const float maximum = id == 8 ? 29.0f :
            (id == 9 ? 4.0f : ((id == 10 || id == 11) ? 2.0f :
             id == 12 ? 15.0f : 127.0f));
        const auto clamped = std::clamp(value, 0.0f, maximum);
        if (runtime_ && runtime_->ready()) {
            const auto panelValue = static_cast<std::uint8_t>(clamped);
            switch (id) {
            case 0: (void)runtime_->enqueuePanelControl("master_volume", panelValue); break;
            case 1: (void)runtime_->enqueuePanelControl("attack", panelValue); break;
            case 2: (void)runtime_->enqueuePanelControl("release", panelValue); break;
            case 4: (void)runtime_->enqueuePanelControl("cutoff", panelValue); break;
            case 5: (void)runtime_->enqueuePanelControl("resonance", panelValue); break;
            case 6: (void)runtime_->enqueuePanelControl("assign1", panelValue); break;
            case 7: (void)runtime_->enqueuePanelControl("assign2", panelValue); break;
            case 8: (void)runtime_->enqueuePanelControl("assign1_selector", panelValue); break;
            case 9: runtime_->setDspPreview(
                        static_cast<cs1x::DspPreviewPreset>(
                            std::clamp<int>(static_cast<int>(std::lround(clamped)), 0, 4)),
                        runtime_->dspPreviewWetPercent()); break;
            case 10: (void)runtime_->enqueuePanelControl("scene", panelValue); break;
            case 11: (void)runtime_->enqueuePanelControl("mode", panelValue); break;
            case 12: (void)runtime_->enqueuePanelControl("part", panelValue); break;
            default: break;
            }
        }
        if(id<parameters_.size())parameters_[id].store(clamped,std::memory_order_relaxed);
    }
    void enqueueMIDI(UInt8 status,UInt8 d1,UInt8 d2) noexcept {
        const UInt8 command = status & 0xF0U;
        const UInt8 channel = status & 0x0FU;
        if (command == 0x90U) {
            keyboardState_.noteOn(channel, d1, d2);
        } else if (command == 0x80U) {
            keyboardState_.noteOff(channel, d1);
        } else if (command == 0xB0U && (d1 == 120U || d1 == 123U)) {
            keyboardState_.allNotesOff(channel);
        }

        if (runtime_ && runtime_->ready()) {
            const UInt8 command = status & 0xF0U;
            // Match the AU's bank-library extension in Performance mode.
            // In Multi mode the runtime rejects these requests here, so the
            // original XG CC0/Program Change event continues to Multi routing.
            if (command == 0xB0U && d1 == 0U &&
                runtime_->requestPerformanceBankSelect(d2))
                return;
            if (command == 0xC0U &&
                runtime_->requestPerformanceProgramChange(d1))
                return;
            const auto queued = runtime_->enqueueMidi(status, d1, d2);
            if (queued != cs1x::Swp00HostInputStatus::Accepted)
                droppedMidiEvents_.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        while(queueProducerLock_.test_and_set(std::memory_order_acquire)) {}
        const auto write=writeIndex_.load(std::memory_order_relaxed),next=(write+1)%kQueueSize;
        if(next==readIndex_.load(std::memory_order_acquire)) {
            droppedMidiEvents_.fetch_add(1, std::memory_order_relaxed);
            queueProducerLock_.clear(std::memory_order_release);
            return;
        }
        queue_[write]={status,d1,d2};writeIndex_.store(next,std::memory_order_release);
        queueProducerLock_.clear(std::memory_order_release);
    }
    OSStatus render(AudioBufferList* output,UInt32 frames) noexcept {
        if(!output||output->mNumberBuffers==0||!output->mBuffers[0].mData)return kAudio_ParamError;
        auto* samples=static_cast<float*>(output->mBuffers[0].mData);
        if (runtime_ && runtime_->ready()) {
            const auto result = runtime_->renderInterleaved(samples, frames);
            if (result.rejectedEvents != 0)
                rejectedMidiEvents_.fetch_add(result.rejectedEvents,
                                              std::memory_order_relaxed);
            if (result.status != cs1x::Swp00MidiBlockStatus::Rendered)
                return kAudio_ParamError;
            return noErr;
        }
        const double rate=44100.0;
        const float master=parameters_[0].load(std::memory_order_relaxed)/127.0f;
        const float attack=parameters_[1].load(std::memory_order_relaxed),release=parameters_[2].load(std::memory_order_relaxed);
        const unsigned wave=static_cast<unsigned>(std::clamp(parameters_[3].load(std::memory_order_relaxed),0.0f,2.0f));
        const float attackStep=static_cast<float>(1.0/((1.0+(attack/127.0)*1499.0)*.001*rate));
        const float releaseStep=static_cast<float>(1.0/((5.0+(release/127.0)*3995.0)*.001*rate));
        const double bend=pitchBend_.load(std::memory_order_relaxed);
        for(UInt32 frame=0;frame<frames;++frame){
            consumeEvents();float mixed=0.0f;
            for(auto& voice:voices_){
                if(!voice.active)continue;
                if(voice.releasing){voice.envelope-=releaseStep;if(voice.envelope<=0.0f){voice={};continue;}}
                else voice.envelope=std::min(1.0f,voice.envelope+attackStep);
                float sample=wave==0?static_cast<float>(std::sin(voice.phase*kTau)):
                    wave==1?static_cast<float>(2.0*voice.phase-1.0):(voice.phase<.5?.8f:-.8f);
                mixed+=sample*voice.envelope*(static_cast<float>(voice.velocity)/127.0f);
                voice.phase+=(voice.frequency*std::pow(2.0,(bend*2.0)/12.0))/rate;
                if(voice.phase>=1.0)voice.phase-=std::floor(voice.phase);
            }
            mixed=std::clamp(mixed*master*.16f,-.98f,.98f);
            samples[static_cast<std::size_t>(frame)*2]=mixed;
            samples[static_cast<std::size_t>(frame)*2+1]=mixed;
        }
        return noErr;
    }
private:
    void consumeEvents() noexcept {
        auto read=readIndex_.load(std::memory_order_relaxed);const auto write=writeIndex_.load(std::memory_order_acquire);
        while(read!=write){const auto e=queue_[read];processMIDI(e.status,e.data1,e.data2);read=(read+1)%kQueueSize;}
        readIndex_.store(read,std::memory_order_release);
    }
    void processMIDI(UInt8 status,UInt8 d1,UInt8 d2) noexcept {
        const UInt8 command=status&0xF0,channel=status&0x0F;
        if(command==0x90&&d2){
            Voice* selected=nullptr;
            for(auto& v:voices_){if(v.active&&v.channel==channel&&v.note==d1){selected=&v;break;}if(!v.active&&!selected)selected=&v;}
            if(!selected){selected=&voices_[0];for(auto& v:voices_)if(v.age<selected->age)selected=&v;}
            *selected={};selected->active=true;selected->channel=channel;selected->note=d1;selected->velocity=d2;
            selected->frequency=440.0*std::pow(2.0,(int(d1)-69)/12.0);selected->age=++ageCounter_;
        }else if(command==0x80||(command==0x90&&!d2)){
            for(auto& v:voices_)if(v.active&&v.channel==channel&&v.note==d1&&!v.releasing){v.releasing=true;break;}
        }else if(command==0xE0){const int raw=int(d1)|(int(d2)<<7);pitchBend_.store((raw-8192)/8192.0,std::memory_order_relaxed);}
        else if(command==0xB0&&d1==120){for(auto& v:voices_)if(v.active&&v.channel==channel)v={};}
        else if(command==0xB0&&d1==123){for(auto& v:voices_)if(v.active&&v.channel==channel)v.releasing=true;}
    }
    cs1x::MidiKeyboardState keyboardState_;
    std::unique_ptr<cs1x::Cs1xRuntimeSession> runtime_;
    bool referenceRuntimeMode_{};
    std::array<std::atomic<float>,13> parameters_{};
    std::atomic<std::uint64_t> droppedMidiEvents_{0};
    std::atomic<std::uint64_t> rejectedMidiEvents_{0};
    std::array<MidiEvent,kQueueSize> queue_{};
    std::atomic_flag queueProducerLock_ = ATOMIC_FLAG_INIT;
    std::atomic<std::size_t> writeIndex_{0},readIndex_{0};
    std::atomic<double> pitchBend_{0.0};
    std::array<Voice,kVoiceCount> voices_{};
    UInt64 ageCounter_{};
};
static OSStatus outputRender(void* context,AudioUnitRenderActionFlags*,const AudioTimeStamp*,UInt32,UInt32 frames,AudioBufferList* ioData){
    auto* engine=static_cast<StandaloneEngine*>(context);return engine?engine->render(ioData,frames):kAudio_ParamError;
}
struct MidiSourceContext {
    StandaloneEngine* engine{};
    cs1x::Midi1ByteStreamParser parser{};
};

static void midiRead(const MIDIPacketList* packets, void*, void* sourceContext) {
    auto* source = static_cast<MidiSourceContext*>(sourceContext);
    if (!source || !source->engine || !packets) return;

    const MIDIPacket* packet = &packets->packet[0];
    for (UInt32 i = 0; i < packets->numPackets; ++i) {
        source->parser.consume(packet->data, packet->length,
            [source](std::uint8_t status, std::uint8_t data1,
                     std::uint8_t data2) noexcept {
                source->engine->enqueueMIDI(status, data1, data2);
            });
        packet = MIDIPacketNext(packet);
    }
}
class StandaloneAudioHost {
public:
    explicit StandaloneAudioHost(StandaloneEngine& engine):engine_(engine){}
    ~StandaloneAudioHost(){stop();}

    OSStatus start() {
        return startAudio({}, 0);
    }

    OSStatus startAudio(const std::string& requestedUID,
                        UInt32 requestedBufferFrames) {
        stopAudio();

        const auto devices = enumerateAudioOutputDevices();
        const AudioDeviceID requestedDefault = requestedUID.empty()
            ? defaultAudioOutputDevice() : kAudioObjectUnknown;
        auto selected = devices.end();
        if (requestedUID.empty()) {
            selected = std::find_if(devices.begin(), devices.end(),
                [requestedDefault](const AudioDeviceDescriptor& item) {
                    return item.deviceID == requestedDefault;
                });
        } else {
            selected = std::find_if(devices.begin(), devices.end(),
                [&requestedUID](const AudioDeviceDescriptor& item) {
                    return item.uid == requestedUID;
                });
        }
        if (selected == devices.end())
            return kAudio_ParamError;

        if (requestedBufferFrames != 0 &&
            requestedBufferFrames != selected->bufferFrames) {
            if (!selected->canSetBufferSize)
                return kAudio_ParamError;
            AudioObjectPropertyAddress bufferAddress{
                kAudioDevicePropertyBufferFrameSize,
                kAudioObjectPropertyScopeGlobal,
                kAudioObjectPropertyElementMain
            };
            UInt32 requested = requestedBufferFrames;
            const OSStatus bufferStatus = AudioObjectSetPropertyData(
                selected->deviceID, &bufferAddress, 0, nullptr,
                sizeof(requested), &requested);
            if (bufferStatus != noErr)
                return bufferStatus;
        }

        AudioComponentDescription desc{};
        desc.componentType = kAudioUnitType_Output;
        desc.componentSubType = kAudioUnitSubType_HALOutput;
        desc.componentManufacturer = kAudioUnitManufacturer_Apple;
        AudioComponent component = AudioComponentFindNext(nullptr, &desc);
        if (!component) return kAudio_ParamError;

        OSStatus status = AudioComponentInstanceNew(component, &unit_);
        if (status != noErr) {
            stopAudio();
            return status;
        }

        UInt32 enableOutput = 1;
        status = AudioUnitSetProperty(
            unit_, kAudioOutputUnitProperty_EnableIO,
            kAudioUnitScope_Output, 0,
            &enableOutput, sizeof(enableOutput));
        if (status != noErr) {
            stopAudio();
            return status;
        }

        UInt32 disableInput = 0;
        status = AudioUnitSetProperty(
            unit_, kAudioOutputUnitProperty_EnableIO,
            kAudioUnitScope_Input, 1,
            &disableInput, sizeof(disableInput));
        if (status != noErr) {
            stopAudio();
            return status;
        }

        AudioDeviceID deviceID = selected->deviceID;
        status = AudioUnitSetProperty(
            unit_, kAudioOutputUnitProperty_CurrentDevice,
            kAudioUnitScope_Global, 0,
            &deviceID, sizeof(deviceID));
        if (status != noErr) {
            stopAudio();
            return status;
        }

        // The SWP00 renderer runs at 44.1 kHz. HALOutput performs the
        // device-side conversion where the selected output device requires it.
        AudioStreamBasicDescription fmt{};
        fmt.mSampleRate = 44100.0;
        fmt.mFormatID = kAudioFormatLinearPCM;
        fmt.mFormatFlags = kAudioFormatFlagsNativeFloatPacked;
        fmt.mBytesPerPacket = sizeof(float) * 2;
        fmt.mFramesPerPacket = 1;
        fmt.mBytesPerFrame = sizeof(float) * 2;
        fmt.mChannelsPerFrame = 2;
        fmt.mBitsPerChannel = 32;
        status = AudioUnitSetProperty(
            unit_, kAudioUnitProperty_StreamFormat,
            kAudioUnitScope_Input, 0, &fmt, sizeof(fmt));
        if (status != noErr) {
            stopAudio();
            return status;
        }

        AURenderCallbackStruct callback{};
        callback.inputProc = outputRender;
        callback.inputProcRefCon = &engine_;
        status = AudioUnitSetProperty(
            unit_, kAudioUnitProperty_SetRenderCallback,
            kAudioUnitScope_Input, 0, &callback, sizeof(callback));
        if (status != noErr) {
            stopAudio();
            return status;
        }

        status = AudioUnitInitialize(unit_);
        if (status != noErr) {
            stopAudio();
            return status;
        }
        initialized_ = true;
        status = AudioOutputUnitStart(unit_);
        if (status != noErr) {
            stopAudio();
            return status;
        }
        started_ = true;

        audioDeviceUID_ = selected->uid;
        bufferFrames_ = audioDeviceBufferFrames(deviceID);
        if (bufferFrames_ == 0) bufferFrames_ = requestedBufferFrames;
        nominalSampleRate_ = audioDeviceNominalRate(deviceID);
        return noErr;
    }

    void stopAudio() {
        if (started_) AudioOutputUnitStop(unit_);
        if (initialized_) AudioUnitUninitialize(unit_);
        if (unit_) AudioComponentInstanceDispose(unit_);
        unit_ = nullptr;
        started_ = initialized_ = false;
    }

    OSStatus startMIDI(SInt32 requestedUniqueID) {
        stopMIDI();
        OSStatus status = MIDIClientCreate(
            CFSTR("Yamaha CS1x Standalone"), nullptr, nullptr, &client_);
        if (status != noErr) return status;
        status = MIDIInputPortCreate(
            client_, CFSTR("MIDI Input"), midiRead, nullptr, &input_);
        if (status != noErr) {
            stopMIDI();
            return status;
        }

        const auto sources = enumerateMidiInputs();
        if (requestedUniqueID == 0 && !sources.empty())
            requestedUniqueID = sources.front().uniqueID;
        selectedMidiUniqueID_ = requestedUniqueID;
        std::size_t connectedSources = 0;

        for (const auto& sourceInfo : sources) {
            if (requestedUniqueID != -1 &&
                sourceInfo.uniqueID != requestedUniqueID)
                continue;
            auto source = std::make_unique<MidiSourceContext>();
            source->engine = &engine_;
            auto* sourceContext = source.get();
            sourceContexts_.push_back(std::move(source));
            const OSStatus connectStatus = MIDIPortConnectSource(
                input_, sourceInfo.endpoint, sourceContext);
            if (connectStatus != noErr) {
                sourceContexts_.pop_back();
                NSLog(@"CS1x Standalone: could not connect MIDI source %@ (%d)",
                      [NSString stringWithUTF8String:sourceInfo.name.c_str()],
                      static_cast<int>(connectStatus));
            } else {
                ++connectedSources;
            }
        }
        if (connectedSources == 0 &&
            (requestedUniqueID > 0 || !sources.empty())) {
            // A positive unique ID is an explicit saved/selected endpoint.
            // Do not report success when that endpoint is no longer present.
            stopMIDI();
            selectedMidiUniqueID_ = requestedUniqueID;
            return kAudio_ParamError;
        }
        return noErr;
    }

    void stopMIDI() {
        if (input_) MIDIPortDispose(input_);
        input_ = 0;
        sourceContexts_.clear();
        if (client_) MIDIClientDispose(client_);
        client_ = 0;
    }

    void stop() {
        stopAudio();
        stopMIDI();
    }

    const std::string& audioDeviceUID() const noexcept {
        return audioDeviceUID_;
    }
    UInt32 bufferFrames() const noexcept { return bufferFrames_; }
    Float64 nominalSampleRate() const noexcept { return nominalSampleRate_; }
    SInt32 selectedMidiUniqueID() const noexcept {
        return selectedMidiUniqueID_;
    }

private:
    StandaloneEngine& engine_;
    AudioUnit unit_{};
    MIDIClientRef client_{};
    MIDIPortRef input_{};
    std::vector<std::unique_ptr<MidiSourceContext>> sourceContexts_;
    std::string audioDeviceUID_;
    UInt32 bufferFrames_{};
    Float64 nominalSampleRate_{};
    SInt32 selectedMidiUniqueID_{};
    bool initialized_{}, started_{};
};
}

@interface CS1xStandaloneAppDelegate : NSObject <NSApplicationDelegate,WKScriptMessageHandler>
@end
@implementation CS1xStandaloneAppDelegate {
    std::unique_ptr<StandaloneEngine> _engine;
    std::unique_ptr<StandaloneAudioHost> _audio;
    NSWindow *_window;
    WKWebView *_webView;
    std::string _selectedAudioDeviceUID;
    UInt32 _selectedAudioBufferFrames;
    SInt32 _selectedMidiInputUniqueID;
}
- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    (void)notification;
    _engine=std::make_unique<StandaloneEngine>();
    _audio=std::make_unique<StandaloneAudioHost>(*_engine);
    NSUserDefaults *defaults = [NSUserDefaults standardUserDefaults];
    NSString *savedAudioUID = [defaults stringForKey:@"CS1xStandaloneAudioDeviceUID"];
    _selectedAudioDeviceUID = savedAudioUID.UTF8String
        ? std::string(savedAudioUID.UTF8String) : std::string{};
    _selectedAudioBufferFrames =
        static_cast<UInt32>([defaults integerForKey:@"CS1xStandaloneAudioBufferFrames"]);
    _selectedMidiInputUniqueID =
        static_cast<SInt32>([defaults integerForKey:@"CS1xStandaloneMIDIInputID"]);

    OSStatus audioStatus = _audio->startAudio(
        _selectedAudioDeviceUID, _selectedAudioBufferFrames);
    if (audioStatus != noErr &&
        (!_selectedAudioDeviceUID.empty() || _selectedAudioBufferFrames != 0)) {
        // A saved interface may have been unplugged since the previous launch.
        // Fall back to the current system output and forget the stale choice.
        audioStatus = _audio->startAudio({}, 0);
        _selectedAudioDeviceUID = _audio->audioDeviceUID();
        _selectedAudioBufferFrames = _audio->bufferFrames();
        [defaults removeObjectForKey:@"CS1xStandaloneAudioDeviceUID"];
        [defaults removeObjectForKey:@"CS1xStandaloneAudioBufferFrames"];
    }
    const OSStatus midiStatus = _audio->startMIDI(_selectedMidiInputUniqueID);
    if (midiStatus != noErr) {
        // A previously selected MIDI endpoint may have been disconnected.
        (void)_audio->startMIDI(0);
        _selectedMidiInputUniqueID = _audio->selectedMidiUniqueID();
        [defaults setInteger:_selectedMidiInputUniqueID
                      forKey:@"CS1xStandaloneMIDIInputID"];
    }
    _selectedAudioDeviceUID = _audio->audioDeviceUID();
    _selectedAudioBufferFrames = _audio->bufferFrames();
    _selectedMidiInputUniqueID = _audio->selectedMidiUniqueID();
    if (!_selectedAudioDeviceUID.empty()) {
        NSString *activeUID = [NSString stringWithUTF8String:
            _selectedAudioDeviceUID.c_str()];
        if (activeUID != nil)
            [defaults setObject:activeUID forKey:@"CS1xStandaloneAudioDeviceUID"];
    }
    [defaults setInteger:_selectedAudioBufferFrames
                  forKey:@"CS1xStandaloneAudioBufferFrames"];
    [defaults setInteger:_selectedMidiInputUniqueID
                  forKey:@"CS1xStandaloneMIDIInputID"];
    // Match the approved 1080:380 skin stage plus the 84 px editor toolbars.
    // The 1440 px window therefore uses a 507 px panel stage (591 px total).
    const NSRect frame=NSMakeRect(0,0,1440,591);
    _window=[[NSWindow alloc]initWithContentRect:frame styleMask:(NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable|NSWindowStyleMaskResizable) backing:NSBackingStoreBuffered defer:NO];
    [_window setMinSize:NSMakeSize(1024,445)];[_window center];
    [self updateRuntimeWindowTitle];

    NSMenu *mainMenu = [[NSMenu alloc] initWithTitle:@"Main Menu"];
    NSMenuItem *fileMenuItem = [[NSMenuItem alloc] initWithTitle:@"File"
        action:nil keyEquivalent:@""];
    NSMenu *fileMenu = [[NSMenu alloc] initWithTitle:@"File"];
    NSMenuItem *loadBundleItem = [[NSMenuItem alloc]
        initWithTitle:@"Load Verified Runtime Bundle…"
        action:@selector(loadRuntimeBundle:) keyEquivalent:@"o"];
    [loadBundleItem setKeyEquivalentModifierMask:
        (NSEventModifierFlagCommand | NSEventModifierFlagShift)];
    [loadBundleItem setTarget:self];
    [fileMenu addItem:loadBundleItem];
    NSMenuItem *loadReferenceItem = [[NSMenuItem alloc]
        initWithTitle:@"Load Experimental Reference Runtime Bundle…"
        action:@selector(loadReferenceRuntimeBundle:) keyEquivalent:@"r"];
    [loadReferenceItem setKeyEquivalentModifierMask:
        (NSEventModifierFlagCommand | NSEventModifierFlagOption)];
    [loadReferenceItem setTarget:self];
    [fileMenu addItem:loadReferenceItem];
    [fileMenu addItem:[NSMenuItem separatorItem]];
    NSMenuItem *quitItem = [[NSMenuItem alloc] initWithTitle:@"Quit Yamaha CS1x"
        action:@selector(terminate:) keyEquivalent:@"q"];
    [fileMenu addItem:quitItem];
    [fileMenuItem setSubmenu:fileMenu];
    [mainMenu addItem:fileMenuItem];
    [NSApp setMainMenu:mainMenu];
    WKWebViewConfiguration *configuration=[[WKWebViewConfiguration alloc]init];configuration.websiteDataStore=[WKWebsiteDataStore nonPersistentDataStore];WKUserContentController *controller=[[WKUserContentController alloc]init];
    [controller addScriptMessageHandler:self name:@"cs1x"];configuration.userContentController=controller;
    _webView=[[WKWebView alloc]initWithFrame:frame configuration:configuration];_webView.autoresizingMask=NSViewWidthSizable|NSViewHeightSizable;
    _webView.wantsLayer=YES;_webView.layer.backgroundColor=[NSColor colorWithRed:.73 green:.61 blue:.46 alpha:1].CGColor;[_window setContentView:_webView];
    NSBundle *bundle=[NSBundle mainBundle];NSURL *html=[bundle URLForResource:@"cs1x-plugin-editor" withExtension:@"html"];
    if(html)[_webView loadFileURL:html allowingReadAccessToURL:[bundle resourceURL]];
    if(audioStatus!=noErr){NSAlert *alert=[[NSAlert alloc]init];alert.messageText=@"Audio output could not be started";alert.informativeText=[NSString stringWithFormat:@"CoreAudio error: %d",(int)audioStatus];alert.alertStyle=NSAlertStyleWarning;[alert beginSheetModalForWindow:_window completionHandler:nil];}
    else if(midiStatus!=noErr)NSLog(@"CS1x Standalone MIDI setup returned %d",(int)midiStatus);
    [_window makeKeyAndOrderFront:nil];[NSApp activateIgnoringOtherApps:YES];
}
- (void)sendPerformanceCatalog {
    if (_webView == nil || _engine == nullptr) return;

    NSMutableArray *banks = [NSMutableArray array];
    const auto bankCount = _engine->performanceBankCount();
    for (std::size_t bank = 0; bank < bankCount; ++bank) {
        NSMutableArray *slots = [NSMutableArray array];
        const auto availableCount = _engine->performancePresetCount(bank);
        for (std::size_t slot = 0; slot < 128; ++slot) {
            if (!_engine->isPerformanceSlotPresent(bank, slot))
                continue;
            const bool available =
                _engine->isPerformanceSlotAvailable(bank, slot);
            const auto name = _engine->performancePresetName(bank, slot);
            NSString *displayName = [NSString stringWithUTF8String:name.c_str()];
            if (displayName == nil) displayName = [NSString stringWithFormat:@"Performance %03lu",
                                                    static_cast<unsigned long>(slot + 1)];
            NSString *menuName = displayName;
            [slots addObject:@{
                @"slot": @(slot),
                @"name": menuName,
                @"available": @YES,
                @"playable": @(available)
            }];
        }

        const auto name = _engine->performanceBankName(bank);
        NSString *displayName = [NSString stringWithUTF8String:name.c_str()];
        if (displayName == nil) displayName = [NSString stringWithFormat:@"Bank %lu",
                                                static_cast<unsigned long>(bank + 1)];
        [banks addObject:@{
            @"index": @(bank),
            @"name": displayName,
            @"slots": slots,
            @"availableCount": @(availableCount)
        }];
    }

    const auto currentBank = _engine->currentPerformanceBankIndex();
    const auto currentSlot = _engine->currentPerformanceSlot();
    NSDictionary *catalog = @{
        @"runtimeReady": @(_engine->runtimeReady()),
        @"banks": banks,
        @"currentBank": @(currentBank < 0 ? 0 : currentBank),
        @"currentSlot": @(currentSlot < 0 ? 0 : currentSlot),
        @"dspPreview": @(static_cast<std::uint8_t>(_engine->dspPreviewPreset())),
        @"dspPreviewWetPercent": @(_engine->dspPreviewWetPercent())
    };
    NSError *jsonError = nil;
    NSData *jsonData = [NSJSONSerialization dataWithJSONObject:catalog
                                                       options:0
                                                         error:&jsonError];
    if (jsonData == nil) {
        NSLog(@"CS1x Standalone: could not serialize Performance catalog: %@",
              jsonError);
        return;
    }
    NSString *json = [[NSString alloc] initWithData:jsonData
                                           encoding:NSUTF8StringEncoding];
    if (json == nil) return;
    NSString *script = [NSString stringWithFormat:
        @"window.cs1xUpdatePerformanceCatalog(%@);", json];
    [_webView evaluateJavaScript:script completionHandler:nil];
}

- (void)sendPerformanceStatus {
    if (_webView == nil || _engine == nullptr) return;
    const auto bank = _engine->currentPerformanceBankIndex();
    const auto slot = _engine->currentPerformanceSlot();
    NSString *script = [NSString stringWithFormat:
        @"window.cs1xPerformanceStatus(%ld,%ld,%@);",
        static_cast<long>(bank), static_cast<long>(slot),
        _engine->performanceSelectionPending() ? @"true" : @"false"];
    [_webView evaluateJavaScript:script completionHandler:nil];
}

- (void)sendPanelParameterState {
    if (_webView == nil || _engine == nullptr) return;
    const auto values = _engine->parameterSnapshot();
    const auto edit = _engine->panelEditSnapshot();
    NSMutableDictionary *state = [NSMutableDictionary dictionary];
    NSArray<NSNumber *> *identifiers = @[@0, @1, @2, @4, @5, @6, @7, @8, @10, @11, @12];
    for (NSNumber *number in identifiers) {
        const NSInteger identifier = number.integerValue;
        state[[NSString stringWithFormat:@"%ld", (long)identifier]] =
            @(values[static_cast<std::size_t>(identifier)]);
    }
    state[@"editMode"] = @(edit.mode);
    state[@"editLayer"] = @(edit.selectedLayer);
    state[@"editPart"] = @(edit.selectedPart);
    state[@"editOffset"] = @(edit.parameterOffset);
    state[@"editValue"] = @(edit.parameterValue);
    NSError *error = nil;
    NSData *data = [NSJSONSerialization dataWithJSONObject:state
                                                   options:0 error:&error];
    if (data == nil) return;
    NSString *json = [[NSString alloc] initWithData:data
                                           encoding:NSUTF8StringEncoding];
    if (json == nil) return;
    NSString *script = [NSString stringWithFormat:
        @"window.cs1xSetPanelParameterState(%@);", json];
    [_webView evaluateJavaScript:script completionHandler:nil];
}

- (void)sendKeyboardState {
    if (_webView == nil || _engine == nullptr) return;
    const auto notes = _engine->keyboardStateSnapshot();
    NSMutableArray *activeNotes = [NSMutableArray array];
    for (std::size_t note = 0; note < notes.size(); ++note)
        if (notes[note] != 0)
            [activeNotes addObject:@(note)];
    NSError *error = nil;
    NSData *data = [NSJSONSerialization dataWithJSONObject:activeNotes
                                                   options:0 error:&error];
    if (data == nil) return;
    NSString *json = [[NSString alloc] initWithData:data
                                           encoding:NSUTF8StringEncoding];
    if (json == nil) return;
    NSString *script = [NSString stringWithFormat:
        @"window.cs1xSetMidiKeyState(%@);", json];
    [_webView evaluateJavaScript:script completionHandler:nil];
}

- (void)sendHostSettings {
    if (_webView == nil || _audio == nullptr) return;

    NSMutableArray *audioDevices = [NSMutableArray array];
    for (const auto& device : enumerateAudioOutputDevices()) {
        NSString *uid = [NSString stringWithUTF8String:device.uid.c_str()];
        NSString *name = [NSString stringWithUTF8String:device.name.c_str()];
        if (uid == nil || name == nil) continue;
        [audioDevices addObject:@{
            @"uid": uid,
            @"name": name,
            @"bufferFrames": @(device.bufferFrames),
            @"bufferMinimum": @(device.bufferMinimum),
            @"bufferMaximum": @(device.bufferMaximum),
            @"bufferSettable": @(device.canSetBufferSize),
            @"sampleRate": @(device.nominalSampleRate)
        }];
    }

    NSMutableArray *midiInputs = [NSMutableArray array];
    [midiInputs addObject:@{
        @"uniqueID": @(-1),
        @"name": @"All MIDI Inputs"
    }];
    for (const auto& input : enumerateMidiInputs()) {
        NSString *name = [NSString stringWithUTF8String:input.name.c_str()];
        if (name == nil) continue;
        [midiInputs addObject:@{
            @"uniqueID": @(input.uniqueID),
            @"name": name
        }];
    }

    NSString *selectedUID =
        [NSString stringWithUTF8String:_audio->audioDeviceUID().c_str()];
    if (selectedUID == nil) selectedUID = @"";
    NSDictionary *settings = @{
        @"audioDevices": audioDevices,
        @"selectedAudioUID": selectedUID,
        @"bufferFrames": @(_audio->bufferFrames()),
        @"deviceSampleRate": @(_audio->nominalSampleRate()),
        @"engineSampleRate": @(44100),
        @"midiInputs": midiInputs,
        @"selectedMidiID": @(_audio->selectedMidiUniqueID()),
        @"droppedMidiEvents": @(_engine->droppedMidiEvents()),
        @"rejectedMidiEvents": @(_engine->rejectedMidiEvents()),
        @"stolenReleaseTailVoices": @(_engine->stolenReleaseTailCount())
    };
    NSError *error = nil;
    NSData *data = [NSJSONSerialization dataWithJSONObject:settings
                                                   options:0 error:&error];
    if (data == nil) {
        NSLog(@"CS1x Standalone: could not serialize host settings: %@", error);
        return;
    }
    NSString *json = [[NSString alloc] initWithData:data
                                           encoding:NSUTF8StringEncoding];
    if (json == nil) return;
    NSString *script = [NSString stringWithFormat:
        @"window.cs1xUpdateHostSettings(%@);", json];
    [_webView evaluateJavaScript:script completionHandler:nil];
}

- (void)sendHostSettingsResult:(BOOL)success message:(NSString *)message {
    if (_webView == nil) return;
    NSDictionary *result = @{
        @"success": @(success),
        @"message": message ?: @""
    };
    NSData *data = [NSJSONSerialization dataWithJSONObject:result
                                                   options:0 error:nil];
    if (data == nil) return;
    NSString *json = [[NSString alloc] initWithData:data
                                           encoding:NSUTF8StringEncoding];
    if (json == nil) return;
    NSString *script = [NSString stringWithFormat:
        @"window.cs1xHostSettingsApplied(%@);", json];
    [_webView evaluateJavaScript:script completionHandler:nil];
}

- (void)applyAudioSettings:(NSDictionary *)payload {
    if (_audio == nullptr) return;
    NSString *uidValue = [payload[@"deviceUID"] isKindOfClass:[NSString class]]
        ? payload[@"deviceUID"] : @"";
    const std::string requestedUID = uidValue.UTF8String
        ? std::string(uidValue.UTF8String) : std::string{};
    const UInt32 requestedFrames =
        static_cast<UInt32>([payload[@"bufferFrames"] unsignedIntValue]);

    const std::string previousUID = _audio->audioDeviceUID();
    const UInt32 previousFrames = _audio->bufferFrames();
    const OSStatus status = _audio->startAudio(requestedUID, requestedFrames);
    if (status == noErr) {
        _selectedAudioDeviceUID = _audio->audioDeviceUID();
        _selectedAudioBufferFrames = _audio->bufferFrames();
        NSUserDefaults *defaults = [NSUserDefaults standardUserDefaults];
        NSString *activeUID = [NSString stringWithUTF8String:
            _selectedAudioDeviceUID.c_str()];
        if (activeUID != nil)
            [defaults setObject:activeUID
                         forKey:@"CS1xStandaloneAudioDeviceUID"];
        [defaults setInteger:_selectedAudioBufferFrames
                      forKey:@"CS1xStandaloneAudioBufferFrames"];
        [self sendHostSettingsResult:YES
                             message:@"Audio output and buffer updated"];
    } else {
        (void)_audio->startAudio(previousUID, previousFrames);
        _selectedAudioDeviceUID = _audio->audioDeviceUID();
        _selectedAudioBufferFrames = _audio->bufferFrames();
        NSString *message = [NSString stringWithFormat:
            @"Could not apply audio settings (CoreAudio error %d). Previous device settings were restored.",
            static_cast<int>(status)];
        [self sendHostSettingsResult:NO message:message];
    }
    [self sendHostSettings];
}

- (void)applyMidiInput:(SInt32)uniqueID {
    if (_audio == nullptr) return;
    const SInt32 previousID = _audio->selectedMidiUniqueID();
    _audio->stopMIDI();
    const OSStatus status = _audio->startMIDI(uniqueID);
    if (status == noErr) {
        _selectedMidiInputUniqueID = _audio->selectedMidiUniqueID();
        [[NSUserDefaults standardUserDefaults]
            setInteger:_selectedMidiInputUniqueID
                forKey:@"CS1xStandaloneMIDIInputID"];
        [self sendHostSettingsResult:YES message:@"MIDI input selection updated"];
    } else {
        (void)_audio->startMIDI(previousID);
        _selectedMidiInputUniqueID = _audio->selectedMidiUniqueID();
        NSString *message = [NSString stringWithFormat:
            @"Could not connect the selected MIDI input (CoreMIDI error %d). Previous input was restored.",
            static_cast<int>(status)];
        [self sendHostSettingsResult:NO message:message];
    }
    [self sendHostSettings];
}

- (void)updateRuntimeWindowTitle {
    if (_window == nil || _engine == nullptr) return;
    if (!_engine->runtimeReady()) {
        [_window setTitle:@"Yamaha CS1x — Audition Tone"];
    } else if (_engine->referenceRuntimeMode()) {
        [_window setTitle:@"Yamaha CS1x — Experimental Reference Runtime"];
    } else {
        [_window setTitle:@"Yamaha CS1x — Verified Runtime"];
    }
}

- (void)loadBundleWithHypothesisPolicy:(BOOL)allowHypothesis {
    NSOpenPanel *panel = [NSOpenPanel openPanel];
    [panel setCanChooseFiles:NO];
    [panel setCanChooseDirectories:YES];
    [panel setAllowsMultipleSelection:NO];
    [panel setPrompt:allowHypothesis ? @"Load Experimental Reference" : @"Load Verified Runtime"];
    [panel setMessage:allowHypothesis
        ? @"Choose an experimental RuntimeBundle folder. This mode accepts hypothesis-only cross-model Wave ROM, sample, voice and control maps. It is not an evidence-verified CS1x factory sound set."
        : @"Choose a folder containing runtime.ini and evidence-verified CS1x runtime assets."];

    if ([panel runModal] != NSModalResponseOK || [panel URL] == nil)
        return;

    const char *directoryPath = [[panel URL] fileSystemRepresentation];
    if (directoryPath == nullptr) return;

    // Stop both callback sources before swapping the session. The selected
    // policy is explicit: the ordinary item stays strict; the separate
    // reference item is the only native path that opts into hypotheses.
    if (_audio) _audio->stop();
    std::string loadError;
    const bool loaded = _engine &&
        _engine->loadRuntimeBundle(directoryPath, allowHypothesis == YES, &loadError);

    const OSStatus audioStatus = _audio
        ? _audio->startAudio(_selectedAudioDeviceUID,
                             _selectedAudioBufferFrames)
        : kAudio_ParamError;
    const OSStatus midiStatus = _audio
        ? _audio->startMIDI(_selectedMidiInputUniqueID)
        : kAudio_ParamError;
    _selectedAudioDeviceUID = _audio ? _audio->audioDeviceUID() : std::string{};
    _selectedAudioBufferFrames = _audio ? _audio->bufferFrames() : 0;
    _selectedMidiInputUniqueID = _audio ? _audio->selectedMidiUniqueID() : 0;
    [self updateRuntimeWindowTitle];
    [self sendPerformanceCatalog];
    [self sendPerformanceStatus];
    [self sendHostSettings];

    if (audioStatus != noErr || midiStatus != noErr || !loaded) {
        NSAlert *alert = [[NSAlert alloc] init];
        alert.alertStyle = NSAlertStyleWarning;
        if (!loaded) {
            alert.messageText = allowHypothesis
                ? @"Experimental Reference Bundle was not activated"
                : @"Runtime Bundle was not activated";
            alert.informativeText = [NSString stringWithUTF8String:
                (loadError.empty() ? "The selected folder is not a valid runtime bundle."
                                   : loadError.c_str())];
        } else if (audioStatus != noErr) {
            alert.messageText = @"Audio output could not be restarted";
            alert.informativeText = [NSString stringWithFormat:
                @"CoreAudio error: %d", static_cast<int>(audioStatus)];
        } else {
            alert.messageText = @"MIDI input could not be restarted";
            alert.informativeText = [NSString stringWithFormat:
                @"CoreMIDI error: %d", static_cast<int>(midiStatus)];
        }
        [alert beginSheetModalForWindow:_window completionHandler:nil];
        return;
    }

    NSAlert *alert = [[NSAlert alloc] init];
    if (allowHypothesis) {
        alert.alertStyle = NSAlertStyleWarning;
        alert.messageText = @"Experimental Reference Runtime activated";
        alert.informativeText = @"The selected cross-model/reference Wave ROM, AWM2 sample map and voice zones are active through the shared SWP00 core. Bus placement, root pitch, channel-control bytes, release speeds and effects remain provisional. This is not an evidence-verified CS1x factory sound set.";
    } else {
        alert.messageText = @"CS1x Runtime Bundle activated";
        alert.informativeText = @"The evidence-verified ROM, SWP00 wave-bus map, AWM2 sample map and voice zones are now active.";
    }
    [alert beginSheetModalForWindow:_window completionHandler:nil];
}

- (void)loadRuntimeBundle:(id)sender {
    (void)sender;
    [self loadBundleWithHypothesisPolicy:NO];
}

- (void)loadReferenceRuntimeBundle:(id)sender {
    (void)sender;
    [self loadBundleWithHypothesisPolicy:YES];
}

- (void)userContentController:(WKUserContentController *)userContentController didReceiveScriptMessage:(WKScriptMessage *)message {
    (void)userContentController;if(![message.body isKindOfClass:[NSDictionary class]])return;
    NSDictionary *payload=(NSDictionary *)message.body;NSString *kind=payload[@"kind"];
    if ([kind isEqualToString:@"keyboardStateRequest"]) {
        [self sendKeyboardState];
    } else if ([kind isEqualToString:@"panelStateRequest"]) {
        [self sendPanelParameterState];
    } else if ([kind isEqualToString:@"ready"]) {
        [self sendPerformanceCatalog];
        [self sendPerformanceStatus];
        [self sendHostSettings];
        [self sendPanelParameterState];
    } else if ([kind isEqualToString:@"performanceStatus"]) {
        [self sendPerformanceStatus];
    } else if ([kind isEqualToString:@"refreshHostSettings"]) {
        [self sendHostSettings];
    } else if ([kind isEqualToString:@"audioSettings"]) {
        [self applyAudioSettings:payload];
    } else if ([kind isEqualToString:@"midiInput"]) {
        [self applyMidiInput:static_cast<SInt32>([payload[@"uniqueID"] intValue])];
    } else if ([kind isEqualToString:@"performancePreset"]) {
        const auto bank = [payload[@"bank"] unsignedIntegerValue];
        const auto slot = [payload[@"slot"] unsignedIntegerValue];
        const BOOL accepted = _engine &&
            _engine->selectPerformancePreset(bank, slot);
        NSString *script = [NSString stringWithFormat:
            @"window.cs1xPresetSelectionResult(%lu,%lu,%@);",
            static_cast<unsigned long>(bank),
            static_cast<unsigned long>(slot),
            accepted ? @"true" : @"false"];
        [_webView evaluateJavaScript:script completionHandler:nil];
    } else if([kind isEqualToString:@"parameter"]) {
        _engine->setParameter([payload[@"id"] unsignedIntValue],
                              [payload[@"value"] floatValue]);
    } else if ([kind isEqualToString:@"panelEdit"]) {
        NSString *control = payload[@"control"];
        if ([control isKindOfClass:[NSString class]])
            (void)_engine->enqueuePanelEditControl(
                control.UTF8String,
                static_cast<std::uint8_t>([payload[@"value"] unsignedIntValue]));
    } else if([kind isEqualToString:@"midi"]) {
        _engine->enqueueMIDI((UInt8)[payload[@"status"] unsignedIntValue],
                             (UInt8)[payload[@"note"] unsignedIntValue],
                             (UInt8)[payload[@"velocity"] unsignedIntValue]);
    }
}
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender {(void)sender;return YES;}
@end
int main(int argc,const char *argv[]){(void)argc;(void)argv;@autoreleasepool{NSApplication *app=[NSApplication sharedApplication];[app setActivationPolicy:NSApplicationActivationPolicyRegular];CS1xStandaloneAppDelegate *delegate=[[CS1xStandaloneAppDelegate alloc]init];[app setDelegate:delegate];[app run];}return 0;}