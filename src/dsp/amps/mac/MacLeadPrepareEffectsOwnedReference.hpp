#pragma once
// Test-only composition of independently authored OWN arithmetic. No production
// prepare/conditioner/Active/mixer is called to construct expected results.
#include "MacLeadPreparedMixerTestCases.hpp"
#include <cstring>

extern "C" void ownedMacLeadPath0ProjectionResetReference(const void* const*,unsigned) noexcept;
extern "C" void ownedMacLeadPath1ProjectionResetReference(const void* const*) noexcept;
extern "C" void ownedMacLeadPrepareGainReference(void*,float,float) noexcept;
extern "C" float ownedMacLeadPrepareDecibelsReference(float) noexcept;
extern "C" float ownedMacLeadPreparePolarityReference(float) noexcept;

namespace ownedLeadPrepareReference {
namespace t=ownedLeadMixerTests;namespace ref=t::ref;namespace mac=t::mac;
using t::State;using t::Models;
template<class Model>void reset0(const Model& m,t::amps::LeadNeuralState& s,unsigned layers){
    std::memset(s.recurrent.hidden.data(),0,layers*64);
    auto& c=s.condition;
    const void* table[]{m.scaleMatrix.data(),m.offsetMatrix.data(),m.scaleBias.data(),m.offsetBias.data(),
        c.targetScale.data(),c.targetOffset.data(),c.currentScale.data(),c.currentOffset.data()};
    ownedMacLeadPath0ProjectionResetReference(table,layers);
}
template<class Model>void reset1(const Model& m,t::amps::LeadAlternateState& s){
    std::memset(s.recurrent.hidden.data(),0,96);auto& c=s.recurrent;
    const void* table[]{m.scaleMatrix.data(),m.offsetMatrix.data(),m.scaleBias.data(),m.offsetBias.data(),
        c.targetScale.data(),c.targetBias.data(),c.scale.data(),c.bias.data()};
    ownedMacLeadPath1ProjectionResetReference(table);
}
inline void snap(float fs,float desired,reloaded::dsp::GainTiming& time,reloaded::dsp::GainState& gain){
    std::array<unsigned char,20> tuple{};
    std::memcpy(tuple.data(),&time,8);std::memcpy(tuple.data()+8,&gain,12);
    ownedMacLeadPrepareGainReference(tuple.data(),desired,fs);
    std::memcpy(&time,tuple.data(),8);std::memcpy(&gain,tuple.data()+8,12);
}
inline void audio(float fs,State& state,unsigned path){
    auto& s=state.owner;
    const float output=ownedMacLeadPrepareDecibelsReference(s.controls.audio[path][0].target);
    const float polarity=ownedMacLeadPreparePolarityReference(s.controls.audio[path][1].target);
    snap(fs,output,s.audioTiming[path][0],ref::gain(s,path,0));
    snap(fs,polarity,s.audioTiming[path][1],ref::gain(s,path,1));
}
inline void prepare(float fs,const Models& m,State& state){
    auto& s=state.owner;
    reset0(m.front0,s.path0.front,2);
    ownedMacLeadPath0InputFrameReference(s.front0.raw.data(),m.front0.embeddings.data(),&s.path0.frontFrame);
    ref::condition0(s.path0.frontFrame.inputs.data(),m.front0,s.path0.front);
    reset0(m.back0,s.path0.back,1);ref::condition0(s.back0.raw.data(),m.back0,s.path0.back);
    audio(fs,state,0);
    reset1(m.front1,s.path1.front);
    ownedMacLeadPath1InputFrameReference(s.front1.raw.data(),m.front1.embeddings.data(),&s.path1.frontFrame);
    ref::condition1(s.path1.frontFrame.inputs.data(),m.front1,s.path1.front,false);
    reset1(m.back1,s.path1.back);ref::condition1(s.back1.raw.data(),m.back1,s.path1.back,true);
    audio(fs,state,1);
    auto& selector=s.controls.selector;selector.current=selector.requested;
    snap(fs,selector.requested==0?1.f:0.f,selector.timing[0],selector.fade[0]);
    snap(fs,selector.requested==1?1.f:0.f,selector.timing[1],selector.fade[1]);
    for(auto& cell:state.alignment.samples)cell=0.f;
}
inline void external(float fs,State& state){audio(fs,state,2);}
} // namespace ownedLeadPrepareReference
