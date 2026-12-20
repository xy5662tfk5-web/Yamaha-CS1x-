#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioToolbox/MusicDevice.h>
#import <AudioUnit/AUCocoaUIView.h>
#include "cs1x/midi_keyboard_state.hpp"
#include "cs1x/panel_binding.hpp"

#include <cmath>
#include <map>
#include <string>

@interface CS1xAUMessageHandler : NSObject <WKScriptMessageHandler>
@property(nonatomic, assign) AudioUnit audioUnit;
@property(nonatomic, assign) WKWebView *webView;
@property(nonatomic, assign) SInt32 selectedBank;
@property(nonatomic, assign) SInt32 selectedSlot;
@end

@implementation CS1xAUMessageHandler

- (CFArrayRef)copyFactoryPresets {
    if (self.audioUnit == nullptr) return nullptr;

    CFArrayRef presets = nullptr;
    UInt32 size = sizeof(presets);
    const OSStatus status = AudioUnitGetProperty(
        self.audioUnit, kAudioUnitProperty_FactoryPresets,
        kAudioUnitScope_Global, 0, &presets, &size);
    if (status != noErr || presets == nullptr) {
        NSLog(@"CS1x AU: FactoryPresets query failed (%d)",
              static_cast<int>(status));
        return nullptr;
    }
    return presets;
}

- (void)evaluateJavaScript:(NSString *)script {
    if (self.webView == nil || script == nil) return;
    [self.webView evaluateJavaScript:script completionHandler:nil];
}

- (void)sendKeyboardState {
    if (self.audioUnit == nullptr || self.webView == nil) return;
    cs1x::AudioUnitKeyboardStateSnapshot snapshot{};
    UInt32 size = sizeof(snapshot);
    const OSStatus status = AudioUnitGetProperty(
        self.audioUnit,
        static_cast<AudioUnitPropertyID>(
            cs1x::kAudioUnitKeyboardStateProperty),
        kAudioUnitScope_Global, 0, &snapshot, &size);
    if (status != noErr || size != sizeof(snapshot)) return;

    NSMutableArray *activeNotes = [NSMutableArray array];
    for (std::uint32_t note = 0; note < 128; ++note) {
        const bool active =
            (snapshot.noteBits[note / 64U] &
             (std::uint64_t{1} << (note % 64U))) != 0;
        if (active) [activeNotes addObject:@(note)];
    }
    NSError *error = nil;
    NSData *data = [NSJSONSerialization dataWithJSONObject:activeNotes
                                                   options:0 error:&error];
    if (data == nil) return;
    NSString *json = [[NSString alloc] initWithData:data
                                           encoding:NSUTF8StringEncoding];
    if (json == nil) return;
    NSString *script = [NSString stringWithFormat:
        @"window.cs1xSetMidiKeyState(%@);", json];
    [self evaluateJavaScript:script];
}

- (void)sendPanelParameterState {
    if (self.audioUnit == nullptr || self.webView == nil) return;
    static const AudioUnitParameterID identifiers[] = {0, 1, 2, 4, 5, 6, 7, 8, 10, 11, 12};
    NSMutableDictionary *state = [NSMutableDictionary dictionary];
    for (const auto identifier : identifiers) {
        AudioUnitParameterValue value = 0.0f;
        const OSStatus status = AudioUnitGetParameter(
            self.audioUnit, identifier, kAudioUnitScope_Global, 0, &value);
        if (status == noErr)
            state[[NSString stringWithFormat:@"%u", identifier]] = @(value);
    }
    cs1x::Cs1xPanelEditSnapshot edit{};
    UInt32 editSize = sizeof(edit);
    if (AudioUnitGetProperty(self.audioUnit,
            static_cast<AudioUnitPropertyID>(
                cs1x::kAudioUnitPanelEditStateProperty),
            kAudioUnitScope_Global, 0, &edit, &editSize) == noErr &&
        editSize == sizeof(edit)) {
        state[@"editMode"] = @(edit.mode);
        state[@"editLayer"] = @(edit.selectedLayer);
        state[@"editPart"] = @(edit.selectedPart);
        state[@"editOffset"] = @(edit.parameterOffset);
        state[@"editValue"] = @(edit.parameterValue);
    }
    NSError *error = nil;
    NSData *data = [NSJSONSerialization dataWithJSONObject:state
                                                   options:0 error:&error];
    if (data == nil) return;
    NSString *json = [[NSString alloc] initWithData:data
                                           encoding:NSUTF8StringEncoding];
    if (json == nil) return;
    NSString *script = [NSString stringWithFormat:
        @"window.cs1xSetPanelParameterState(%@);", json];
    [self evaluateJavaScript:script];
}

