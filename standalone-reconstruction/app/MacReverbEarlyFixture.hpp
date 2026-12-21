#pragma once
#include "MacReverbTestSupport.hpp"
#include "timefx/late/mac/RecoveredMacReverbEarlyProcessing.hpp"
#include "timefx/late/mac/RecoveredMacReverbEarlyArithmetic.hpp"

namespace early_test {
using namespace reverb_test;
using State=d::timefx::EarlyReflectionsState;
using Taps=d::timefx::StereoTap16;
constexpr unsigned capacity=16384;
constexpr std::array<unsigned,5> boundaries{{0,16352,16384,16367,16383}};
struct TapRecord {Block left{},right{};float gainL=0,gainR=0;};
struct Model {GuardedAudio out{};std::array<TapRecord,16> taps{};};
inline float mul(float a,float b)noexcept{float out;asm volatile("fmul %s0,%s1,%s2":"=w"(out):"w"(a),"w"(b));return out;}
inline float add(float a,float b)noexcept{float out;asm volatile("fadd %s0,%s1,%s2":"=w"(out):"w"(a),"w"(b));return out;}
inline float fused(float a,float b,float c)noexcept{float out;asm volatile("fmadd %s0,%s1,%s2,%s3":"=w"(out):"w"(a),"w"(b),"w"(c));return out;}
inline float marker(unsigned tap,bool right,unsigned frame)noexcept{return right?-float(tap+1)*.25f-float(frame)*0x1p-10f:float(tap+1)*.125f+float(frame)*0x1p-9f;}
inline unsigned advance(unsigned index){return index+32<=capacity?index+32:index+32-capacity;}
inline std::unique_ptr<State> fixture(unsigned phase){
    auto state=std::make_unique<State>();auto& p=state->predelay;auto& t=state->taps;
    p.sampleRate=48000.f;p.writeIndex=16367;p.pending=0;p.activeHead=0;p.delay={{7,47}};
    p.gains[0]={48000.f,100.f,.25f,.25f,0.f};p.gains[1]={48000.f,100.f,.5f,.5f,0.f};
    for(unsigned i=0;i<capacity;++i){p.ring[i]=.125f+float(i)*0x1p-18f;t.ringLeft[i]=.25f+float(i)*0x1p-18f;t.ringRight[i]=-.5f-float(i)*0x1p-19f;}
    t.writeLeft=boundaries[phase];t.writeRight=boundaries[(phase+2)%boundaries.size()];
    for(unsigned tap=0;tap<16;++tap){
        t.gainLeft[tap]=float(tap+1)*0x1p-5f;t.gainRight[tap]=-float(2*tap+3)*0x1p-6f;
        t.readLeft[tap]=boundaries[(tap+phase)%boundaries.size()];t.readRight[tap]=boundaries[(tap*3+phase+1)%boundaries.size()];
    }
    state->leftScratch.fill(3.5f);state->rightScratch.fill(-2.5f);return state;
}
inline void write(std::array<float,capacity>& ring,unsigned& index,const Block& input){
    const unsigned start=index;for(unsigned i=0;i<32;++i)ring[(start+i)%capacity]=input[i];index=advance(start);
}
inline Block read(const std::array<float,capacity>& ring,unsigned& index){
    Block out;const unsigned start=index;for(unsigned i=0;i<32;++i)out[i]=ring[(start+i)%capacity];index=advance(start);return out;
}
inline Model expected(State& state,const GuardedAudio& original,bool spy){
    Model model;model.out=original;
    for(unsigned i=0;i<32;++i)state.monoScratch[i]=mul(mul(add(original.left[i],original.right[i]),.5f),.25f);
    // Deliberate retained-OWN-policy dependency. This neither calls the new
    // candidate nor claims qualification of the native predelay/gain callee.
    d::timefx::processPredelayBlock32(state.monoScratch.data(),state.predelay);
    auto& taps=state.taps;write(taps.ringLeft,taps.writeLeft,state.monoScratch);write(taps.ringRight,taps.writeRight,state.monoScratch);
    state.leftScratch.fill(0.f);state.rightScratch.fill(0.f);
    for(unsigned tap=0;tap<16;++tap){
        auto& record=model.taps[tap];record.left=read(taps.ringLeft,taps.readLeft[tap]);record.right=read(taps.ringRight,taps.readRight[tap]);
        record.gainL=taps.gainLeft[tap];record.gainR=taps.gainRight[tap];
        for(unsigned i=0;i<32;++i){
            state.leftScratch[i]=spy?marker(tap,false,i):fused(record.left[i],record.gainL,state.leftScratch[i]);
            state.rightScratch[i]=spy?marker(tap,true,i):fused(record.right[i],record.gainR,state.rightScratch[i]);
        }
    }
    model.out.left=state.leftScratch;model.out.right=state.rightScratch;return model;
}
}
