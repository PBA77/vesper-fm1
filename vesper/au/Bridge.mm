// SPDX-License-Identifier: GPL-3.0-only
#import <AppKit/AppKit.h>
#include "Bridge.hpp"
#include "UsbInput.hpp"
#include <CoreAudio/HostTime.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>

using namespace std::chrono_literals;
const char *const effects[4] = {"Bypass", "Tape", "Dark Hall", "Shatter"};
const Parameter parameters[ParameterCount] = {
    {"Layer A Program",MaxPrograms-1,0}, {"FM",127,22}, {"Cloud",127,99}, {"Ring",127,114}, {"Drift",127,92},
    {"Tune",127,64}, {"Damp",127,62}, {"Space",127,112}, {"Wet",127,98},
    {"Attack",127,58}, {"Release",127,84}, {"Tone",127,55}, {"Excite",127,71},
    {"Output FX",3,0}, {"FX Mix",127,0}, {"FX Speed / Time / Grid",127,0},
    {"FX Regen / Damp",127,0}, {"FX Wear / Drift / Chop",127,0}, {"FM-1 Sequencer",1,0},
    {"USB Return Level",127,100}, {"Connection",HostOnline,Searching},
    {"USB Left",127,0}, {"USB Right",127,0},
    {"Layer B Program",MaxPrograms-1,5}, {"A/B Mix",127,0},
    {"B FM",127,11}, {"B Cloud",127,66}, {"B Ring",127,103}, {"B Drift",127,54},
    {"B Tune",127,64}, {"B Damp",127,77}, {"B Space",127,112}, {"B Wet",127,73},
    {"B Attack",127,79}, {"B Release",127,102}, {"B Tone",127,43}, {"B Excite",127,43},
};

static bool recent(uint64_t then, unsigned ms)
{
    uint64_t now = AudioGetCurrentHostTime();
    return then && now >= then && AudioConvertHostTimeToNanos(now - then) < uint64_t(ms) * 1000000;
}

static bool looksLikeFM1(MIDIEndpointRef endpoint)
{
    CFStringRef name = nullptr;
    if (MIDIObjectGetStringProperty(endpoint, CFSTR("displayName"), &name) || !name) return false;
    bool found = CFStringFind(name, CFSTR("FM-1"), kCFCompareCaseInsensitive).location != kCFNotFound;
    CFRelease(name);
    return found;
}

Bridge::Bridge()
{
    for (unsigned i = 0; i < ParameterCount; ++i) {
        values[i] = parameters[i].initial;
        pending[i] = -1;
        readback[i] = -1;
    }
}
Bridge::~Bridge() { stop(); }

void Bridge::start(double sampleRate)
{
    if (worker.joinable()) return;
    hostRate = sampleRate;
    lastRender = AudioGetCurrentHostTime();
    primed = false;
    fraction = rateCorrection = 0;
    NSString *name = NSProcessInfo.processInfo.processName;
    NSString *bundle = NSBundle.mainBundle.bundleIdentifier;
    needsRelay = [name containsString:@"AUHosting"] || [bundle isEqualToString:@"com.apple.mobilelogic"]
              || [bundle isEqualToString:@"com.apple.logic10"] || [bundle isEqualToString:@"com.apple.garageband10"];
    quitting = false;
    worker = std::thread(&Bridge::run, this);
}

void Bridge::stop()
{
    if (!worker.joinable()) return;
    quitting = true;
    worker.join();
    for (auto &slot : events) slot.ready = false;
    eventTail = eventHead.load();
    values[Link] = Searching;
}

void Bridge::set(unsigned id, int value)
{
    if (!writable(id)) return;
    int bounded = std::clamp(value, 0, parameters[id].maximum);
    values[id] = bounded;
    if (id != ReturnLevel) pending[id] = bounded;
}