- (void)sendPerformanceStatus {
    NSString *script = [NSString stringWithFormat:
        @"window.cs1xPerformanceStatus(%d,%d,false);",
        static_cast<int>(self.selectedBank),
        static_cast<int>(self.selectedSlot)];
    [self evaluateJavaScript:script];
}

- (void)sendPerformanceCatalog {
    CFArrayRef presets = [self copyFactoryPresets];
    NSMutableDictionary *slotsByBank = [NSMutableDictionary dictionary];
    NSMutableDictionary *bankNames = [NSMutableDictionary dictionary];
    SInt32 firstPresetNumber = -1;
    NSMutableDictionary<NSNumber *, NSNumber *> *playableCounts =
        [NSMutableDictionary dictionary];
    BOOL experimentalReference = NO;

    if (presets != nullptr) {
        const CFIndex count = CFArrayGetCount(presets);
        for (CFIndex index = 0; index < count; ++index) {
            // CS1xAudioUnit::GetPresets publishes pointers to stable AUPreset
            // entries owned by this AU instance. The backing vector and its
            // CFStrings remain alive for the lifetime of the AU.
            const auto *preset = static_cast<const AUPreset *>(
                CFArrayGetValueAtIndex(presets, index));
            if (preset == nullptr || preset->presetNumber < 0) continue;

            const SInt32 bankIndex = preset->presetNumber / 128;
            const SInt32 slotIndex = preset->presetNumber % 128;
            if (bankIndex < 0 || bankIndex > 255 ||
                slotIndex < 0 || slotIndex > 127)
                continue;

            char nameBuffer[512] = {};
            if (preset->presetName != nullptr)
                (void)CFStringGetCString(
                    preset->presetName, nameBuffer, sizeof(nameBuffer),
                    kCFStringEncodingUTF8);
            NSString *fullName = nameBuffer[0] != '\\0'
                ? [NSString stringWithUTF8String:nameBuffer]
                : [NSString stringWithFormat:@"Performance %03d",
                   static_cast<int>(slotIndex + 1)];
            if (fullName == nil)
                fullName = [NSString stringWithFormat:@"Performance %03d",
                            static_cast<int>(slotIndex + 1)];

            const NSRange separator = [fullName rangeOfString:@" / "];
            NSString *bankName = separator.location != NSNotFound
                ? [fullName substringToIndex:separator.location]
                : [NSString stringWithFormat:@"Bank %d",
                   static_cast<int>(bankIndex + 1)];
            if ([bankName containsString:@"[HYPOTHESIS / CROSS-MODEL]"])
                experimentalReference = YES;
            bankName = [bankName stringByReplacingOccurrencesOfString:
                @" [HYPOTHESIS / CROSS-MODEL]" withString:@""];
            const BOOL playable =
                [fullName rangeOfString:@" [AWM2 MAP MISSING]"].location == NSNotFound;
            NSString *cleanName = [fullName stringByReplacingOccurrencesOfString:
                @" [AWM2 MAP MISSING]" withString:@""];
            NSString *presetName = separator.location != NSNotFound
                ? [cleanName substringFromIndex:
                    NSMaxRange([cleanName rangeOfString:@" / "])]
                : cleanName;

            NSNumber *bankKey = @(bankIndex);
            NSMutableArray *slots = slotsByBank[bankKey];
            if (slots == nil) {
                slots = [NSMutableArray array];
                slotsByBank[bankKey] = slots;
                bankNames[bankKey] = bankName;
            }
            [slots addObject:@{
                @"slot": @(slotIndex),
                @"name": presetName,
                @"available": @YES,
                @"playable": @(playable)
            }];
            if (playable) {
                NSNumber *oldCount = playableCounts[bankKey] ?: @0;
                playableCounts[bankKey] = @(oldCount.intValue + 1);
            }

            if (firstPresetNumber < 0)
                firstPresetNumber = preset->presetNumber;
        }
        CFRelease(presets);
    }

    NSMutableArray *banks = [NSMutableArray array];
    NSArray<NSNumber *> *sortedBankKeys =
        [[slotsByBank allKeys] sortedArrayUsingSelector:@selector(compare:)];
    for (NSNumber *bankKey in sortedBankKeys) {
        NSArray *slots = slotsByBank[bankKey];
        [banks addObject:@{
            @"index": bankKey,
            @"name": bankNames[bankKey] ?: @"Performance Bank",
            @"slots": slots ?: @[],
            @"availableCount": (playableCounts[bankKey] ?: @0)
        }];
    }

    // Prefer the AU's persisted CurrentPreset when Logic has restored one;
    // otherwise the first factory preset is the AU's initialization default.
    SInt32 selectedPresetNumber = firstPresetNumber;
    AUPreset currentPreset{};
    UInt32 currentSize = sizeof(currentPreset);
    if (self.audioUnit != nullptr &&
        AudioUnitGetProperty(self.audioUnit,
                             kAudioUnitProperty_PresentPreset,
                             kAudioUnitScope_Global, 0,
                             &currentPreset, &currentSize) == noErr &&
        currentPreset.presetNumber >= 0) {
        const NSNumber *currentKey = @(currentPreset.presetNumber);
        for (NSNumber *bankKey in sortedBankKeys) {
            NSArray *slots = slotsByBank[bankKey];
            for (NSDictionary *slot in slots) {
                const SInt32 number =
                    bankKey.intValue * 128 + [slot[@"slot"] intValue];
                if (number == currentKey.intValue) {
                    selectedPresetNumber = number;
                    break;
                }
            }
            if (selectedPresetNumber == currentKey.intValue) break;
        }
    }
    if (currentPreset.presetName != nullptr)
        CFRelease(currentPreset.presetName);

    if (selectedPresetNumber >= 0) {
        self.selectedBank = selectedPresetNumber / 128;
        self.selectedSlot = selectedPresetNumber % 128;
    } else {
        self.selectedBank = -1;
        self.selectedSlot = -1;
    }

    NSDictionary *catalog = @{
        @"runtimeReady": @(banks.count > 0),
        @"audioUnitHost": @YES,
        @"experimentalReference": @(experimentalReference),
        @"banks": banks,
        @"currentBank": @(self.selectedBank < 0 ? 0 : self.selectedBank),
        @"currentSlot": @(self.selectedSlot < 0 ? 0 : self.selectedSlot)
    };
    NSError *error = nil;
    NSData *jsonData = [NSJSONSerialization dataWithJSONObject:catalog
                                                       options:0
                                                         error:&error];
    if (jsonData == nil) {
        NSLog(@"CS1x AU: could not serialize factory preset list: %@", error);
        return;
    }
    NSString *json = [[NSString alloc] initWithData:jsonData
                                           encoding:NSUTF8StringEncoding];
    if (json == nil) return;
    NSString *script = [NSString stringWithFormat:
        @"window.cs1xSetAudioUnitMode(true);window.cs1xUpdatePerformanceCatalog(%@);",
        json];
    [self evaluateJavaScript:script];
}

