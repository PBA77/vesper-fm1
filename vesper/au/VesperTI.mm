// SPDX-License-Identifier: GPL-3.0-only
#import <AppKit/AppKit.h>
#include <AudioUnitSDK/AUPlugInDispatch.h>
#include <AudioUnitSDK/MusicDeviceBase.h>
#include "Bridge.hpp"
#include <algorithm>
#include <cmath>

@interface VesperTIFactoryView : NSObject @end

class VesperTI final : public ausdk::MusicDeviceBase {
    using Base = ausdk::MusicDeviceBase;
    Bridge bridge;
    std::atomic<UInt32> serial{1};
public:
    explicit VesperTI(AudioComponentInstance instance) : Base(instance, 2, 1) {}

    bool CanScheduleParameters() const noexcept AUSDK_RTSAFE override { return false; }
    bool StreamFormatWritable(AudioUnitScope scope, AudioUnitElement bus) override {
        return (scope == kAudioUnitScope_Output && bus == 0) || (scope == kAudioUnitScope_Input && bus < 2);
    }
    bool ValidFormat(AudioUnitScope scope, AudioUnitElement bus, const AudioStreamBasicDescription &format) override {
        return format.mChannelsPerFrame == 2 && format.mSampleRate >= 8000 && format.mSampleRate <= 192000
            && Base::ValidFormat(scope, bus, format);
    }
    UInt32 SupportedNumChannels(const AUChannelInfo **info) override {
        static const AUChannelInfo channels[] = {{0,2},{2,2},{4,2}};
        if (info) *info = channels;
        return 3;
    }
    OSStatus Initialize() override {
        OSStatus rc = Base::Initialize();
        if (!rc) {
            bridge.useHostInput(GetInput(1)->IsActive() || GetInput(0)->IsActive());
            bridge.start(GetOutput(0)->GetStreamFormat().mSampleRate);
        }
        return rc;
    }
    void Cleanup() override { bridge.stop(); Base::Cleanup(); }
    OSStatus Reset(AudioUnitScope scope, AudioUnitElement bus) override {
        bridge.panic();
        return Base::Reset(scope, bus);
    }
    Float64 GetLatency() AUSDK_RTSAFE override { return bridge.latency(); }
    OSStatus Render(AudioUnitRenderActionFlags &flags, const AudioTimeStamp &when, UInt32 frames) AUSDK_RTSAFE override {
        unsigned bus = GetInput(1)->IsActive() ? 1 : 0;
        bool hasInput = GetInput(bus)->IsActive();
        bridge.useHostInput(hasInput);
        const AudioBufferList *source = nullptr;
        if (hasInput) {
            AudioUnitRenderActionFlags inputFlags = flags & ~kAudioUnitRenderAction_OutputIsSilence;
            if (!PullInput(bus, inputFlags, when, frames) && !(inputFlags & kAudioUnitRenderAction_OutputIsSilence))
                source = &GetInput(bus)->GetBufferList();
        }
        if (bridge.render(when, frames, GetOutput(0)->GetBufferList(), source)) flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        else flags |= kAudioUnitRenderAction_OutputIsSilence;
        return noErr;
    }
    OSStatus MIDIEvent(UInt32 status, UInt32 a, UInt32 b, UInt32 offset) AUSDK_RTSAFE override {
        bridge.queue(status, a & 127, b & 127, offset);
        return noErr;
    }
    OSStatus MIDIEventList(UInt32 offset, const struct MIDIEventList *list) AUSDK_RTSAFE override {
        if (!list) return kAudio_ParamError;
        struct Context { Bridge *bridge; UInt32 offset; } context{&bridge, offset};
        MIDIEventListForEachEvent(list, [](void *ref, MIDITimeStamp tick, MIDIUniversalMessage message) {
            if (message.type != kMIDIMessageTypeChannelVoice1) return;
            auto &ctx = *static_cast<Context *>(ref);
            const auto &ev = message.channelVoice1;
            uint8_t a = 0, b = 0;
            switch (ev.status) {
            case kMIDICVStatusNoteOn: case kMIDICVStatusNoteOff:
                a = ev.note.number; b = ev.note.velocity; break;
            case kMIDICVStatusControlChange:
                a = ev.controlChange.index; b = ev.controlChange.data; break;
            case kMIDICVStatusProgramChange:
                a = ev.program; break;
            default: return;
            }
            ctx.bridge->queue(ev.status << 4, a, b,
                (UInt32)std::min<uint64_t>(UINT32_MAX, uint64_t(ctx.offset) + std::min<uint64_t>(tick, UINT32_MAX)));
        }, &context);
        return noErr;
    }
    OSStatus StartNote(MusicDeviceInstrumentID, MusicDeviceGroupID, NoteInstanceID *id,
                       UInt32 offset, const MusicDeviceNoteParams &note) AUSDK_RTSAFE override {
        unsigned pitch = std::clamp<int>(std::lround(note.mPitch), 0, 127);
        if (id) *id = 0x80 | ((serial.fetch_add(1) & 0x7fffff) << 8) | pitch;
        bridge.queue(0x90, pitch, std::clamp<int>(std::lround(note.mVelocity), 0, 127), offset);
        return noErr;
    }
    OSStatus StopNote(MusicDeviceGroupID, NoteInstanceID id, UInt32 offset) AUSDK_RTSAFE override {
        bridge.queue(0x80, id & 127, 0, offset);
        return noErr;
    }
    OSStatus GetParameterList(AudioUnitScope scope, AudioUnitParameterID *out, UInt32 &count) override {
        count = scope == kAudioUnitScope_Global ? ParameterCount : 0;
        if (out) for (unsigned i = 0; i < count; ++i) out[i] = i;
        return noErr;
    }
    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global || id >= ParameterCount) return kAudioUnitErr_InvalidParameter;
        info = {};
        info.minValue = 0;
        info.maxValue = parameters[id].maximum;
        info.defaultValue = parameters[id].initial;
        info.unit = id == Sequencer ? kAudioUnitParameterUnit_Boolean : kAudioUnitParameterUnit_Indexed;
        info.flags = kAudioUnitParameterFlag_IsReadable |
            (writable(id) ? kAudioUnitParameterFlag_IsWritable : kAudioUnitParameterFlag_MeterReadOnly);
        CFStringRef name = CFStringCreateWithCString(nullptr, parameters[id].name, kCFStringEncodingUTF8);
        if (!name) return memFullErr;
        FillInParameterName(info, name, true);
        return noErr;
    }
    OSStatus GetParameter(AudioUnitParameterID id, AudioUnitScope scope,
                          AudioUnitElement bus, AudioUnitParameterValue &value) AUSDK_RTSAFE override {
        if (scope != kAudioUnitScope_Global || bus || id >= ParameterCount) return kAudioUnitErr_InvalidParameter;
        value = bridge.get(id);
        return noErr;
    }
    OSStatus SetParameter(AudioUnitParameterID id, AudioUnitScope scope,
                          AudioUnitElement bus, AudioUnitParameterValue value, UInt32) AUSDK_RTSAFE override {
        if (scope != kAudioUnitScope_Global || bus || !writable(id) || !std::isfinite(value))
            return kAudioUnitErr_InvalidParameter;
        bridge.set(id, int(std::lround(std::clamp(value, 0.0f, float(parameters[id].maximum)))));
        return noErr;
    }
    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope,
                             AudioUnitElement bus, UInt32 &size, bool &write) override {
        if (scope == kAudioUnitScope_Global && !bus && id == kAudioUnitProperty_AudioUnitMIDIProtocol) {
            size = sizeof(MIDIProtocolID); write = false; return noErr;
        }
        if (scope == kAudioUnitScope_Global && !bus && id == kAudioUnitProperty_CocoaUI) {
            size = sizeof(AudioUnitCocoaViewInfo); write = false; return noErr;
        }
        if (scope == kAudioUnitScope_Global && !bus && id == ScopeProperty) {
            size = sizeof(ScopePicture); write = false; return noErr;
        }
        if (scope == kAudioUnitScope_Global && !bus && id == ProgramBankProperty) {
            size = sizeof(ProgramBank); write = false; return noErr;
        }
        return Base::GetPropertyInfo(id, scope, bus, size, write);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement bus, void *data) override {
        if (scope == kAudioUnitScope_Global && !bus && id == kAudioUnitProperty_AudioUnitMIDIProtocol) {
            *static_cast<MIDIProtocolID *>(data) = kMIDIProtocol_1_0;
            return noErr;
        }
        if (scope == kAudioUnitScope_Global && !bus && id == ScopeProperty) {
            *static_cast<ScopePicture *>(data) = bridge.scopePicture(); return noErr;
        }
        if (scope == kAudioUnitScope_Global && !bus && id == ProgramBankProperty) {
            *static_cast<ProgramBank *>(data) = bridge.programBank(); return noErr;
        }
        if (scope == kAudioUnitScope_Global && !bus && id == kAudioUnitProperty_CocoaUI) {
            auto &info = *static_cast<AudioUnitCocoaViewInfo *>(data);
            info.mCocoaAUViewBundleLocation = (__bridge_retained CFURLRef)[NSBundle bundleForClass:VesperTIFactoryView.class].bundleURL;
            info.mCocoaAUViewClass[0] = (CFStringRef)CFRetain(CFSTR("VesperTIFactoryView"));
            return noErr;
        }
        return Base::GetProperty(id, scope, bus, data);
    }
    OSStatus SaveState(CFPropertyListRef *out) override {
        auto rc = Base::SaveState(out);
        if (rc || !out || !*out) return rc;
        NSMutableDictionary *dict = [(__bridge NSDictionary *)*out mutableCopy];
        CFRelease(*out);
        // Transport belongs to the performance, so a saved patch leaves it stopped.
        uint8_t state[Link];
        for (unsigned i = 0; i < Link; ++i) state[i] = i == Sequencer ? 0 : bridge.get(i);
        dict[@"VesperStateV1"] = [NSData dataWithBytes:state length:sizeof state];
        uint8_t layerState[ParameterCount - ProgramB];
        for (unsigned i = ProgramB; i < ParameterCount; ++i) layerState[i - ProgramB] = bridge.get(i);
        dict[@"VesperLayersV1"] = [NSData dataWithBytes:layerState length:sizeof layerState];
        *out = (__bridge_retained CFDictionaryRef)dict;
        return noErr;
    }
    OSStatus RestoreState(CFPropertyListRef saved) override {
        if (!saved || CFGetTypeID(saved) != CFDictionaryGetTypeID()) return kAudioUnitErr_InvalidPropertyValue;
        id raw = ((__bridge NSDictionary *)saved)[@"VesperStateV1"];
        NSData *data = [raw isKindOfClass:NSData.class] ? raw : nil;
        if (raw && (!data || data.length != Link)) return kAudioUnitErr_InvalidPropertyValue;
        const auto *state = static_cast<const uint8_t *>(data.bytes);
        if (state)
            for (unsigned i = 0; i < Link; ++i)
                if (state[i] > parameters[i].maximum) return kAudioUnitErr_InvalidPropertyValue;
        id layerData = ((__bridge NSDictionary *)saved)[@"VesperLayersV1"];
        const uint8_t *layerState = nullptr;
        if (layerData) {
            if (![layerData isKindOfClass:NSData.class] || [layerData length] != ParameterCount - ProgramB)
                return kAudioUnitErr_InvalidPropertyValue;
            layerState = static_cast<const uint8_t *>([(NSData *)layerData bytes]);
            for (unsigned i = ProgramB; i < ParameterCount; ++i)
                if (layerState[i - ProgramB] > parameters[i].maximum) return kAudioUnitErr_InvalidPropertyValue;
        }
        auto rc = Base::RestoreState(saved);
        if (!rc && (layerState || state))
            for (unsigned i = ProgramB; i < ParameterCount; ++i)
                bridge.set(i, layerState ? layerState[i - ProgramB] : parameters[i].initial);
        if (!rc && state) for (unsigned i = 0; i < Link; ++i) bridge.set(i, i == Sequencer ? 0 : state[i]);
        return rc;
    }
};
AUSDK_COMPONENT_ENTRY(ausdk::AUMusicDeviceFactory, VesperTI)
