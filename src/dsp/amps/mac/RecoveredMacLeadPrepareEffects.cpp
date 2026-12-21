#include "RecoveredMacLeadPrepareEffects.hpp"
#include "RecoveredMacLeadPath0ProjectionReset.hpp"
#include "RecoveredMacLeadPath1ProjectionReset.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace reloaded::dsp::amps::mac {
namespace {
struct Range {std::uintptr_t begin,end;};
bool range(const void* p,std::size_t bytes,Range& r) noexcept {
    const auto begin=reinterpret_cast<std::uintptr_t>(p);
    if(!begin||begin>UINTPTR_MAX-bytes)return false;
    r={begin,begin+bytes};return true;
}
bool disjoint(const LeadPreparedMixerState& s,const LeadPreparedMixerWork& w,
    const LeadPreparedOwnerModels* models) noexcept {
    std::array<Range,6> spans{};unsigned count=2;
    if(!range(&s,sizeof(s),spans[0])||!range(&w,sizeof(w),spans[1]))return false;
    if(models){const auto& m=*models;count=6;
        if(!range(&m.front0,sizeof(m.front0),spans[2])||!range(&m.back0,sizeof(m.back0),spans[3])
           ||!range(&m.front1,sizeof(m.front1),spans[4])||!range(&m.back1,sizeof(m.back1),spans[5]))return false;
    }
    for(unsigned i=0;i<count;++i)for(unsigned j=i+1;j<count;++j)
        if(spans[i].begin<spans[j].end&&spans[j].begin<spans[i].end)return false;
    return true;
}
bool zeroBias(LeadPreparedOwnerModels m) noexcept {
    return std::bit_cast<std::uint32_t>(m.front0.network.outputBias)==0
        &&std::bit_cast<std::uint32_t>(m.back0.network.outputBias)==0
        &&std::bit_cast<std::uint32_t>(m.front1.network.outputBias)==0
        &&std::bit_cast<std::uint32_t>(m.back1.network.outputBias)==0;
}
bool snap(float desired,float sampleRate,GainTiming& timing,GainState& gain) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    if(!std::isfinite(desired)||!std::isfinite(gain.target))return false;
    const float difference=gain.target-desired;
    if(!std::isfinite(difference))return false;
    constexpr float epsilon=0x1.4f8b58p-17f;
    const auto selected=std::bit_cast<std::uint32_t>(std::fabs(difference)>epsilon?desired:gain.target);
    timing.sampleRate=sampleRate;
    std::memcpy(&gain.target,&selected,4);std::memcpy(&gain.current,&selected,4);
    gain.remainingSamples=0.f;
    return true;
}
bool audio(float sampleRate,LeadPreparedOwnerState& s,unsigned path) noexcept {
    const auto& nodes=s.controls.audio[path];
    const float db=nodes[0].target,polarity=nodes[1].target;
    float desired;
    if(!std::isfinite(db)||!std::isfinite(polarity)||!macLinearGainFromDecibels(db,desired))return false;
    const float sign=std::round(polarity)>0.f?-1.f:1.f;
    GainState* output=path==0?&s.path0.outputGain:path==1?&s.path1.outputGain:&s.externalOutputGain;
    GainState* phase=path==0?&s.path0.polarityGain:path==1?&s.path1.polarityGain:&s.externalPolarityGain;
    return snap(desired,sampleRate,s.audioTiming[path][0],*output)
        &&snap(sign,sampleRate,s.audioTiming[path][1],*phase);
}
}
bool applyLeadPrepareEffect(float sampleRate,LeadPreparedOwnerModels models,
    LeadPreparedMixerState& state,LeadPreparedMixerWork& work) noexcept {
    if(!disjoint(state,work,&models)||!std::isfinite(sampleRate)||!zeroBias(models))return false;
    auto& staged=work.staged;std::memcpy(&staged,&state,sizeof state);auto& s=staged.owner;
    std::fill_n(s.path0.front.recurrent.hidden.begin(),32,0.f);
    resetLeadPath0FrontProjection(models.front0,s.path0.front.condition);
    if(!assembleLeadPath0FrontInputs(s.front0,models.front0,s.path0.frontFrame)
       ||!updateLeadPath0FrontCondition(s.path0.frontFrame.inputs,models.front0,s.path0.front))return false;
    std::fill_n(s.path0.back.recurrent.hidden.begin(),16,0.f);
    resetLeadPath0BackProjection(models.back0,s.path0.back.condition);
    if(!updateLeadPath0BackCondition(s.back0.raw,models.back0,s.path0.back)||!audio(sampleRate,s,0))return false;
    s.path1.front.recurrent.hidden.fill(0.f);
    resetLeadPath1Projection(leadPath1Projection(models.front1),s.path1.front.recurrent);
    if(!assembleLeadPath1FrontInputs(s.front1,models.front1,s.path1.frontFrame)
       ||!updateLeadPath1FrontCondition(s.path1.frontFrame.inputs,models.front1,s.path1.front))return false;
    s.path1.back.recurrent.hidden.fill(0.f);
    resetLeadPath1Projection(leadPath1Projection(models.back1),s.path1.back.recurrent);
    if(!updateLeadPath1BackCondition(s.back1.raw,models.back1,s.path1.back)||!audio(sampleRate,s,1))return false;
    auto& selector=s.controls.selector;selector.current=selector.requested;
    for(unsigned path=0;path<2;++path)
        if(!snap(selector.requested==static_cast<std::int32_t>(path)?1.f:0.f,sampleRate,
                 selector.timing[path],selector.fade[path]))return false;
    std::memset(staged.alignment.samples.data(),0,512);
    std::memcpy(&state,&staged,sizeof state);return true;
}
bool snapLeadExternalGainsForPrepare(float sampleRate,
    LeadPreparedMixerState& state,LeadPreparedMixerWork& work) noexcept {
    if(!disjoint(state,work,nullptr)||!std::isfinite(sampleRate))return false;
    std::memcpy(&work.staged,&state,sizeof state);
    if(!audio(sampleRate,work.staged.owner,2))return false;
    std::memcpy(&state,&work.staged,sizeof state);return true;
}
} // namespace reloaded::dsp::amps::mac
