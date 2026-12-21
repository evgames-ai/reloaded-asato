#include "RecoveredLateNetworkB.hpp"
#include <algorithm>

namespace reloaded::dsp::timefx::late {
namespace {
using Block=std::array<float,32>;
void tap(float* out,LateRing& ring,unsigned delay,bool subtract) noexcept {
    Block value;readLateRingBlock32(value.data(),ring,delay);
    for(unsigned i=0;i<32;++i){const float product=.6f*value[i];out[i]=subtract?out[i]-product:product+out[i];}
}
void allpass(Block& audio,LateRing& ring,unsigned delay,float coefficient) noexcept {
    Block delayed,write;readLateRingBlock32(delayed.data(),ring,delay);
    for(unsigned i=0;i<32;++i)write[i]=-(coefficient*delayed[i])+audio[i];
    writeLateRingBlock32(ring,write.data());
    for(unsigned i=0;i<32;++i)audio[i]=coefficient*write[i]+delayed[i];
}
void modAllpass(Block& out,const Block& input,LateRing& ring,unsigned delay,
    float previous,float next,float coefficient) noexcept {
    Block write;readModulatedLateRingBlock32(out.data(),ring,delay,previous,next);
    for(unsigned i=0;i<32;++i)write[i]=-(coefficient*out[i])+input[i];
    writeLateRingBlock32(ring,write.data());
    for(unsigned i=0;i<32;++i)out[i]=coefficient*write[i]+out[i];
}
void filter(Block& audio,LateFilter& state) noexcept {
    processLateFilterBlock32(audio.data(),state);
    for(auto& x:audio)x=state.scale*x;
}
}
void processLateNetworkBBlock32(float* left,float* right,const float* mono,
    LateNetworkBState& s) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    std::fill_n(left,32,0.0f);std::fill_n(right,32,0.0f);
    const float x=s.oscillatorX-s.oscillatorIncrement*s.oscillatorY;
    const float y=x*s.oscillatorIncrement+s.oscillatorY;
    s.oscillatorX=x;s.oscillatorY=y;
    const float scale=static_cast<float>(s.modulationScale);
    const std::array<float,2> next{scale*x,y*scale};
    constexpr unsigned leftRing[]{10,10,12,9,11,7,8};
    constexpr unsigned leftDelay[]{0x1ad,0x129f,0xc93,0xc8a,0x6b7,0x12e,0xc0d};
    constexpr unsigned rightRing[]{9,9,11,10,12,7,8};
    constexpr unsigned rightDelay[]{0x239,0x16d9,0x10d7,0xd4d,0xc3,0x21c,0x7bd};
    for(unsigned j=0;j<7;++j)tap(left,s.rings[leftRing[j]],leftDelay[j],j>=3);
    for(unsigned j=0;j<7;++j)tap(right,s.rings[rightRing[j]],rightDelay[j],j>=3);
    Block diffuse;
    for(unsigned i=0;i<32;++i)diffuse[i]=(mono[i]+0.0f)+mono[i];
    allpass(diffuse,s.rings[1],0xe5,s.inputDiffusion1);
    allpass(diffuse,s.rings[2],0xad,s.inputDiffusion1);
    allpass(diffuse,s.rings[3],0x263,s.inputDiffusion2);
    allpass(diffuse,s.rings[4],0x1bf,s.inputDiffusion2);
    Block branchA,branchB;
    readLateRingBlock32(branchA.data(),s.rings[11],6000);
    readLateRingBlock32(branchB.data(),s.rings[12],0x13ed);
    for(unsigned i=0;i<32;++i){branchA[i]=s.feedback*branchA[i]+diffuse[i];branchB[i]=s.feedback*branchB[i]+diffuse[i];}
    Block modA,modB;
    modAllpass(modA,branchB,s.rings[5],0x43c,s.previousModulation[0],next[0],s.modulatedDiffusion);
    modAllpass(modB,branchA,s.rings[6],0x5b8,s.previousModulation[1],next[1],s.modulatedDiffusion);
    readLateRingBlock32(branchA.data(),s.rings[9],0x1c0e);
    readLateRingBlock32(branchB.data(),s.rings[10],0x1a91);
    writeLateRingBlock32(s.rings[9],modA.data());writeLateRingBlock32(s.rings[10],modB.data());
    filter(branchA,s.filters[0]);filter(branchB,s.filters[1]);
    filter(branchA,s.filters[2]);filter(branchB,s.filters[3]);
    for(unsigned i=0;i<32;++i){branchA[i]=s.feedback*branchA[i];branchB[i]=s.feedback*branchB[i];}
    allpass(branchA,s.rings[7],0xb57,s.tankDiffusion);
    allpass(branchB,s.rings[8],0x10bc,s.tankDiffusion);
    writeLateRingBlock32(s.rings[11],branchA.data());writeLateRingBlock32(s.rings[12],branchB.data());
    s.previousModulation=next;
}
} // namespace reloaded::dsp::timefx::late
