// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <CoreAudio/CoreAudio.h>
#include <vector>

template<class T> static bool property(AudioObjectID object, AudioObjectPropertySelector key, T &value,
                                      AudioObjectPropertyScope scope = kAudioObjectPropertyScopeGlobal)
{
    AudioObjectPropertyAddress addr{key, scope, kAudioObjectPropertyElementMain};
    UInt32 size = sizeof value;
    return AudioObjectGetPropertyData(object, &addr, 0, nullptr, &size, &value) == noErr;
}

static AudioDeviceID vesperAudio()
{
    AudioObjectPropertyAddress addr{kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
    UInt32 size = 0;
    if (AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &addr, 0, nullptr, &size)) return 0;
    std::vector<AudioDeviceID> devices(size / sizeof(AudioDeviceID));
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, nullptr, &size, devices.data())) return 0;
    for (auto id : devices) {
        CFStringRef name = nullptr;
        if (!property(id, kAudioObjectPropertyName, name) || !name) continue;
        bool match = CFEqual(name, CFSTR("Vesper FM-1"));
        CFRelease(name);
        if (match) return id;
    }
    return 0;
}

struct StereoInput {
    const float *left = nullptr, *right = nullptr;
    unsigned frames = 0, stride = 0;
};

static inline StereoInput stereoInput(const AudioBufferList *in)
{
    if (!in || !in->mNumberBuffers) return {};
    const auto &first = in->mBuffers[0];
    if (!first.mData || (first.mNumberChannels != 1 && first.mNumberChannels != 2)) return {};
    unsigned n = first.mDataByteSize / (sizeof(float) * first.mNumberChannels);
    auto *left = static_cast<const float *>(first.mData);
    if (first.mNumberChannels == 2) return {left, left + 1, n, 2};
    if (in->mNumberBuffers != 2 || !in->mBuffers[1].mData) return {};
    const auto &second = in->mBuffers[1];
    if (second.mNumberChannels != 1 || second.mDataByteSize < n * sizeof(float)) return {};
    return {left, static_cast<const float *>(second.mData), n, 1};
}
