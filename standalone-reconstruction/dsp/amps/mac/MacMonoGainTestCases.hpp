#pragma once
#include "RecoveredMacMonoGain.hpp"
#include <array>
#include <cstdint>
#include <cstring>

// Fixed OWNED branch-domain corpus, no reference audio/fit/constructor seed.
namespace ownedMacMonoGain {
inline float value(std::uint32_t word) noexcept {float x;std::memcpy(&x,&word,4);return x;}
struct CaseSeed {float current,target,remaining;std::uint32_t audioOffsetFloats,stateOffsetFloats;};
inline std::array<CaseSeed,64> fixedCases() noexcept {
    std::array<CaseSeed,64> cases{};
    constexpr float pairs[][2]{{0,0},{1,1},{0,1},{1,0},{-1,1},{.25f,.9f}};
    constexpr float remains[]{-32,0,1,31,32,33,64,960};
    unsigned at=0;
    for(const auto& pair:pairs)for(float remaining:remains){
        cases[at]={pair[0],pair[1],remaining,at%4,at%2};++at;
    }
    for(std::uint32_t target:{0x3727c5abu,0x3727c5acu,0x3727c5adu,
                              0xb727c5abu,0xb727c5acu,0xb727c5adu}){
        cases[at]={0,value(target),64.f,at%4,at%2};++at;
    }
    cases[at]={0,value(0x80000000),32,at%4,at%2};++at;
    cases[at]={value(0x80000000),0,32,at%4,at%2};++at;
    for(std::uint32_t target:{1u,0x80000001u,0x007fffffu,0x00800000u}){
        cases[at]={0,value(target),64,at%4,at%2};++at;
    }
    cases[at]={1,-1,2400,at%4,at%2};++at;
    cases[at]={-1,1,4800,at%4,at%2};++at;
    cases[at]={0,1,.5f,at%4,at%2};++at;
    cases[at]={1,-1,32.5f,at%4,at%2};++at;
    return cases;
}
inline std::array<float,32> input(unsigned caseId,unsigned block) noexcept {
    std::array<float,32> samples{};std::uint32_t random=0x4d31c5a7u+caseId*7919u+block*104729u;
    const unsigned kind=(caseId+block)%4;
    for(unsigned i=0;i<32;++i){
        random=1664525u*random+1013904223u;
        if(kind==0)samples[i]=0.f;
        if(kind==1)samples[i]=i==0?.5f:0.f;
        if(kind==2)samples[i]=i&1?.125f:-.125f;
        if(kind==3)samples[i]=(float(random>>8)*0x1p-24f-.5f)*.5f;
    }
    return samples;
}
// A caller-owned state replacement at block2 exercises a variable ramp. This
// does NOT pretend to port the setter/scheduler: the leaf receives these exact
// explicit fields. Other blocks reuse its returned warm state.
inline void beforeBlock(unsigned caseId,unsigned block,reloaded::dsp::GainState& state) noexcept {
    if(block==2){state.target=caseId&1?-.5f:.125f;state.remainingSamples=64.f;}
}
} // namespace ownedMacMonoGain