- (void)selectPerformanceBank:(SInt32)bank slot:(SInt32)slot {
    BOOL accepted = NO;
    if (self.audioUnit != nullptr && bank >= 0 && bank <= 255 &&
        slot >= 0 && slot < 128) {
        const SInt32 requestedNumber = bank * 128 + slot;
        CFArrayRef presets = [self copyFactoryPresets];
        if (presets != nullptr) {
            const CFIndex count = CFArrayGetCount(presets);
            for (CFIndex index = 0; index < count; ++index) {
                const auto *preset = static_cast<const AUPreset *>(
                    CFArrayGetValueAtIndex(presets, index));
                if (preset == nullptr ||
                    preset->presetNumber != requestedNumber)
                    continue;

                // Route the UI selection through the public AU preset
                // property. This invokes CS1xAudioUnit::NewFactoryPresetSet,
                // which validates the slot and queues the bank/Performance
                // change in this AU instance's own RuntimeSession.
                AUPreset requested = *preset;
                const OSStatus status = AudioUnitSetProperty(
                    self.audioUnit, kAudioUnitProperty_PresentPreset,
                    kAudioUnitScope_Global, 0, &requested, sizeof(requested));
                accepted = status == noErr;
                break;
            }
            CFRelease(presets);
        }
    }

    if (accepted) {
        self.selectedBank = bank;
        self.selectedSlot = slot;
    }

    NSString *script = [NSString stringWithFormat:
        @"window.cs1xPresetSelectionResult(%d,%d,%@);",
        static_cast<int>(bank), static_cast<int>(slot),
        accepted ? @"true" : @"false"];
    [self evaluateJavaScript:script];
    if (accepted) [self sendPerformanceStatus];
}

