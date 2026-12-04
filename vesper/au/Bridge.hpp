// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <AudioToolbox/AudioToolbox.h>
#include <CoreAudio/CoreAudio.h>
#include <CoreMIDI/CoreMIDI.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <thread>
#include "UsbRelay.hpp"

enum {
    Program, FM, Cloud, Ring, Drift, Tune, Damp, Space, Wet, Attack, Release, Tone, Excite,
    OutputFX, Mix, Time, Regen, Detail, Sequencer, ReturnLevel, Link, MeterL, MeterR,
    ProgramB, LayerMix, FmB, CloudB, RingB, DriftB, TuneB, DampB, SpaceB, WetB,
    AttackB, ReleaseB, ToneB, ExciteB, ParameterCount
};
inline constexpr bool writable(unsigned id) { return id < Link || (id >= ProgramB && id < ParameterCount); }
enum { Searching, MidiReady, Online, InUse, NoUsbAudio, ReceiverPermission, HostOnline };
inline constexpr AudioUnitPropertyID ScopeProperty = 64000;
inline constexpr AudioUnitPropertyID ProgramBankProperty = 64001;
inline constexpr unsigned ScopeFrames = 96;
inline constexpr unsigned MaxPrograms = 128;
struct ScopePicture { std::array<std::array<float, 2>, ScopeFrames> frames; };
struct ProgramBank { UInt32 count; char names[MaxPrograms][17]; };
struct Parameter { const char *name; int maximum; int initial; };
extern const Parameter parameters[ParameterCount];
extern const char *const effects[4];

class Bridge {
public:
    Bridge();
    ~Bridge();
    void start(double sampleRate);
    void stop();
    void set(unsigned id, int value);
    int get(unsigned id) const { return values[id].load(std::memory_order_relaxed); }
    void queue(uint8_t status, uint8_t a, uint8_t b, uint32_t offset);
    bool render(const AudioTimeStamp &when, unsigned n, AudioBufferList &out, const AudioBufferList *hostInput);
    void useHostInput(bool enabled) { hostReturn.store(enabled, std::memory_order_relaxed); }
    void panic() { panicRequested = true; }
    double latency() const { return returnLatency.load(std::memory_order_relaxed); }
    ScopePicture scopePicture() const;
    ProgramBank programBank();

private:
    struct Frame { float left, right; };
    struct Note { uint8_t status, a, b; uint32_t offset; };
    struct Event { Note note{}; std::atomic<bool> ready{false}; };
    static constexpr unsigned Capacity = 16384, QueueSize = 512;

    std::array<std::atomic<int>, ParameterCount> values{}, pending{};
    std::array<std::atomic<int>, ParameterCount> readback{};
    std::array<uint64_t, ParameterCount> sent{};
    std::array<Frame, Capacity> audio{};
    std::array<Event, QueueSize> events{};
    std::array<std::atomic<uint32_t>, ScopeFrames> scope{};
    std::atomic<unsigned> scopeEnd{0};
    unsigned scopeCount = 0, scopeDivider = 0;
    std::atomic<unsigned> writeFrame{0}, readFrame{0}, epoch{0};
    std::atomic<unsigned> eventHead{0}, eventTail{0};
    std::atomic<unsigned> patchReply{0}, effectsReply{0}, layersReply{0};
    std::atomic<uint64_t> lastRender{0}, lastAudio{0};
    std::atomic<double> inputRate{0}, returnLatency{.025};
    std::atomic<unsigned> inputBlock{256};
    std::atomic<bool> quitting{false}, panicRequested{false}, playedNotes{false};
    std::atomic<bool> hostReturn{false};
    std::atomic<MIDIEndpointRef> destination{0};
    std::thread worker;

    unsigned seenEpoch = 0;
    bool primed = false;
    double fraction = 0, rateCorrection = 0, hostRate = 44100;
    MIDIClientRef client = 0;
    MIDIPortRef fromDevice = 0, toDevice = 0;
    MIDIEndpointRef source = 0, peer = 0, reservation = 0;
    std::array<uint8_t, 40> frame{};
    unsigned received = 0;
    AudioDeviceID audioDevice = 0;
    AudioDeviceIOProcID audioProc = nullptr;
    UsbRelay *relay = nullptr;
    bool needsRelay = false;
    std::mutex bankMutex;
    ProgramBank bank{};
    std::atomic<unsigned> nextProgram{0};
    unsigned relayRead = 0, relayEpoch = 0;
    uint64_t relayLaunch = 0;

    void run();
    bool acquire();
    bool connectMidi();
    void disconnect();
    void receive(const MIDIPacketList &packets);
    void request(unsigned operation, unsigned index = 0);
    void unpack();
    void refresh(unsigned first, unsigned last);
    bool openAudio();
    void pumpRelay();
    void closeAudio();
    void send(uint8_t status, uint8_t a = 0, uint8_t b = 0, uint64_t stamp = 0);
    static OSStatus collect(AudioDeviceID, const AudioTimeStamp *, const AudioBufferList *,
                            const AudioTimeStamp *, AudioBufferList *, const AudioTimeStamp *, void *);
};