bool Bridge::acquire()
{
    if (reservation) return true;
    MIDIEndpointRef endpoint = 0;
    if (MIDISourceCreate(client, CFSTR("Vesper TI reservation"), &endpoint)) return false;
    OSStatus status = MIDIObjectSetIntegerProperty(endpoint, CFSTR("uniqueID"), 0x56735469);
    if (!status) status = MIDIObjectSetIntegerProperty(endpoint, CFSTR("private"), 1);
    if (status) {
        MIDIEndpointDispose(endpoint);
        values[Link] = InUse;
        return false;
    }
    reservation = endpoint;
    return true;
}

bool Bridge::connectMidi()
{
    for (ItemCount i = 0; i < MIDIGetNumberOfSources(); ++i) {
        auto candidate = MIDIGetSource(i);
        if (!looksLikeFM1(candidate)) continue;
        MIDIEntityRef entity = 0;
        if (MIDIEndpointGetEntity(candidate, &entity) || !entity) continue;
        for (UInt32 j = 0; j < MIDIEntityGetNumberOfDestinations(entity); ++j) {
            auto out = MIDIEntityGetDestination(entity, j);
            if (!looksLikeFM1(out) || MIDIPortConnectSource(fromDevice, candidate, nullptr)) continue;
            source = candidate;
            peer = out;
            auto before = patchReply.load();
            request(1);
            for (unsigned waits = 0; waits < 30 && !quitting; ++waits) {
                std::this_thread::sleep_for(5ms);
                if (patchReply.load() != before) {
                    {
                        std::lock_guard lock(bankMutex);
                        bank = {};
                        nextProgram = 0;
                    }
                    destination.store(peer, std::memory_order_release);
                    values[Link] = MidiReady;
                    request(2);
                    return true;
                }
            }
            MIDIPortDisconnectSource(fromDevice, source);
            source = peer = 0;
        }
    }
    return false;
}

void Bridge::request(unsigned operation, unsigned index)
{
    UInt8 data[] = {0xf0, 0x7d, 'V', 'S', (UInt8)operation, 0xf7, 0xf7};
    if (operation == 3) data[5] = (UInt8)index;
    MIDIPacketList list{};
    MIDIPacketListAdd(&list, sizeof list, MIDIPacketListInit(&list), 0, operation == 3 ? 7 : 6, data);
    MIDISend(toDevice, peer, &list);
}

void Bridge::receive(const MIDIPacketList &packets)
{
    auto packet = &packets.packet[0];
    for (unsigned i = 0; i < packets.numPackets; ++i, packet = MIDIPacketNext(packet)) {
        for (unsigned j = 0; j < packet->length; ++j) {
            uint8_t byte = packet->data[j];
            if (byte >= 0xf8) continue;
            if (byte == 0xf0) { received = 1; frame[0] = byte; continue; }
            if (!received) continue;
            if (received == frame.size() || ((byte & 128) && byte != 0xf7)) { received = 0; continue; }
            frame[received++] = byte;
            if (byte == 0xf7) { unpack(); received = 0; }
        }
    }
}

void Bridge::unpack()
{
    if (frame[1] != 0x7d || frame[2] != 'V' || frame[3] != 'S') return;
    if (frame[4] == 0x41 && received == 33) {
        readback[Program] = frame[19];
        readback[Sequencer] = frame[17];
        for (unsigned i = FM; i <= Excite; ++i) readback[i] = frame[20 + i - FM];
        ++patchReply;
    } else if (frame[4] == 0x42 && received == 24) {
        readback[OutputFX] = frame[5];
        for (unsigned i = Mix; i <= Detail; ++i) readback[i] = frame[7 + i - Mix];
        ++effectsReply;
    } else if (frame[4] == 0x44 && received == 20) {
        readback[ProgramB] = frame[5];
        readback[LayerMix] = frame[6];
        for (unsigned i = FmB; i <= ExciteB; ++i) readback[i] = frame[7 + i - FmB];
        ++layersReply;
    } else if (frame[4] == 0x43 && received == 24 && frame[6] <= frame[5]) {
        unsigned index = frame[6];
        if (index != nextProgram.load(std::memory_order_relaxed)) return;
        std::lock_guard lock(bankMutex);
        std::copy_n(frame.begin() + 7, 16, bank.names[index]);
        if (index == frame[5]) {
            bank.count = index + 1;
            nextProgram = MaxPrograms;
        } else {
            nextProgram = index + 1;
        }
    }
}

