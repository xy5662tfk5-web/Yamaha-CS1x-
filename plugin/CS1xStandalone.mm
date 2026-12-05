#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>
#import <AudioToolbox/AudioToolbox.h>
#import <CoreMIDI/CoreMIDI.h>

#include "cs1x/cs1x_runtime_session.hpp"
#include "cs1x/midi1_byte_stream_parser.hpp"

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

class StandaloneEngine {
public:
    StandaloneEngine() {
        const float defaults[9] = {96,12,48,0,64,0,64,64,0};
        for (std::size_t i=0;i<9;++i) parameters_[i].store(defaults[i]);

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
        runtime_ = std::move(candidate);
        referenceRuntimeMode_ = allowHypothesis;
        return true;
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

    bool selectPerformancePreset(std::size_t bank,
                                 std::size_t slot) noexcept {
        return runtimeReady() &&
               runtime_->requestPerformancePreset(bank, slot);
    }

    void setParameter(UInt32 id,float value) noexcept {
        const auto clamped = std::clamp(value, 0.0f, 127.0f);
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
            default: break; // Assign parameter selector is not mapped to a DSP register yet.
            }
        }
        if(id<parameters_.size())parameters_[id].store(clamped,std::memory_order_relaxed);
    }
    void enqueueMIDI(UInt8 status,UInt8 d1,UInt8 d2) noexcept {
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
            (void)runtime_->enqueueMidi(status, d1, d2);
            return;
        }
        while(queueProducerLock_.test_and_set(std::memory_order_acquire)) {}
        const auto write=writeIndex_.load(std::memory_order_relaxed),next=(write+1)%kQueueSize;
        if(next==readIndex_.load(std::memory_order_acquire)) { queueProducerLock_.clear(std::memory_order_release); return; }
        queue_[write]={status,d1,d2};writeIndex_.store(next,std::memory_order_release);
        queueProducerLock_.clear(std::memory_order_release);
    }
    OSStatus render(AudioBufferList* output,UInt32 frames) noexcept {
        if(!output||output->mNumberBuffers==0||!output->mBuffers[0].mData)return kAudio_ParamError;
        auto* samples=static_cast<float*>(output->mBuffers[0].mData);
        if (runtime_ && runtime_->ready()) {
            const auto result = runtime_->renderInterleaved(samples, frames);
            return result.status == cs1x::Swp00MidiBlockStatus::Rendered
                ? noErr : kAudio_ParamError;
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
    std::unique_ptr<cs1x::Cs1xRuntimeSession> runtime_;
    bool referenceRuntimeMode_{};
    std::array<std::atomic<float>,9> parameters_{};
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
    OSStatus start(){
        AudioComponentDescription desc{};desc.componentType=kAudioUnitType_Output;desc.componentSubType=kAudioUnitSubType_DefaultOutput;desc.componentManufacturer=kAudioUnitManufacturer_Apple;
        AudioComponent component=AudioComponentFindNext(nullptr,&desc);if(!component)return kAudio_ParamError;
        OSStatus status=AudioComponentInstanceNew(component,&unit_);if(status!=noErr)return status;
        AudioStreamBasicDescription fmt{};fmt.mSampleRate=44100;fmt.mFormatID=kAudioFormatLinearPCM;fmt.mFormatFlags=kAudioFormatFlagsNativeFloatPacked;
        fmt.mBytesPerPacket=sizeof(float)*2;fmt.mFramesPerPacket=1;fmt.mBytesPerFrame=sizeof(float)*2;fmt.mChannelsPerFrame=2;fmt.mBitsPerChannel=32;
        status=AudioUnitSetProperty(unit_,kAudioUnitProperty_StreamFormat,kAudioUnitScope_Input,0,&fmt,sizeof(fmt));if(status!=noErr){stop();return status;}
        AURenderCallbackStruct callback{};callback.inputProc=outputRender;callback.inputProcRefCon=&engine_;
        status=AudioUnitSetProperty(unit_,kAudioUnitProperty_SetRenderCallback,kAudioUnitScope_Input,0,&callback,sizeof(callback));if(status!=noErr){stop();return status;}
        status=AudioUnitInitialize(unit_);if(status!=noErr){stop();return status;}initialized_=true;
        status=AudioOutputUnitStart(unit_);if(status!=noErr){stop();return status;}started_=true;return noErr;
    }
    OSStatus startMIDI(){
        OSStatus status=MIDIClientCreate(CFSTR("Yamaha CS1x Standalone"),nullptr,nullptr,&client_);if(status!=noErr)return status;
        status=MIDIInputPortCreate(client_, CFSTR("MIDI Input"), midiRead, nullptr, &input_);
        if (status != noErr) return status;
        for (ItemCount i = 0; i < MIDIGetNumberOfSources(); ++i) {
            auto source = std::make_unique<MidiSourceContext>();
            source->engine = &engine_;
            auto* sourceContext = source.get();
            sourceContexts_.push_back(std::move(source));
            const OSStatus connectStatus =
                MIDIPortConnectSource(input_, MIDIGetSource(i), sourceContext);
            if (connectStatus != noErr) {
                sourceContexts_.pop_back();
                NSLog(@"CS1x Standalone: could not connect MIDI source %lu (%d)",
                      static_cast<unsigned long>(i), static_cast<int>(connectStatus));
            }
        }
        return noErr;
    }
    void stop(){
        if(started_)AudioOutputUnitStop(unit_);if(initialized_)AudioUnitUninitialize(unit_);
        if(unit_)AudioComponentInstanceDispose(unit_);unit_=nullptr;started_=initialized_=false;
        if (input_) MIDIPortDispose(input_);
        input_ = 0;
        sourceContexts_.clear();
        if (client_) MIDIClientDispose(client_);
        client_ = 0;
    }
private:
    StandaloneEngine& engine_;
    AudioUnit unit_{};
    MIDIClientRef client_{};
    MIDIPortRef input_{};
    std::vector<std::unique_ptr<MidiSourceContext>> sourceContexts_;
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
}
- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    (void)notification;_engine=std::make_unique<StandaloneEngine>();_audio=std::make_unique<StandaloneAudioHost>(*_engine);
    const OSStatus audioStatus=_audio->start();const OSStatus midiStatus=_audio->startMIDI();
    // Keep the original 2048:710 panel aspect ratio below the 48 px preset toolbar.
    const NSRect frame=NSMakeRect(0,0,1440,547);
    _window=[[NSWindow alloc]initWithContentRect:frame styleMask:(NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable|NSWindowStyleMaskResizable) backing:NSBackingStoreBuffered defer:NO];
    [_window setMinSize:NSMakeSize(1024,403)];[_window center];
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
        initWithTitle:@"Load MU50 Wave ROM1 Reference Bundle…"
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
    WKWebViewConfiguration *configuration=[[WKWebViewConfiguration alloc]init];WKUserContentController *controller=[[WKUserContentController alloc]init];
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
        if (_engine->performancePresetCount(bank) == 0) continue;
        NSMutableArray *slots = [NSMutableArray array];
        for (std::size_t slot = 0; slot < 128; ++slot) {
            if (!_engine->isPerformanceSlotAvailable(bank, slot)) continue;
            const auto name = _engine->performancePresetName(bank, slot);
            NSString *displayName = [NSString stringWithUTF8String:name.c_str()];
            if (displayName == nil) displayName = [NSString stringWithFormat:@"Performance %03lu",
                                                    static_cast<unsigned long>(slot + 1)];
            [slots addObject:@{@"slot": @(slot), @"name": displayName}];
        }

        const auto name = _engine->performanceBankName(bank);
        NSString *displayName = [NSString stringWithUTF8String:name.c_str()];
        if (displayName == nil) displayName = [NSString stringWithFormat:@"Bank %lu",
                                                static_cast<unsigned long>(bank + 1)];
        [banks addObject:@{@"index": @(bank), @"name": displayName, @"slots": slots}];
    }

    const auto currentBank = _engine->currentPerformanceBankIndex();
    const auto currentSlot = _engine->currentPerformanceSlot();
    NSDictionary *catalog = @{
        @"runtimeReady": @(_engine->runtimeReady()),
        @"banks": banks,
        @"currentBank": @(currentBank < 0 ? 0 : currentBank),
        @"currentSlot": @(currentSlot < 0 ? 0 : currentSlot)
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

- (void)updateRuntimeWindowTitle {
    if (_window == nil || _engine == nullptr) return;
    if (!_engine->runtimeReady()) {
        [_window setTitle:@"Yamaha CS1x — Audition Tone"];
    } else if (_engine->referenceRuntimeMode()) {
        [_window setTitle:@"Yamaha CS1x — MU50 Wave1 Reference (Experimental)"];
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
        ? @"Choose the MU50 Wave ROM1 reference folder. It uses real Wave1 sample bytes but a hypothesis-only bus map and provisional SWP00 voice controls; it is NOT an authentic CS1x preset."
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

    const OSStatus audioStatus = _audio ? _audio->start() : kAudio_ParamError;
    const OSStatus midiStatus = _audio ? _audio->startMIDI() : kAudio_ParamError;
    [self updateRuntimeWindowTitle];
    [self sendPerformanceCatalog];

    if (audioStatus != noErr || midiStatus != noErr || !loaded) {
        NSAlert *alert = [[NSAlert alloc] init];
        alert.alertStyle = NSAlertStyleWarning;
        if (!loaded) {
            alert.messageText = allowHypothesis
                ? @"Reference Bundle was not activated"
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
        alert.messageText = @"MU50 Wave ROM1 Reference activated";
        alert.informativeText = @"MIDI channel 1 now plays MU50 XG Bank 0 Program 1 (Grand Piano) through the SWP00 core using the real 4 MiB Wave ROM1 sample data. This is experimental: IC21 is only an unused all-FF placeholder, the CS1x bus decode is assumed, and the 16 SWP00 control bytes are provisional. It is not a complete original CS1x preset.";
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
    if ([kind isEqualToString:@"ready"]) {
        [self sendPerformanceCatalog];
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
    } else if([kind isEqualToString:@"midi"]) {
        _engine->enqueueMIDI((UInt8)[payload[@"status"] unsignedIntValue],
                             (UInt8)[payload[@"note"] unsignedIntValue],
                             (UInt8)[payload[@"velocity"] unsignedIntValue]);
    }
}
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender {(void)sender;return YES;}
@end
int main(int argc,const char *argv[]){(void)argc;(void)argv;@autoreleasepool{NSApplication *app=[NSApplication sharedApplication];[app setActivationPolicy:NSApplicationActivationPolicyRegular];CS1xStandaloneAppDelegate *delegate=[[CS1xStandaloneAppDelegate alloc]init];[app setDelegate:delegate];[app run];}return 0;}