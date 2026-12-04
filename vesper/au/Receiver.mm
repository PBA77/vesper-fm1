// SPDX-License-Identifier: GPL-3.0-only
#import <AppKit/AppKit.h>
#import <AVFoundation/AVFoundation.h>
#include "UsbInput.hpp"
#include "UsbRelay.hpp"
#include <algorithm>
#include <cmath>

static bool recentInput(uint64_t stamp, unsigned ms)
{
    uint64_t now = AudioGetCurrentHostTime();
    return stamp && now >= stamp && AudioConvertHostTimeToNanos(now-stamp) < uint64_t(ms)*1000000;
}

static OSStatus capture(AudioDeviceID, const AudioTimeStamp *, const AudioBufferList *in,
                        const AudioTimeStamp *, AudioBufferList *, const AudioTimeStamp *, void *data)
{
    auto input = stereoInput(in);
    if (!input.frames) return noErr;
    auto &relay = *static_cast<UsbRelay *>(data);
    unsigned start = relay.published.load(std::memory_order_relaxed);
    auto pcm = [](float x) { return uint16_t(int16_t(std::lround(std::clamp(x,-1.f,32767.f/32768.f)*32768.f))); };
    for (unsigned i = 0; i < input.frames; ++i) {
        uint32_t l = pcm(input.left[i*input.stride]), r = pcm(input.right[i*input.stride]);
        relay.stereo[(start+i) % UsbRelay::Capacity].store(l | (r<<16), std::memory_order_relaxed);
    }
    relay.published.store(start+input.frames, std::memory_order_release);
    relay.updated.store(AudioGetCurrentHostTime(), std::memory_order_relaxed);
    relay.status = UsbRelay::Running;
    return noErr;
}

@interface VesperReceiver : NSObject<NSApplicationDelegate>
@end

@implementation VesperReceiver {
    UsbRelay *_relay;
    AudioDeviceID _device;
    AudioDeviceIOProcID _proc;
    NSTimer *_timer;
    NSWindow *_window;
    NSTextField *_message;
    NSButton *_permission;
    NSStatusItem *_item;
    bool _prompted;
}

- (void)stopInput
{
    if (!_proc) return;
    AudioDeviceStop(_device,_proc);
    AudioDeviceDestroyIOProcID(_device,_proc);
    _device = 0;
    _proc = nullptr;
    _relay->updated = 0;
}

- (void)startInput
{
    AudioDeviceID id = vesperAudio();
    AudioStreamBasicDescription fmt{};
    if (!id || !property(id,kAudioDevicePropertyStreamFormat,fmt,kAudioDevicePropertyScopeInput)
        || fmt.mFormatID != kAudioFormatLinearPCM || !(fmt.mFormatFlags & kAudioFormatFlagIsFloat)
        || fmt.mBitsPerChannel != 32 || fmt.mChannelsPerFrame != 2 || fmt.mSampleRate < 8000) {
        _relay->status = UsbRelay::NoDevice;
        return;
    }
    AudioDeviceIOProcID proc = nullptr;
    if (AudioDeviceCreateIOProcID(id,capture,_relay,&proc)) { _relay->status = UsbRelay::NoDevice; return; }
    UInt32 block = 256;
    property(id,kAudioDevicePropertyBufferFrameSize,block);
    _relay->rate = unsigned(fmt.mSampleRate);
    _relay->quantum = block;
    _relay->updated = 0;
    ++_relay->formatEpoch;
    _relay->status = UsbRelay::Starting;
    if (AudioDeviceStart(id,proc)) {
        AudioDeviceDestroyIOProcID(id,proc);
        _relay->status = UsbRelay::NoDevice;
        return;
    }
    _device = id;
    _proc = proc;
}

- (void)showWindow:(id)sender
{
    [NSApp activateIgnoringOtherApps:YES];
    [_window makeKeyAndOrderFront:nil];
}