ProgramBank Bridge::programBank()
{
    std::lock_guard lock(bankMutex);
    return bank;
}

void Bridge::refresh(unsigned first, unsigned last)
{
    for (unsigned i = first; i <= last; ++i) {
        int value = readback[i].load(std::memory_order_relaxed);
        if (value >= 0 && value <= parameters[i].maximum && pending[i] < 0 && !recent(sent[i], 400))
            values[i] = value;
    }
}

bool Bridge::openAudio()
{
    if (needsRelay) {
        relay = UsbRelay::map();
        return relay != nullptr;
    }
    AudioDeviceID id = vesperAudio();
    AudioStreamBasicDescription fmt{};
    if (!id || !property(id, kAudioDevicePropertyStreamFormat, fmt, kAudioDevicePropertyScopeInput)) return false;
    if (fmt.mFormatID != kAudioFormatLinearPCM || !(fmt.mFormatFlags & kAudioFormatFlagIsFloat)
        || fmt.mBitsPerChannel != 32 || fmt.mChannelsPerFrame != 2 || fmt.mSampleRate < 8000) return false;
    AudioDeviceIOProcID proc = nullptr;
    if (AudioDeviceCreateIOProcID(id, collect, this, &proc)) return false;
    UInt32 quantum = 256;
    property(id, kAudioDevicePropertyBufferFrameSize, quantum);
    inputBlock = std::clamp(quantum, 32u, 2048u);
    inputRate = fmt.mSampleRate;
    lastAudio = 0;
    ++epoch;
    if (AudioDeviceStart(id, proc)) {
        AudioDeviceDestroyIOProcID(id, proc);
        return false;
    }
    audioDevice = id;
    audioProc = proc;
    return true;
}

void Bridge::closeAudio()
{
    if (relay) {
        relay->request = 0;
        relay->unmap();
        relay = nullptr;
        lastAudio = 0;
        relayRead = relayEpoch = 0;
        ++epoch;
    }
    if (!audioProc) return;
    AudioDeviceStop(audioDevice, audioProc);
    AudioDeviceDestroyIOProcID(audioDevice, audioProc);
    audioProc = nullptr;
    audioDevice = 0;
    lastAudio = 0;
    ++epoch;
}

void Bridge::pumpRelay()
{
    uint64_t now = AudioGetCurrentHostTime();
    relay->request.store(now, std::memory_order_relaxed);
    uint64_t update = relay->updated.load(std::memory_order_relaxed);
    if (!recent(update, 1300) && !recent(relayLaunch, 5000)) {
        relayLaunch = now;
        @autoreleasepool {
            NSString *identifier = @"pl.pwm.vesper.audio";
            NSURL *url = [NSWorkspace.sharedWorkspace URLForApplicationWithBundleIdentifier:identifier];
            if (url && ![NSRunningApplication runningApplicationsWithBundleIdentifier:identifier].count) {
                NSWorkspaceOpenConfiguration *config = [NSWorkspaceOpenConfiguration configuration];
                config.activates = NO;
                [NSWorkspace.sharedWorkspace openApplicationAtURL:url configuration:config completionHandler:nil];
            }
        }
    }
    if (relay->status != UsbRelay::Running || !recent(update, 300)) return;
    auto generation = relay->formatEpoch.load();
    auto end = relay->published.load(std::memory_order_acquire);
    if (generation != relayEpoch || end - relayRead > UsbRelay::Capacity) {
        relayEpoch = generation;
        relayRead = end;
        ++epoch;
        return;
    }
    unsigned rate = relay->rate.load();
    if (rate < 8000 || rate > 192000) return;
    inputRate = rate;
    inputBlock = std::clamp(relay->quantum.load(), 32u, 2048u);
    auto w = writeFrame.load(std::memory_order_relaxed);
    auto r = readFrame.load(std::memory_order_acquire);
    unsigned n = end - relayRead;
    if (n <= Capacity - (w - r)) {
        for (unsigned i = 0; i < n; ++i) {
            uint32_t pair = relay->stereo[(relayRead + i) % UsbRelay::Capacity].load(std::memory_order_relaxed);
            audio[(w + i) % Capacity] = {int16_t(pair & 65535u) / 32768.f, int16_t(pair >> 16) / 32768.f};
        }
        writeFrame.store(w + n, std::memory_order_release);
    }
    relayRead = end;
    lastAudio.store(update, std::memory_order_relaxed);
}