- (void)userContentController:(WKUserContentController *)userContentController
      didReceiveScriptMessage:(WKScriptMessage *)message {
    (void)userContentController;
    if (![message.body isKindOfClass:[NSDictionary class]]) return;
    NSDictionary *payload = (NSDictionary *)message.body;
    NSString *kind = payload[@"kind"];

    if ([kind isEqualToString:@"keyboardStateRequest"]) {
        [self sendKeyboardState];
    } else if ([kind isEqualToString:@"panelStateRequest"]) {
        [self sendPanelParameterState];
    } else if ([kind isEqualToString:@"ready"]) {
        [self sendPerformanceCatalog];
        [self sendPanelParameterState];
    } else if ([kind isEqualToString:@"performancePreset"]) {
        [self selectPerformanceBank:[payload[@"bank"] intValue]
                                slot:[payload[@"slot"] intValue]];
    } else if ([kind isEqualToString:@"performanceStatus"]) {
        [self sendPerformanceStatus];
    } else if ([kind isEqualToString:@"parameter"]) {
        const AudioUnitParameterID parameter =
            (AudioUnitParameterID)[payload[@"id"] unsignedIntValue];
        const AudioUnitParameterValue value = [payload[@"value"] floatValue];
        AudioUnitSetParameter(self.audioUnit, parameter,
                              kAudioUnitScope_Global, 0, value, 0);
    } else if ([kind isEqualToString:@"panelEdit"]) {
        NSString *control = payload[@"control"];
        cs1x::Cs1xPanelEditCommandMessage edit{};
        if ([control isEqualToString:@"data_parameter"])
            edit.command = static_cast<std::uint8_t>(cs1x::Cs1xPanelEditCommand::SelectParameter);
        else if ([control isEqualToString:@"encoder_up"])
            edit.command = static_cast<std::uint8_t>(cs1x::Cs1xPanelEditCommand::EncoderUp);
        else if ([control isEqualToString:@"encoder_down"])
            edit.command = static_cast<std::uint8_t>(cs1x::Cs1xPanelEditCommand::EncoderDown);
        else if ([control isEqualToString:@"layer"])
            edit.command = static_cast<std::uint8_t>(cs1x::Cs1xPanelEditCommand::SelectLayer);
        else
            return;
        edit.value = static_cast<std::uint8_t>(
            [payload[@"value"] unsignedIntValue]);
        AudioUnitSetProperty(self.audioUnit,
            static_cast<AudioUnitPropertyID>(cs1x::kAudioUnitPanelEditCommandProperty),
            kAudioUnitScope_Global, 0, &edit, sizeof(edit));
    } else if ([kind isEqualToString:@"midi"]) {
        const UInt32 status = [payload[@"status"] unsignedIntValue];
        const UInt32 note = [payload[@"note"] unsignedIntValue];
        const UInt32 velocity = [payload[@"velocity"] unsignedIntValue];
        MusicDeviceMIDIEvent(self.audioUnit, status, note, velocity, 0);
    }
}
@end

