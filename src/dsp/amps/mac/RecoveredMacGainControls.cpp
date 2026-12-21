#include "RecoveredMacGainControls.hpp"
#include "RecoveredMacStarCurrentMaster.hpp"
#include <cmath>

namespace reloaded::dsp::amps::mac {
namespace {
bool scheduledRemaining(const GainTiming& timing,float& result) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    if(!std::isfinite(timing.sampleRate)
       ||!std::isfinite(timing.smoothingMilliseconds))return false;
    const float scaledRate=timing.sampleRate*.001f; //3a83126f
    const float samples=scaledRate*timing.smoothingMilliseconds;
    if(!std::isfinite(scaledRate)||!std::isfinite(samples))return false;
    const float whole=std::floor(samples); //FRINTM, not truncation
    const float remainder=std::fmod(whole,32.f);
    const float upper=whole+32.f;
    const float selected=remainder<16.f?whole:upper;
    const float delta=selected-remainder;
    const float rounded=std::round(delta); //FRINTA
    if(!std::isfinite(rounded))return false;
    result=rounded;
    return true;
}
} // namespace

GainControlUpdate setMacGainLinearTarget(GainState& state,const GainTiming& timing,
                                        float target) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    if(!std::isfinite(target)||!std::isfinite(state.target))
        return GainControlUpdate::rejected;
    const float difference=state.target-target;
    if(!std::isfinite(difference))return GainControlUpdate::rejected;
    constexpr float epsilon=0x1.4f8b58p-17f; //3727c5ac
    if(!(std::fabs(difference)>epsilon))return GainControlUpdate::unchanged;
    float remaining;
    if(!scheduledRemaining(timing,remaining))return GainControlUpdate::rejected;
    state.target=target;
    state.remainingSamples=remaining;
    return GainControlUpdate::updated;
}

bool macLinearGainFromDecibels(float decibels,float& linearGain) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    if(!std::isfinite(decibels))return false;
    const float exponent=decibels*.05f; //3d4ccccd
    const float result=::__exp10f(exponent);
    if(!std::isfinite(result))return false;
    linearGain=result;
    return true;
}

GainControlUpdate setMacGainDecibels(GainState& state,const GainTiming& timing,
                                   float decibels) noexcept {
    float target;
    if(!macLinearGainFromDecibels(decibels,target))return GainControlUpdate::rejected;
    return setMacGainLinearTarget(state,timing,target);
}

GainControlUpdate setMacGainPolarity(GainState& state,const GainTiming& timing,
                                   float value) noexcept {
    if(!std::isfinite(value))return GainControlUpdate::rejected;
    const float rounded=std::round(value); //FRINTA independently of FPCR.RMode
    const float target=rounded>0.f?-1.f:1.f;
    return setMacGainLinearTarget(state,timing,target);
}

bool macStarMasterLinearFromCurrent(float current,StarMasterLinear& output) noexcept {
    StarMasterCurrent curve;
    if(!starMasterFromFiniteCurrent(current,curve))return false;
    float linear;
    if(!macLinearGainFromDecibels(curve.compensationDecibels,linear))return false;
    output.nativeCurrent=curve.nativeCurrent;
    output.compensationDecibels=curve.compensationDecibels;
    output.linearGain=linear;
    return true;
}
} // namespace reloaded::dsp::amps::mac