OSStatus Bridge::collect(AudioDeviceID, const AudioTimeStamp *, const AudioBufferList *in,
                        const AudioTimeStamp *, AudioBufferList *, const AudioTimeStamp *, void *ctx)
{
    auto &b = *static_cast<Bridge *>(ctx);
    auto input = stereoInput(in);
    unsigned n = input.frames;
    if (!n) return noErr;
    auto w = b.writeFrame.load(std::memory_order_relaxed);
    auto r = b.readFrame.load(std::memory_order_acquire);
    if (n <= Capacity - (w - r)) {
        for (unsigned i = 0; i < n; ++i)
            b.audio[(w + i) % Capacity] = {input.left[i * input.stride], input.right[i * input.stride]};
        b.writeFrame.store(w + n, std::memory_order_release);
    }
    b.lastAudio.store(AudioGetCurrentHostTime(), std::memory_order_relaxed);
    return noErr;
}

void Bridge::disconnect()
{
    if (playedNotes.exchange(false)) send(0xb0, 123, 0);
    destination = 0;
    if (source) MIDIPortDisconnectSource(fromDevice, source);
    source = peer = 0;
    closeAudio();
    if (reservation) MIDIEndpointDispose(reservation);
    reservation = 0;
}

void Bridge::run()
{
    if (MIDIClientCreate(CFSTR("Vesper TI"), nullptr, nullptr, &client)) return;
    OSStatus status = MIDIOutputPortCreate(client, CFSTR("To Vesper"), &toDevice);
    if (!status) status = MIDIInputPortCreate(client, CFSTR("From Vesper"),
        [](const MIDIPacketList *data, void *ctx, void *) { static_cast<Bridge *>(ctx)->receive(*data); },
        this, &fromDevice);
    if (status) { MIDIClientDispose(client); client = 0; return; }
    unsigned seenPatch = patchReply, seenEffects = effectsReply, seenLayers = layersReply;
    uint64_t lastPatch = 0;
    auto nextPoll = std::chrono::steady_clock::now(), nextAudio = nextPoll;
    unsigned requestPhase = 0;
    unsigned bankRequest = MaxPrograms, bankRetries = 0;
    while (!quitting) {
        if (!recent(lastRender.load(), 5000)) {
            if (reservation) disconnect();
            values[Link] = Searching;
            std::this_thread::sleep_for(80ms);
            continue;
        }
        if (!peer) {
            if (!acquire() || !connectMidi()) {
                std::this_thread::sleep_for(180ms);
                continue;
            }
            bankRequest = MaxPrograms;
        }
        auto now = std::chrono::steady_clock::now();
        if (seenPatch != patchReply) {
            seenPatch = patchReply;
            lastPatch = AudioGetCurrentHostTime();
            refresh(Program, Excite);
            refresh(Sequencer, Sequencer);
        }
        if (seenEffects != effectsReply) {
            seenEffects = effectsReply;
            refresh(OutputFX, Detail);
        }
        if (seenLayers != layersReply) {
            seenLayers = layersReply;
            refresh(ProgramB, ExciteB);
        }
        if (!recent(lastPatch, 1200)) { disconnect(); values[Link] = Searching; continue; }

        for (unsigned i = Program; i < ParameterCount; ++i) {
            int v = pending[i].exchange(-1);
            if (v < 0) continue;
            sent[i] = AudioGetCurrentHostTime();
            if (i == Program) {
                send(0xc0, v);
                for (unsigned k = FM; k <= Detail; ++k) sent[k] = sent[i];
            } else if (i == ProgramB) {
                send(0xb0, 33, v);
                for (unsigned k = FmB; k <= ExciteB; ++k) sent[k] = sent[i];
            } else if (i == LayerMix || i >= FmB) {
                send(0xb0, i == LayerMix ? 34 : 40 + i - FmB, v);
            } else if (i == Sequencer) {
                send(v ? 0xfa : 0xfc);
            } else {
                send(0xb0, i < OutputFX ? 16 + i - FM : 28 + i - OutputFX, v);
                if (i == OutputFX)
                    for (unsigned k = Mix; k <= Detail; ++k) sent[k] = sent[i];
            }
        }
        if (now >= nextPoll) {
            unsigned index = nextProgram.load(std::memory_order_relaxed);
            if (index != bankRequest) { bankRequest = index; bankRetries = 0; }
            unsigned phase = requestPhase++ % 6;
            if ((phase & 1u) == 0 && index < MaxPrograms && bankRetries < 4) {
                request(3, index);
                ++bankRetries;
            } else {
                constexpr unsigned ops[] = {1, 2, 4};
                request(ops[phase >> 1]);
            }
            nextPoll = now + 52ms;
        }
        bool host = hostReturn.load(std::memory_order_relaxed);
        if (host) {
            if (audioProc || relay) closeAudio();
        } else if (now >= nextAudio) {
            if (!audioProc && !relay) openAudio();
            else if (audioProc) {
                UInt32 alive = 0;
                Float64 rate = 0;
                if (!property(audioDevice, kAudioDevicePropertyDeviceIsAlive, alive) || !alive
                    || !property(audioDevice, kAudioDevicePropertyNominalSampleRate, rate) || rate != inputRate)
                    closeAudio();
            }
            nextAudio = now + 600ms;
        }
        if (relay && !host) pumpRelay();
        values[Link] = host ? HostOnline : recent(lastAudio.load(), 300) ? Online
            : relay && relay->status == UsbRelay::Permission ? ReceiverPermission
            : audioProc || relay ? MidiReady : NoUsbAudio;
        std::this_thread::sleep_for(8ms);
    }
    disconnect();
    MIDIClientDispose(client);
    client = fromDevice = toDevice = 0;
}

