#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioToolbox/MusicDevice.h>
#import <AudioUnit/AUCocoaUIView.h>

@interface CS1xAUMessageHandler : NSObject <WKScriptMessageHandler>
@property(nonatomic, assign) AudioUnit audioUnit;
@end

@implementation CS1xAUMessageHandler
- (void)userContentController:(WKUserContentController *)userContentController
      didReceiveScriptMessage:(WKScriptMessage *)message {
    (void)userContentController;
    if (![message.body isKindOfClass:[NSDictionary class]]) return;
    NSDictionary *payload = (NSDictionary *)message.body;
    NSString *kind = payload[@"kind"];
    if ([kind isEqualToString:@"parameter"]) {
        const AudioUnitParameterID parameter =
            (AudioUnitParameterID)[payload[@"id"] unsignedIntValue];
        const AudioUnitParameterValue value = [payload[@"value"] floatValue];
        AudioUnitSetParameter(self.audioUnit, parameter,
                              kAudioUnitScope_Global, 0, value, 0);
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
    NSBundle *bundle = [NSBundle bundleForClass:[self class]];
    NSURL *htmlURL = [bundle URLForResource:@"cs1x-plugin-editor" withExtension:@"html"];
    if (htmlURL == nil)
        return [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 1120, 820)];

    WKWebViewConfiguration *configuration = [[WKWebViewConfiguration alloc] init];
    WKUserContentController *controller = [[WKUserContentController alloc] init];
    CS1xAUMessageHandler *handler = [[CS1xAUMessageHandler alloc] init];
    handler.audioUnit = audioUnit;
    [controller addScriptMessageHandler:handler name:@"cs1x"];
    configuration.userContentController = controller;

    const CGFloat width = preferredSize.width > 0 ? preferredSize.width : 1160;
    const CGFloat height = preferredSize.height > 0 ? preferredSize.height : 820;
    WKWebView *webView = [[WKWebView alloc]
        initWithFrame:NSMakeRect(0, 0, width, height) configuration:configuration];
    webView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    webView.wantsLayer = YES;
    webView.layer.backgroundColor =
        [NSColor colorWithRed:0.04 green:0.06 blue:0.10 alpha:1.0].CGColor;
    NSURL *resourceDirectory = [bundle resourceURL];
    [webView loadFileURL:htmlURL allowingReadAccessToURL:resourceDirectory];
    return webView;
}
@end