- (void)requestPermission:(id)sender
{
    AVAuthorizationStatus state = [AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio];
    if (state == AVAuthorizationStatusNotDetermined) {
        [self showWindow:nil];
        _prompted = true;
        [AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio completionHandler:^(BOOL granted) {
            dispatch_async(dispatch_get_main_queue(), ^{ [self tick]; });
        }];
    } else if (state != AVAuthorizationStatusAuthorized) {
        [[NSWorkspace sharedWorkspace] openURL:[NSURL URLWithString:@"x-apple.systempreferences:com.apple.preference.security?Privacy_Microphone"]];
    }
}

- (void)tick
{
    if (!_relay) { _message.stringValue = @"Audio relay unavailable."; return; }
    AVAuthorizationStatus auth = [AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio];
    BOOL requested = recentInput(_relay->request.load(),2200);
    _permission.hidden = auth == AVAuthorizationStatusAuthorized;
    if (auth != AVAuthorizationStatusAuthorized) {
        [self stopInput];
        _relay->status = UsbRelay::Permission;
        _message.stringValue = @"Allow audio input in macOS to receive the Vesper FM-1 USB return.";
        if (requested && !_prompted && auth == AVAuthorizationStatusNotDetermined) [self requestPermission:nil];
        return;
    }
    if (!requested) {
        [self stopInput];
        _relay->status = UsbRelay::Idle;
        _message.stringValue = @"Ready. Open the Vesper TI instrument in Logic Pro.";
        return;
    }
    if (_proc) {
        double rate = 0;
        UInt32 alive = 0;
        if (!property(_device,kAudioDevicePropertyDeviceIsAlive,alive) || !alive
            || !property(_device,kAudioDevicePropertyNominalSampleRate,rate) || rate != _relay->rate)
            [self stopInput];
    }
    if (!_proc) [self startInput];
    _message.stringValue = _relay->status == UsbRelay::Running
        ? @"Receiving stereo from Vesper FM-1 for the Vesper TI instrument."
        : @"Looking for the Vesper FM-1 USB audio device.";
}

- (void)applicationDidFinishLaunching:(NSNotification *)notification
{
    _relay = UsbRelay::map();
    _window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,410,151)
        styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable backing:NSBackingStoreBuffered defer:NO];
    _window.title = @"Vesper TI Audio";
    [_window center];
    _window.releasedWhenClosed = NO;
    auto title = [NSTextField labelWithString:@"Vesper TI Audio"];
    title.font = [NSFont systemFontOfSize:20 weight:NSFontWeightSemibold];
    title.frame = NSMakeRect(17,107,375,27);
    [_window.contentView addSubview:title];
    _message = [NSTextField wrappingLabelWithString:@""];
    _message.frame = NSMakeRect(18,49,374,47);
    [_window.contentView addSubview:_message];
    _permission = [NSButton buttonWithTitle:@"Audio Input Permission…" target:self action:@selector(requestPermission:)];
    _permission.frame = NSMakeRect(14,12,216,28);
    [_window.contentView addSubview:_permission];

    _item = [NSStatusBar.systemStatusBar statusItemWithLength:NSVariableStatusItemLength];
    _item.button.title = @"Vesper TI";
    auto menu = [NSMenu new];
    auto show = [menu addItemWithTitle:@"Vesper TI Audio…" action:@selector(showWindow:) keyEquivalent:@""];
    show.target = self;
    [menu addItemWithTitle:@"Quit Vesper TI Audio" action:@selector(terminate:) keyEquivalent:@"q"];
    _item.menu = menu;
    _timer = [NSTimer scheduledTimerWithTimeInterval:.2 repeats:YES block:^(NSTimer *timer) { [self tick]; }];
    [self tick];
    if ([AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio] != AVAuthorizationStatusAuthorized)
        [self showWindow:nil];
}

- (BOOL)applicationShouldHandleReopen:(NSApplication *)app hasVisibleWindows:(BOOL)flag
{
    [self showWindow:nil];
    return YES;
}

- (void)applicationWillTerminate:(NSNotification *)notification
{
    [_timer invalidate];
    [self stopInput];
    if (_relay) { _relay->status = UsbRelay::Idle; _relay->unmap(); }
}
@end

int main()
{
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        auto receiver = [VesperReceiver new];
        NSApp.delegate = receiver;
        [NSApp run];
    }
}