void Bridge::send(uint8_t status, uint8_t a, uint8_t b, uint64_t stamp)
{
    auto out = destination.load(std::memory_order_acquire);
    if (!out) return;
    const UInt8 bytes[] = {status, a, b};
    unsigned length = status >= 0xf8 ? 1 : (status >> 4) == 12 ? 2 : 3;
    MIDIPacketList list{};
    MIDIPacketListAdd(&list, sizeof list, MIDIPacketListInit(&list), stamp, length, bytes);
    MIDISend(toDevice, out, &list);
}

void Bridge::queue(uint8_t status, uint8_t a, uint8_t b, uint32_t offset)
{
    unsigned kind = status >> 4;
    if (!destination.load() || (kind != 8 && kind != 9 && kind != 11 && kind != 12)) return;
    auto h = eventHead.load();
    do {
        if (h - eventTail.load(std::memory_order_acquire) >= QueueSize) { panic(); return; }
    } while (!eventHead.compare_exchange_weak(h, h + 1));
    auto &slot = events[h % QueueSize];
    slot.note = {static_cast<uint8_t>(status & 0xf0), a, b, offset};
    slot.ready.store(true, std::memory_order_release);
}

ScopePicture Bridge::scopePicture() const
{
    ScopePicture picture{};
    unsigned end = scopeEnd.load(std::memory_order_acquire);
    for (unsigned i = 0; i < ScopeFrames; ++i) {
        unsigned age = ScopeFrames - i;
        if (end < age) continue;
        uint32_t pair = scope[(end - age) % ScopeFrames].load(std::memory_order_relaxed);
        picture.frames[i] = {int16_t(pair & 65535u) / 32768.f, int16_t(pair >> 16) / 32768.f};
    }
    return picture;
}

