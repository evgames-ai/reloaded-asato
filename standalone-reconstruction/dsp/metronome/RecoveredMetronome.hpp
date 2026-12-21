#pragma once
#include "RecoveredMetronomeClock.hpp"
#include "RecoveredMetronomeSamples.hpp"
#include <array>
#include <cstddef>
namespace reloaded::dsp::metronome {
struct MetronomeControls {
    float volumeDecibels=0.f,pan=0.f; // XML pan-50..50 remapped toDSP-1..1.
    std::uint32_t timeSignature=2,noteLength=0,soundSet=0;
    bool active=false; // Source active callback is trigger mute, not transport.
    std::array<std::uint8_t,13> steps{{2,0,0,0,0,0,0,0,0,0,0,0,0}};
};
// POD boundary read by604140 at core+c58. This API supplies it explicitly;
// it does not infer a host route for the XML globaltapTempoBpm TODO.
struct MetronomeSourceClock {
    std::uint8_t playing=0,resync=0;
    std::array<std::uint8_t,6> reserved0{};
    double bpm=120.;
    std::uint64_t reserved1=0;
    std::int64_t quarterTicks=0; //48000ticks perquarter, seek/resync position.
};
static_assert(offsetof(MetronomeSourceClock,bpm)==8&&offsetof(MetronomeSourceClock,quarterTicks)==24);
struct MetronomeVoiceState {
    float sampleRate=48000.f;std::uint32_t blockFrames=32;
    const float* floatSamples=nullptr;
    const std::int16_t* int16Samples=nullptr;
    std::uint32_t frames=0;float fileSampleRate=48000.f;
    std::int64_t position=0,increment=0x100000000ll,end=0;
    float left=0.f,right=0.f,volume=1.f,pan=0.f,pitch=1.f;
    std::uint32_t reserved=0;
};
static_assert(sizeof(MetronomeVoiceState)==0x50&&offsetof(MetronomeVoiceState,position)==0x20);
struct MetronomePatternCell {std::uint32_t muted=1;float offset=0.f;};
struct MetronomeState {
    MetronomeControls controls;
    MetronomeClockState clock;
    std::array<MetronomeVoiceState,3> voices;
    std::array<std::array<MetronomePatternCell,52>,3> patterns;
    std::int32_t currentTick=0,lastTick=0;
    std::uint32_t playing=0,playingDirty=1,rhythmDirty=1,seekDirty=1;
    std::int64_t seekOrigin=0;
    std::int32_t numerator=1,denominator=4;
    std::uint32_t patternLength=4,beats=4;
    float swing=0.5f;
    // Fixed source event inventory: play-state no-op0 and tick bridge1 in
    // audio-frame domain; one beat in tick domain. No callbacks/heap/locks.
    std::int32_t eventHead=-1;
    std::array<std::int32_t,2> eventNext{{-1,-1}};
    std::array<std::int64_t,2> eventFrames{};
    bool tickQueued=false;
    std::int64_t tickDue=0;
};
// Own48k storage + selected controls. Invalid controls leave state untouched.
bool prepareMetronome48k(MetronomeState&,const MetronomeControls& controls={})noexcept;
// Call in the audio thread at32-frame boundaries. Validates volume[-12,12],
// pan[-1,1], signature0..20,note0..3,sound0..5,steps0..3. Only changed events.
bool setMetronomeControls(MetronomeState&,const MetronomeControls&)noexcept;
// Original602460 additive sample renderer,0..32 frames in buffers at offset.
void processMetronomeVoice(float* left,float* right,unsigned offset,unsigned frames,MetronomeVoiceState&)noexcept;
// Adds source profile604140 to two disjoint32-float buffers. Clock40..240BPM,
// one resync pulse when needed; no allocation/locks/files. Playing stops future
// events, active mutes new triggers; already-started PCM tails keep rendering.
bool processMetronomeBlock32(float* left,float* right,MetronomeState&,const MetronomeSourceClock&)noexcept;
// Original query605850's0-based base-step number. UI stopped=-1 is host policy.
int metronomeCurrentStep(const MetronomeState&)noexcept;
}
