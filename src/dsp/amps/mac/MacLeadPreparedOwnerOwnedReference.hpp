#pragma once
// Test-only semantic composition of independently authored OWN A64 leaves.
// No production controller/conditioner/Active function is called here.
#include "RecoveredMacLeadPreparedOwner.hpp"
#include "MacStarParameterOwnedA64.hpp"
#include "MacMonoGainOwnedA64.hpp"
#include <bit>
#include <cstring>

extern "C" float ownedMacLeadTaperReference(float,const float*) noexcept;
extern "C" void ownedMacLeadSelectorReference(void*,float) noexcept;
extern "C" float ownedMacLeadPath0ControlCurveReference(float,const float*) noexcept;
extern "C" float ownedMacLeadPath1ControlCurveReference(float,const float*) noexcept;
extern "C" void ownedMacLeadPath0InputFrameReference(const float*,const float*,void*) noexcept;
extern "C" void ownedMacLeadPath1InputFrameReference(const float*,const float*,void*) noexcept;
extern "C" void ownedMacLeadPath0ConditionerReference(const float*,const void* const*,unsigned,unsigned) noexcept;
extern "C" void ownedMacLeadPath1FrontMathReference(const float*,const void* const*) noexcept;
extern "C" void ownedMacLeadPath1BackMathReference(const float*,const void* const*) noexcept;
extern "C" void ownedMacLeadPath0NetworkReference(const float*,float*,const void* const*,unsigned) noexcept;
extern "C" void ownedMacLeadPath1NetworkReference(const float*,float*,const void* const*,float) noexcept;
extern "C" int ownedMacGainLinearTarget(void*,float) noexcept;
extern "C" int ownedMacGainDecibels(void*,float) noexcept;
extern "C" int ownedMacGainPolarity(void*,float) noexcept;