bool Bridge::render(const AudioTimeStamp &when, unsigned n, AudioBufferList &out, const AudioBufferList *hostInput)
{
    lastRender.store(AudioGetCurrentHostTime(), std::memory_order_relaxed);
    uint64_t start = when.mFlags & kAudioTimeStampHostTimeValid ? when.mHostTime : lastRender.load();
    unsigned tail = eventTail.load(std::memory_order_relaxed);
    while (tail != eventHead.load(std::memory_order_acquire)) {
        auto &slot = events[tail % QueueSize];
        if (!slot.ready.load(std::memory_order_acquire)) break;
        auto event = slot.note;
        slot.ready.store(false, std::memory_order_relaxed);
        eventTail.store(++tail, std::memory_order_release);
        uint64_t offset = AudioConvertNanosToHostTime(uint64_t(std::min(event.offset, n ? n - 1 : 0u) * 1e9 / hostRate));
        if (event.status == 0x90 && event.b) playedNotes = true;
        send(event.status, event.a, event.b, start + offset);
    }
    if (panicRequested.exchange(false)) send(0xb0, 123, 0);

    auto input = stereoInput(hostInput);
    bool usingHost = hostReturn.load(std::memory_order_relaxed);
    auto w = writeFrame.load(std::memory_order_acquire), r = readFrame.load(std::memory_order_relaxed);
    unsigned currentEpoch = epoch.load();
    double rate = inputRate.load(), ratio = rate > 0 ? rate / hostRate : 1;
    unsigned block = inputBlock.load();
    unsigned target = std::clamp(std::max(2 * block, (unsigned)std::ceil(n * ratio) + block), 384u, Capacity / 4);
    returnLatency.store((usingHost ? 0.0 : (target + block) / (rate > 0 ? rate : 48000)) + 128.0 / 44100,
                        std::memory_order_relaxed);
    if (usingHost || !recent(lastAudio.load(std::memory_order_relaxed), 300) || seenEpoch != currentEpoch) {
        r = w;
        primed = false;
        fraction = rateCorrection = 0;
        seenEpoch = currentEpoch;
    }
    if (w - r > 3 * target) { r = w - target; fraction = 0; }
    if (!primed && w - r >= target) primed = true;
    double error = std::clamp((double(w - r) - target) / target, -1.0, 1.0);
    rateCorrection += .02 * (error * .004 - rateCorrection);
    double step = ratio * (1 + rateCorrection);
    auto *left = static_cast<float *>(out.mBuffers[0].mData);
    bool separate = out.mNumberBuffers == 2;
    auto *right = separate ? static_cast<float *>(out.mBuffers[1].mData) : left + 1;
    unsigned stride = separate ? 1 : 2;
    float gain = get(ReturnLevel) * .01f;
    float peakL = 0, peakR = 0;
    for (unsigned i = 0; i < n; ++i) {
        float l = 0, rr = 0;
        if (usingHost) {
            if (i < input.frames) {
                l = input.left[i * input.stride] * gain;
                rr = input.right[i * input.stride] * gain;
            }
        } else if (primed && w - r > unsigned(step) + 1) {
            auto &a = audio[r % Capacity], &b = audio[(r + 1) % Capacity];
            l = (a.left + (b.left - a.left) * float(fraction)) * gain;
            rr = (a.right + (b.right - a.right) * float(fraction)) * gain;
            fraction += step;
            unsigned consumed = unsigned(fraction);
            r += consumed;
            fraction -= consumed;
        } else primed = false;
        left[i * stride] = l;
        right[i * stride] = rr;
        peakL = std::max(peakL, std::abs(l));
        peakR = std::max(peakR, std::abs(rr));
        if (++scopeDivider == 16) {
            auto pcm = [](float x) { return uint16_t(int16_t(std::clamp(x,-1.f,32767.f/32768.f)*32768.f)); };
            uint32_t pair = uint32_t(pcm(l)) | (uint32_t(pcm(rr)) << 16);
            scope[scopeCount++ % ScopeFrames].store(pair, std::memory_order_relaxed);
            scopeDivider = 0;
        }
    }
    scopeEnd.store(scopeCount, std::memory_order_release);
    readFrame.store(r, std::memory_order_release);
    values[MeterL] = std::min(int(peakL * 127 + .5f), 127);
    values[MeterR] = std::min(int(peakR * 127 + .5f), 127);
    return peakL > 0 || peakR > 0;
}
