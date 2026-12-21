#pragma once
#include "RecoveredD30Mono.hpp"
#include "RecoveredStar.hpp"
#include "RecoveredLeadMono.hpp"

namespace reloaded::dsp::amps {
struct AmpComboState {
    D30MonoState clean {};
    StarMonoState crunch {};
    LeadMonoState lead {};
    std::array<RingDelay128State,3> alignment {};
    std::array<GainState,3> modelFade {};
    GainTiming fadeTiming {48000.f,50.f};
    std::uint32_t currentModel=0,requestedModel=0,modelTransition=0;
};
// Recovered processor140596270: three trained mono models, per-model alignment
// and a sequential fade-out/switch/fade-in. Device adaptation and the module's
// parameter scheduling/wet-dry/bypass are separate, unqualified contracts.
void prepareAmpCombo(float internalSampleRate,const D30Controls&,const StarControls&,
    const LeadControls&,const std::array<float,3>& outputDecibels,unsigned model,
    unsigned leadPath,AmpComboState&) noexcept;
// Native selector, clamped[0,2] then floored by140595c60. Not normalized0..1.
void requestAmpComboModel(float nativeSelector,AmpComboState&) noexcept;
void processAmpComboBlock32(float* samples,AmpComboState&) noexcept;
}
