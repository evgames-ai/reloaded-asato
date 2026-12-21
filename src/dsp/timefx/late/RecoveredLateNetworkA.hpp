#pragma once
#include "RecoveredLatePrimitives.hpp"

namespace reloaded::dsp::timefx::late {

// Entire numeric state consumed by 0x1406262f0. Ring allocations and the
// enclosing source controller/preparation are deliberately separate.
struct LateNetworkAState {
    std::array<LateRing,18> rings;
    float oscillatorX,oscillatorY,oscillatorIncrement;
    float oscillator2X,oscillator2Y,oscillator2Increment;
    std::array<LateFilter,8> filters;
    std::uint32_t opaque318,predelaySamples;
    float feedback,highGain,lowGain,highFrequency,lowFrequency;
    std::array<float,4> previousModulation;
    std::uint32_t modulationScale;
};
static_assert(offsetof(LateNetworkAState,oscillatorX)==0x120);
static_assert(offsetof(LateNetworkAState,filters)==0x138);
static_assert(offsetof(LateNetworkAState,predelaySamples)==0x31c);
static_assert(offsetof(LateNetworkAState,previousModulation)==0x334);
static_assert(sizeof(LateNetworkAState)==0x348);

// Complete original stereo network 0x1406262f0. Exactly 32 samples in each
// disjoint input/output buffer. The owning wrapper sets reference-rate delay
// sizes; this leaf does not resample or convert the hardware sample rate.
void processLateNetworkABlock32(float* left,float* right,
    const float* inputLeft,const float* inputRight,LateNetworkAState&) noexcept;

} // namespace reloaded::dsp::timefx::late
