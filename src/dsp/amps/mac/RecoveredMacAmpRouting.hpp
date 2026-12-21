#pragma once
#include "../../RecoveredGain.hpp"
#include "../../RecoveredRingDelay.hpp"
#include <array>

namespace reloaded::dsp::amps::mac {

// OWN semantic routing state, not the prepared965a ABI or its constructor.
// Each source20B fade owns its own timing tuple. Caller initializes/retains
// these fields explicitly; there is no implicit one-hot, snap or history reset.
struct MacAmpRoutingState {
    std::array<RingDelay128State,3> alignment{};
    std::array<GainState,3> modelFade{{{0.f,0.f,0.f},{0.f,0.f,0.f},{0.f,0.f,0.f}}};
    std::array<GainTiming,3> fadeTiming{{{48000.f,50.f},{48000.f,50.f},{48000.f,50.f}}};
    std::uint32_t currentModel=0,requestedModel=0;
    std::uint8_t pending=0;
};

struct MacAmpActiveBody32 {
    void (*process)(float* inOut32,void* context) noexcept=nullptr;
    void* context=nullptr;
};

// Source-static selector16c2d54: first resolve an existing pending request,
// then deliver this clamped/floored native selector. Returns accepted, not
// changed. Finite source-style gain/timing state is required. Invalid own API
// arguments return false with no state changes. Same-target countdowns remain.
bool requestMacAmpModel(float nativeSelector,MacAmpRoutingState&) noexcept;

// Own composition of source-static routing16aad70 + tail16ada68, qualified
// Mac MonoGain32 and the matching write-before-read RingDelay128 operation.
// Always copies/rings all3 branches; invokes only current body once; applies
// all3 fades and sums +0→0→1→2 with separate additions. Tail commits a completed
// old-current fade after audio; next body starts next block, even if pending=0.
// Body callbacks MUST NOT apply model alignment or mutate routing state.
//
// Exactly32 float4-aligned samples; audio, routing and all callback-owned state
// are disjoint. Exact state/audio overlap, null/misaligned audio, nonfinite audio,
// missing bodies and invalid explicit routing fields are rejected before stores.
// Histories and callback inputs/results must be finite; finite arithmetic results
// are a precondition, not a scan/reset policy. No allocation/lock/FPCR change.
// This is not original full-wrapper parity or a model/lifecycle qualification.
// Future PE D30/Lead + Mac Star bodies form an explicitly mixed profile.
// Compile without fast-math and with floating-point contraction disabled.
bool processMacAmpRoutingBlock32(float* inOut32,
    const std::array<MacAmpActiveBody32,3>&,MacAmpRoutingState&) noexcept;

} // namespace reloaded::dsp::amps::mac