@interface CS1xAUViewFactory : NSObject <AUCocoaUIBase>
@end

@implementation CS1xAUViewFactory
- (unsigned)interfaceVersion { return 0; }

- (NSView *)uiViewForAudioUnit:(AudioUnit)audioUnit withSize:(NSSize)preferredSize {
    // The approved skin artboard is now 1080 x 380. The shared editor has
    // 84 px of toolbars above that stage (48 px preset + 36 px panel controls).
    // Do not use the obsolete 2048 x 710 panel ratio here: Logic sizes the AU
    // Cocoa view from this frame and otherwise vertically distorts the skin.
    constexpr CGFloat kEditorChromeHeight = 84.0;
    constexpr CGFloat kPanelHeightOverWidth = 380.0 / 1080.0;
    const CGFloat width = preferredSize.width > 0.0 ? preferredSize.width : 1440.0;
    const CGFloat height = std::ceil(width * kPanelHeightOverWidth) +
                           kEditorChromeHeight;

    NSBundle *bundle = [NSBundle bundleForClass:[CS1xAUViewFactory class]];
    NSURL *htmlURL = [bundle URLForResource:@"cs1x-plugin-editor" withExtension:@"html"];
    NSURL *panelURL = [bundle URLForResource:@"cs1x-front-panel" withExtension:@"svg"];
    if (htmlURL == nil || panelURL == nil) {
        NSLog(@"CS1x AU editor resources missing: HTML=%@ SVG=%@ bundle=%@",
              htmlURL, panelURL, bundle.bundleURL);
        return [[NSView alloc] initWithFrame:NSMakeRect(0, 0, width, height)];
    }

    WKWebViewConfiguration *configuration = [[WKWebViewConfiguration alloc] init];
    // Do not reuse an old local SVG from Logic's long-lived WebKit process.
    configuration.websiteDataStore = [WKWebsiteDataStore nonPersistentDataStore];
    WKUserContentController *controller = [[WKUserContentController alloc] init];
    CS1xAUMessageHandler *handler = [[CS1xAUMessageHandler alloc] init];
    handler.audioUnit = audioUnit;
    handler.selectedBank = -1;
    handler.selectedSlot = -1;
    [controller addScriptMessageHandler:handler name:@"cs1x"];
    configuration.userContentController = controller;

    // Keep the web view frame aligned to the current 1080:380 SVG stage.

    WKWebView *webView = [[WKWebView alloc]
        initWithFrame:NSMakeRect(0, 0, width, height) configuration:configuration];
    handler.webView = webView;
    webView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    webView.wantsLayer = YES;
    webView.layer.backgroundColor =
        [NSColor colorWithRed:0.04 green:0.06 blue:0.10 alpha:1.0].CGColor;
    NSURL *resourceDirectory = [bundle resourceURL];
    [webView loadFileURL:htmlURL allowingReadAccessToURL:resourceDirectory];
    return webView;
}
@end
