#include "RecoveredMacLeadColdOwner.hpp"
#include <cstring>

namespace reloaded::dsp::amps::mac {
namespace {
void word(float& value,std::uint32_t bits) noexcept {std::memcpy(&value,&bits,4);}
void node(StarParameter64& n,std::uint32_t mode,std::uint32_t value,std::uint32_t steps=0) noexcept {
    n.mode=mode;n.steps=steps;n.remaining=0;n.dirty=1;
    word(n.target,value);word(n.current,value);word(n.increment,0);
}
}
void seedLeadOwnerOperationalDefaults(LeadPreparedMixerState& state) noexcept {
    auto& s=state.owner;auto& c=s.controls;
    constexpr std::uint32_t half=0x3f000000u,one=0x3f800000u,third=0x3e99999au;
    constexpr std::uint32_t externalValues[]{third,half,half,0,one,one,0,half,half,half,half,half,0};
    for(unsigned i=0;i<13;++i)node(c.external[i],i>=3&&i<=6?2u:0u,externalValues[i],i==0?96u:0u);
    constexpr std::uint32_t monoValues[]{third,half,half,one,one,0,half,half,half,half,half,0};
    for(unsigned path=0;path<2;++path){
        for(unsigned i=0;i<12;++i)node(c.mono[path][i],i>=3&&i<=5?2u:0u,monoValues[i]);
        for(unsigned i=0;i<8;++i)node(c.front[path][i],i>=5?1u:0u,i<5?half:0u);
        for(auto& n:c.back[path])node(n,0,half);
    }
    for(unsigned path=0;path<3;++path){
        node(c.audio[path][0],0,0);node(c.audio[path][1],2,0);
        if(path<2)for(auto& n:c.audio[path])word(n.increment,0x80000000u);
        s.audioTiming[path][0]={48000.f,20.f};s.audioTiming[path][1]={48000.f,100.f};
    }
    word(c.external[2].target,0x3e800000u);word(c.external[2].increment,0xbe800000u);
    word(c.external[3].increment,0x80000000u);
    word(c.audio[2][0].target,0xc0a00000u);word(c.audio[2][0].increment,0xc0a00000u);
    s.front0.raw.fill(.5f);s.front1.raw.fill(.5f);
    for(unsigned i=5;i<8;++i){s.front0.raw[i]=0.f;s.front1.raw[i]=0.f;}
    s.back0.raw.fill(.5f);s.back1.raw.fill(.5f);
    s.front0.postGain=0.f;s.front1.postGain=0.f;
    s.back0.preGain=0.f;s.back0.postGain=0.f;s.back1.preGain=0.f;s.back1.postGain=0.f;
    word(s.levels0.inputLinear,0x3ee4b3b6u);word(s.levels0.outputLinear,0x40fe2f60u);
    word(s.levels1.inputLinear,0x3ecbd4b4u);word(s.levels1.outputLinear,0x40e28aecu);
    s.path0.outputGain={0.f,0.f,0.f};s.path0.polarityGain={0.f,0.f,0.f};
    s.path1.outputGain={0.f,0.f,0.f};s.path1.polarityGain={0.f,0.f,0.f};
    s.externalOutputGain={0.f,0.f,0.f};s.externalPolarityGain={0.f,0.f,0.f};
    auto& sel=c.selector;
    for(unsigned path=0;path<2;++path){sel.timing[path]={48000.f,50.f};sel.fade[path]={0.f,0.f,0.f};}
    sel.requested=0;sel.current=0;sel.pending=0;
    state.alignment.delaySamples=0;state.alignment.writeIndex=0;state.delayedBranch=0;
}
} // namespace reloaded::dsp::amps::mac
