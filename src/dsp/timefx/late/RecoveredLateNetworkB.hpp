#pragma once
#include "RecoveredLatePrimitives.hpp"

namespace reloaded::dsp::timefx::late {
struct LateSourceGain20 {
    float sampleRate,milliseconds,current,target,remaining;
};
static_assert(sizeof(LateSourceGain20)==20);
struct LateNetworkBState {
    std::uint32_t modulationScale,opaque04;
    std::array<LateRing,13> rings;
    float oscillatorX,oscillatorY,oscillatorIncrement,predelaySeconds;
    std::array<std::uint32_t,2> predelaySamples;
    std::uint32_t activePredelay;
    std::uint8_t pendingPredelay;
    std::array<std::uint8_t,3> opaqueF5;
    std::array<LateSourceGain20,2> predelayGains;
    std::array<LateFilter,4> filters;
    float inputDiffusion1,inputDiffusion2,feedback,modulatedDiffusion,tankDiffusion;
    std::array<std::uint32_t,6> opaque224;
    std::array<float,2> previousModulation;
};
static_assert(offsetof(LateNetworkBState,rings)==8);
static_assert(offsetof(LateNetworkBState,oscillatorX)==0xd8);
static_assert(offsetof(LateNetworkBState,predelayGains)==0xf8);
static_assert(offsetof(LateNetworkBState,filters)==0x120);
static_assert(offsetof(LateNetworkBState,inputDiffusion1)==0x210);
static_assert(offsetof(LateNetworkBState,previousModulation)==0x23c);
static_assert(sizeof(LateNetworkBState)==0x248);

// Complete original 0x142188bd0. The source wrapper supplies averaged mono
// input; this network first computes (input + 0) + input. Ring0 and predelay
// crossfade fields belong to the enclosing processor, outside this leaf.
void processLateNetworkBBlock32(float* left,float* right,const float* mono,
    LateNetworkBState&) noexcept;
} // namespace reloaded::dsp::timefx::late
