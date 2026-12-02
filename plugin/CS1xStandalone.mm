#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>
#import <AudioToolbox/AudioToolbox.h>
#import <CoreMIDI/CoreMIDI.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>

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
    }
    void setParameter(UInt32 id,float value) noexcept {
        if(id<parameters_.size())parameters_[id].store(std::clamp(value,0.0f,127.0f),std::memory_order_relaxed);
    }
    void enqueueMIDI(UInt8 status,UInt8 d1,UInt8 d2) noexcept {
        while(queueProducerLock_.test_and_set(std::memory_order_acquire)) {}
        const auto write=writeIndex_.load(std::memory_order_relaxed),next=(write+1)%kQueueSize;
        if(next==readIndex_.load(std::memory_order_acquire)) { queueProducerLock_.clear(std::memory_order_release); return; }
        queue_[write]={status,d1,d2};writeIndex_.store(next,std::memory_order_release);
        queueProducerLock_.clear(std::memory_order_release);
    }
    OSStatus render(AudioBufferList* output,UInt32 frames) noexcept {
        if(!output||output->mNumberBuffers==0||!output->mBuffers[0].mData)return kAudio_ParamError;
        auto* samples=static_cast<float*>(output->mBuffers[0].mData);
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
static void midiRead(const MIDIPacketList* packets,void* context,void*){
    auto* engine=static_cast<StandaloneEngine*>(context);if(!engine||!packets)return;
    const MIDIPacket* packet=&packets->packet[0];
    for(UInt32 i=0;i<packets->numPackets;++i){
        for(UInt16 offset=0;offset+2<packet->length;++offset){
            const UInt8 status=packet->data[offset];
            if(status>=0x80&&status<0xF0){engine->enqueueMIDI(status,packet->data[offset+1],packet->data[offset+2]);offset=static_cast<UInt16>(offset+2);}
        }
        packet=MIDIPacketNext(packet);
    }
}
class StandaloneAudioHost {
public:
    explicit StandaloneAudioHost(StandaloneEngine& engine):engine_(engine){}
    ~StandaloneAudioHost(){stop();}
    OSStatus start(){
        AudioComponentDescription desc{};desc.componentType=kAudioUnitType_Output;desc.componentSubType=kAudioUnitSubType_DefaultOutput;desc.componentManufacturer=kAudioUnitManufacturer_Apple;
        AudioComponent component=AudioComponentFindNext(nullptr,&desc);if(!component)return kAudioUnitErr_ComponentNotFound;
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
        status=MIDIInputPortCreate(client_,CFSTR("MIDI Input"),midiRead,&engine_,&input_);if(status!=noErr)return status;
        for(ItemCount i=0;i<MIDIGetNumberOfSources();++i)MIDIPortConnectSource(input_,MIDIGetSource(i),nullptr);
        return noErr;
    }
    void stop(){
        if(started_)AudioOutputUnitStop(unit_);if(initialized_)AudioUnitUninitialize(unit_);
        if(unit_)AudioComponentInstanceDispose(unit_);unit_=nullptr;started_=initialized_=false;
        if(input_)MIDIPortDispose(input_);if(client_)MIDIClientDispose(client_);input_=0;client_=0;
    }
private:
    StandaloneEngine& engine_;AudioUnit unit_{};MIDIClientRef client_{};MIDIPortRef input_{};bool initialized_{},started_{};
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
    const NSRect frame=NSMakeRect(0,0,1440,499);
    _window=[[NSWindow alloc]initWithContentRect:frame styleMask:(NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable|NSWindowStyleMaskResizable) backing:NSBackingStoreBuffered defer:NO];
    [_window setTitle:@"Yamaha CS1x — Standalone"];[_window setMinSize:NSMakeSize(1024,355)];[_window center];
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
- (void)userContentController:(WKUserContentController *)userContentController didReceiveScriptMessage:(WKScriptMessage *)message {
    (void)userContentController;if(![message.body isKindOfClass:[NSDictionary class]])return;
    NSDictionary *payload=(NSDictionary *)message.body;NSString *kind=payload[@"kind"];
    if([kind isEqualToString:@"parameter"])_engine->setParameter([payload[@"id"] unsignedIntValue],[payload[@"value"] floatValue]);
    else if([kind isEqualToString:@"midi"])_engine->enqueueMIDI((UInt8)[payload[@"status"] unsignedIntValue],(UInt8)[payload[@"note"] unsignedIntValue],(UInt8)[payload[@"velocity"] unsignedIntValue]);
}
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender {(void)sender;return YES;}
@end
int main(int argc,const char *argv[]){(void)argc;(void)argv;@autoreleasepool{NSApplication *app=[NSApplication sharedApplication];[app setActivationPolicy:NSApplicationActivationPolicyRegular];CS1xStandaloneAppDelegate *delegate=[[CS1xStandaloneAppDelegate alloc]init];[app setDelegate:delegate];[app run];}return 0;}