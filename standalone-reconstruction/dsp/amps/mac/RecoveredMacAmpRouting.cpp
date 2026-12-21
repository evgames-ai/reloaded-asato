#include "RecoveredMacAmpRouting.hpp"
#include "RecoveredMacGainControls.hpp"
#include "RecoveredMacMonoGain.hpp"
#include <cmath>
#include <cstring>

namespace reloaded::dsp::amps::mac {
namespace {
constexpr float epsilon=0x1.4f8b58p-17f; //3727c5ac
bool valid(const MacAmpRoutingState& s) noexcept {
    if(s.currentModel>=3||s.requestedModel>=3||s.pending>1)return false;
    for(unsigned i=0;i<3;++i) {
        const auto& g=s.modelFade[i];const auto& t=s.fadeTiming[i];
        if(s.alignment[i].writeIndex>=128||!std::isfinite(g.current)
           ||!std::isfinite(g.target)||!std::isfinite(g.remainingSamples)
           ||!std::isfinite(t.sampleRate)||!std::isfinite(t.smoothingMilliseconds))return false;
        const float scaledRate=t.sampleRate*.001f;
        if(!std::isfinite(scaledRate)||!std::isfinite(scaledRate*t.smoothingMilliseconds))return false;
    }
    return true;
}
bool completed(const GainState& g) noexcept {
    return std::fabs(g.target-g.current)<=epsilon||g.remainingSamples<=0.f;
}
bool overlaps(const void* a,std::size_t an,const void* b,std::size_t bn) noexcept {
    const auto x=reinterpret_cast<std::uintptr_t>(a),y=reinterpret_cast<std::uintptr_t>(b);
    return x<=y?y-x<an:x-y<bn;
}
}

bool requestMacAmpModel(float selector,MacAmpRoutingState& s) noexcept {
    if(!std::isfinite(selector)||!valid(s))return false;
    const auto next=static_cast<unsigned>(std::floor(std::fmax(0.f,std::fmin(selector,2.f))));
    // Stage only the affected fields; rings and their payloads are untouched.
    auto gains=s.modelFade;auto current=s.currentModel;auto requested=s.requestedModel;
    auto pending=s.pending;
    if(pending) {
        if(current!=requested) {
            current=requested;
            if(setMacGainLinearTarget(gains[current],s.fadeTiming[current],1.f)
               ==GainControlUpdate::rejected)return false;
        }
        pending=0;
    }
    if(requested!=next) {
        requested=next;
        for(unsigned i=0;i<3;++i)if(i!=next)
            if(setMacGainLinearTarget(gains[i],s.fadeTiming[i],0.f)
               ==GainControlUpdate::rejected)return false;
        pending=1;
    }
    s.modelFade=gains;s.currentModel=current;s.requestedModel=requested;s.pending=pending;
    return true;
}

bool processMacAmpRoutingBlock32(float* samples,
    const std::array<MacAmpActiveBody32,3>& bodies,MacAmpRoutingState& s) noexcept {
    if(!samples||(reinterpret_cast<std::uintptr_t>(samples)&3u)
       ||overlaps(samples,128,&s,sizeof(s))||!valid(s))return false;
    for(const auto& body:bodies)if(!body.process)return false;
    for(unsigned i=0;i<32;++i)if(!std::isfinite(samples[i]))return false;
    std::array<std::array<float,32>,3> branches;
    for(unsigned model=0;model<3;++model) {
        std::memcpy(branches[model].data(),samples,128);
        processRingDelayBlock32(branches[model].data(),s.alignment[model]);
    }
    const auto& body=bodies[s.currentModel];
    body.process(branches[s.currentModel].data(),body.context);
    for(unsigned model=0;model<3;++model)
        processMonoGainBlock32(branches[model].data(),s.modelFade[model]);
    for(unsigned i=0;i<32;++i) {
        float sum=0.f;
        sum=sum+branches[0][i];sum=sum+branches[1][i];sum=sum+branches[2][i];
        samples[i]=sum;
    }
    if(s.currentModel!=s.requestedModel&&completed(s.modelFade[s.currentModel])) {
        s.currentModel=s.requestedModel;s.pending=0;
        (void)setMacGainLinearTarget(s.modelFade[s.currentModel],s.fadeTiming[s.currentModel],1.f);
    }
    return true;
}
} // namespace reloaded::dsp::amps::mac