namespace ownedPreparedLeadReference {
namespace amps=reloaded::dsp::amps;namespace mac=amps::mac;
using State=mac::LeadPreparedOwnerState;using Models=mac::LeadPreparedOwnerModels;
using Node=mac::StarParameter64;using Gain=reloaded::dsp::GainState;
using Audio=std::array<float,32>;
namespace routing {
#include "MacLeadOwnerControlSourceData.inc"
}
namespace controls0 {
#include "MacLeadPath0ControlSourceWords.inc"
}
namespace controls1 {
#include "MacLeadPath1ControlSourceWords.inc"
}
template<std::size_t N>std::array<float,N> values(const std::array<std::uint32_t,N>& words){
    std::array<float,N> p{};for(unsigned i=0;i<N;++i)p[i]=std::bit_cast<float>(words[i]);return p;
}
inline const auto taper=values(routing::sourceTaperWords);
inline const std::array<std::array<float,22>,3> curves0{
    values(controls0::frontSlot0Words),values(controls0::backSlot1Words),values(controls0::backSlot2Words)};
inline const std::array<std::array<float,22>,3> curves1{
    values(controls1::frontSlot0Words),values(controls1::backSlot1Words),values(controls1::backSlot2Words)};
inline bool tick(Node& n,float& value,bool force){return ownedStarReference::tick(&n,value,true,force?1u:0u);}
inline Node& inner(mac::LeadOwnerControlState& s,unsigned path,unsigned index){
    if(index<8)return s.front[path][index];if(index<12)return s.back[path][index-8];return s.audio[path][index-12];
}
inline void publicCurrent(State& s,unsigned id,float v){ownedStarReference::target(&s.controls.external[routing::sourcePublicDestinations[id-13]],v);}
inline void externalCurrent(State& state,unsigned slot,float value){
    auto& s=state.controls;
    if(slot==3){ownedMacLeadSelectorReference(&s.selector,value);return;}
    const auto k=routing::sourceExternalDestinations[slot];
    for(unsigned p=0;p<2;++p)ownedStarReference::target(&s.mono[p][k],slot==7?ownedMacLeadTaperReference(value,taper.data()):value);
    if(slot==6){float r;asm("frinta %s0,%s1":"=w"(r):"w"(value));ownedStarReference::target(&s.audio[2][0],r>0.f?-2.f:-5.f);}
}
inline void monoCurrent(State& s,unsigned path,unsigned slot,float value){
    for(auto index:routing::sourceMonoDestinations[slot])if(index!=255)ownedStarReference::target(&inner(s.controls,path,index),value);
}
template<unsigned Inputs,unsigned Layers>void condition0(const float* in,const amps::LeadStageModelData<Inputs,Layers>& m,amps::LeadNeuralState& s){
    const void* p[]{m.hyperWeights.data(),m.hyperBias.data(),s.hyperScratch.data(),s.features.data(),m.scaleMatrix.data(),m.offsetMatrix.data(),
        m.scaleBias.data(),m.offsetBias.data(),s.condition.targetScale.data(),s.condition.targetOffset.data()};
    ownedMacLeadPath0ConditionerReference(in,p,Inputs,Layers);
}
template<class Model>void condition1(const float* in,const Model& m,amps::LeadAlternateState& s,bool back){
    const void* p[]{m.hyperWeights.data(),m.hyperBias.data(),s.hyperScratch.data(),s.features.data(),m.scaleMatrix.data(),m.offsetMatrix.data(),
        m.scaleBias.data(),m.offsetBias.data(),s.recurrent.targetScale.data(),s.recurrent.targetBias.data()};
    if(back)ownedMacLeadPath1BackMathReference(in,p);else ownedMacLeadPath1FrontMathReference(in,p);
}
inline Gain& gain(State& s,unsigned path,unsigned slot){
    if(path==0)return slot?s.path0.polarityGain:s.path0.outputGain;
    if(path==1)return slot?s.path1.polarityGain:s.path1.outputGain;
    return slot?s.externalPolarityGain:s.externalOutputGain;
}
inline void audioCurrent(State& s,unsigned path,unsigned slot,float value){
    auto& g=gain(s,path,slot);const auto& t=s.audioTiming[path][slot];
    std::array<unsigned char,168> carrier{};const unsigned offset=slot?148:128;
    const float tuple[]{t.sampleRate,t.smoothingMilliseconds,g.current,g.target,g.remainingSamples};
    std::memcpy(carrier.data()+offset,tuple,20);
    if(slot)ownedMacGainPolarity(carrier.data(),value);else ownedMacGainDecibels(carrier.data(),value);
    std::memcpy(&g,carrier.data()+offset+8,12);
}
inline void frontCurrent(State& s,unsigned path,unsigned slot,float v){
    if(path==0){s.front0.raw[slot]=v;if(slot==0)s.front0.postGain=ownedMacLeadPath0ControlCurveReference(v,curves0[0].data());}
    else{s.front1.raw[slot]=v;if(slot==0)s.front1.postGain=ownedMacLeadPath1ControlCurveReference(v,curves1[0].data());}
}
inline void backCurrent(State& s,unsigned path,unsigned slot,float v){
    if(path==0){s.back0.raw[slot]=v;if(slot==1)s.back0.postGain=ownedMacLeadPath0ControlCurveReference(v,curves0[1].data());if(slot==2)s.back0.preGain=ownedMacLeadPath0ControlCurveReference(v,curves0[2].data());}
    else{s.back1.raw[slot]=v;if(slot==1)s.back1.postGain=ownedMacLeadPath1ControlCurveReference(v,curves1[1].data());if(slot==2)s.back1.preGain=ownedMacLeadPath1ControlCurveReference(v,curves1[2].data());}
}
inline void audio(State& s,unsigned path,bool force){
    for(unsigned i=0;i<2;++i){float v;if(tick(s.controls.audio[path][i],v,force))audioCurrent(s,path,i,v);}
}
inline void control(State& s,Models m,bool force){
    for(unsigned i=0;i<13;++i){float v;if(tick(s.controls.external[i],v,force))externalCurrent(s,i,v);}
    for(unsigned path=0;path<2;++path){
        for(unsigned i=0;i<12;++i){float v;if(tick(s.controls.mono[path][i],v,force))monoCurrent(s,path,i,v);}
        for(unsigned i=0;i<8;++i){float v;if(tick(s.controls.front[path][i],v,force))frontCurrent(s,path,i,v);}
        if(path==0){ownedMacLeadPath0InputFrameReference(s.front0.raw.data(),m.front0.embeddings.data(),&s.path0.frontFrame);condition0(s.path0.frontFrame.inputs.data(),m.front0,s.path0.front);}
        else{ownedMacLeadPath1InputFrameReference(s.front1.raw.data(),m.front1.embeddings.data(),&s.path1.frontFrame);condition1(s.path1.frontFrame.inputs.data(),m.front1,s.path1.front,false);}
        for(unsigned i=0;i<4;++i){float v;if(tick(s.controls.back[path][i],v,force))backCurrent(s,path,i,v);}
        if(path==0)condition0(s.back0.raw.data(),m.back0,s.path0.back);else condition1(s.back1.raw.data(),m.back1,s.path1.back,true);
        audio(s,path,force);
    }
    audio(s,2,force);
}
inline void network0(Audio& a,const amps::NetworkWeights& m,amps::LeadNeuralState& s,unsigned layers){
    auto& c=s.condition;const void* p[]{m.input.data(),m.recurrentFirst.data(),m.inputUpper.data(),m.recurrentUpper.data(),m.output.data(),m.biases.data(),&m.outputBias,
        c.targetScale.data(),c.targetOffset.data(),c.currentScale.data(),c.currentOffset.data(),s.recurrent.hidden.data(),s.recurrent.scratch.data()};
    ownedMacLeadPath0NetworkReference(a.data(),a.data(),p,layers);
}
inline void network1(Audio& a,const reloaded::dsp::drives::RecurrentWeights& m,amps::LeadAlternateState& s,mac::LeadPath1NetworkScratch& scratch){
    auto& c=s.recurrent;const void* p[]{m.input.data(),m.recurrentFirst.data(),m.inputHigher.data(),m.recurrentHigher.data(),m.output.data(),m.biases.data(),&m.outputBias,
        c.targetScale.data(),c.targetBias.data(),c.scale.data(),c.bias.data(),c.hidden.data(),scratch.data()};
    ownedMacLeadPath1NetworkReference(a.data(),a.data(),p,std::bit_cast<float>(std::uint32_t(0x3a83126f)));
}
inline void scale(Audio& a,float k){for(auto& v:a){float r;asm volatile("fmul %s0,%s1,%s2":"=w"(r):"w"(v),"w"(k));v=r;}}
inline void gainAudio(Audio& a,Gain& g){std::array<float,3> n{g.current,g.target,g.remainingSamples};ownedMacMonoGain::process(a.data(),n.data());g={n[0],n[1],n[2]};}
// Numeric composition with an EXPLICIT chosen body and already supplied input;
// no Source ring/selector/mix/path commit is replaced or inferred here.
inline void active(State& s,Models m,unsigned path,const Audio& input,Audio& a){
    a=input;
    if(path==0){scale(a,s.levels0.inputLinear);ownedMacLeadPath0InputFrameReference(s.front0.raw.data(),m.front0.embeddings.data(),&s.path0.frontFrame);
        condition0(s.path0.frontFrame.inputs.data(),m.front0,s.path0.front);network0(a,m.front0.network,s.path0.front,2);
        scale(a,s.front0.postGain);scale(a,s.back0.preGain);condition0(s.back0.raw.data(),m.back0,s.path0.back);network0(a,m.back0.network,s.path0.back,1);
        scale(a,s.back0.postGain);scale(a,s.levels0.outputLinear);gainAudio(a,s.path0.outputGain);gainAudio(a,s.path0.polarityGain);
    }else{scale(a,s.levels1.inputLinear);ownedMacLeadPath1InputFrameReference(s.front1.raw.data(),m.front1.embeddings.data(),&s.path1.frontFrame);
        condition1(s.path1.frontFrame.inputs.data(),m.front1,s.path1.front,false);network1(a,m.front1.network,s.path1.front,s.path1.frontScratch);
        scale(a,s.front1.postGain);scale(a,s.back1.preGain);condition1(s.back1.raw.data(),m.back1,s.path1.back,true);network1(a,m.back1.network,s.path1.back,s.path1.backScratch);
        scale(a,s.back1.postGain);scale(a,s.levels1.outputLinear);gainAudio(a,s.path1.outputGain);gainAudio(a,s.path1.polarityGain);
    }
    gainAudio(a,s.externalOutputGain);gainAudio(a,s.externalPolarityGain);
}
} // namespace ownedPreparedLeadReference
