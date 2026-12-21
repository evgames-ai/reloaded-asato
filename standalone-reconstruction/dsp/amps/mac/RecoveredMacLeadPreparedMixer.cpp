#include "RecoveredMacLeadPreparedMixer.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::amps::mac {
namespace {
struct Range{std::uintptr_t begin,end;};
bool range(const void* p,std::size_t n,Range& r) noexcept {
    const auto a=reinterpret_cast<std::uintptr_t>(p);
    if(!a||a>UINTPTR_MAX-n)return false;r={a,a+n};return true;
}
bool disjoint(const float* in,float* out,LeadPreparedOwnerModels m,
    const LeadPreparedMixerState& state,const LeadPreparedMixerWork& work) noexcept {
    if((reinterpret_cast<std::uintptr_t>(in)|reinterpret_cast<std::uintptr_t>(out))&3u)return false;
    std::array<Range,8> r{};
    if(!range(in,128,r[0])||!range(out,128,r[1])||!range(&state,sizeof(state),r[2])||!range(&work,sizeof(work),r[3])
       ||!range(&m.front0,sizeof(m.front0),r[4])||!range(&m.back0,sizeof(m.back0),r[5])
       ||!range(&m.front1,sizeof(m.front1),r[6])||!range(&m.back1,sizeof(m.back1),r[7]))return false;
    for(unsigned i=0;i<r.size();++i)for(unsigned j=i+1;j<r.size();++j){
        if(i==0&&j==1&&in==out)continue;
        if(r[i].begin<r[j].end&&r[j].begin<r[i].end)return false;
    }
    return true;
}
bool finite(const GainState& g) noexcept {return std::isfinite(g.current)&&std::isfinite(g.target)&&std::isfinite(g.remainingSamples);}
bool completed(const GainState& g) noexcept {
    constexpr float epsilon=0x1.4f8b58p-17f;
    return std::fabs(g.target-g.current)<=epsilon||g.remainingSamples<=0.f;
}
bool handoff(LeadPathSelectorControl& s) noexcept {
    unsigned incoming;
    if(s.current==0&&s.requested==1&&completed(s.fade[0]))incoming=1;
    else if(s.current==1&&s.requested==0&&completed(s.fade[1]))incoming=0;
    else return true;
    s.current=static_cast<std::int32_t>(incoming);s.pending=0;
    return setMacGainLinearTarget(s.fade[incoming],s.timing[incoming],1.f)!=GainControlUpdate::rejected;
}
}
bool processPreparedLeadMixerBlock32(const float* input,float* output,LeadPreparedOwnerModels models,
    LeadPreparedMixerState& state,LeadPreparedMixerWork& work) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    if(!disjoint(input,output,models,state,work)||state.delayedBranch>=2||state.alignment.writeIndex>=128)return false;
    const auto& selector=state.owner.controls.selector;
    if(!finite(selector.fade[0])||!finite(selector.fade[1])
       ||!finite(state.owner.externalOutputGain)||!finite(state.owner.externalPolarityGain))return false;
    for(unsigned i=0;i<32;++i)if(!std::isfinite(input[i]))return false;
    auto& s=work.staged;std::memcpy(&s,&state,sizeof s);
    for(auto& branch:work.branches)std::memcpy(branch.data(),input,128);
    processRingDelayBlock32(work.branches[s.delayedBranch].data(),s.alignment);
    for(const auto& branch:work.branches)for(float value:branch)if(!std::isfinite(value))return false;
    auto& owner=s.owner;auto& sel=owner.controls.selector;
    if(sel.current==0&&!processLeadPath0ActiveBlock32(work.branches[0].data(),work.branches[0].data(),
        owner.front0,owner.back0,owner.levels0,models.front0,models.back0,owner.path0))return false;
    // Source rereads current at16ad97c after path0 before testing path1.
    if(sel.current==1&&!processLeadPath1ActiveBlock32(work.branches[1].data(),work.branches[1].data(),
        owner.front1,owner.back1,owner.levels1,models.front1,models.back1,owner.path1))return false;
    processMonoGainBlock32(work.branches[0].data(),sel.fade[0]);
    processMonoGainBlock32(work.branches[1].data(),sel.fade[1]);
    for(unsigned i=0;i<32;++i)work.mixed[i]=work.branches[1][i]+work.branches[0][i];
    if(!handoff(sel))return false;
    processMonoGainBlock32(work.mixed.data(),owner.externalOutputGain);
    processMonoGainBlock32(work.mixed.data(),owner.externalPolarityGain);
    std::memcpy(&state,&s,sizeof state);std::memcpy(output,work.mixed.data(),128);
    return true;
}
} // namespace reloaded::dsp::amps::mac
