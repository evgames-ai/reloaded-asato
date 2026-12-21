#pragma once
// OWN test fixtures only. Not a production initializer or source lifecycle.
#include "RecoveredPreparedMixedAmp.hpp"
#include "RecoveredMacStarControlMapping.hpp"
#include "RecoveredMacStarActive.hpp"
#include "../RecoveredAmpPower.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace preparedMixedTest {
namespace pe=reloaded::dsp::amps;
namespace mac=pe::mac;
using reloaded::dsp::GainState;
using pe::StarModelData;
#include "../StarModelData.inc"
template<class T>bool same(const T& a,const T& b) noexcept {
    return std::memcmp(&a,&b,sizeof(T))==0;
}
template<class T>struct Guarded {
    std::array<std::uint8_t,64> before;
    T value;
    std::array<std::uint8_t,64> after;
    Guarded(){before.fill(0x6d);after.fill(0xa3);std::memset(&value,0,sizeof(value));}
    bool intact()const noexcept {
        for(auto v:before)if(v!=0x6d)return false;
        for(auto v:after)if(v!=0xa3)return false;return true;
    }
};
struct Fixture {
    Guarded<mac::PreparedMixedAmpState> state;
    Guarded<mac::PreparedMixedAmpWork> work;
    Guarded<std::array<float,32>> audio;
    bool intact()const noexcept{return state.intact()&&work.intact()&&audio.intact();}
};
inline void require(bool b){if(!b){std::fputs("OWN fixture precondition failed\n",stderr);std::abort();}}
inline mac::StarParameter64& node(mac::StarOwnerState& s,unsigned i) noexcept {
    if(i<8)return s.publicStar[i];i-=8;
    if(i<8)return s.mono[i];i-=8;
    if(i<7)return s.inner[i];return s.audio[i-7];
}
inline std::uint64_t hash(const void* data,std::size_t bytes) noexcept {
    auto* p=static_cast<const std::uint8_t*>(data);std::uint64_t h=1469598103934665603ull;
    for(std::size_t i=0;i<bytes;++i){h^=p[i];h*=1099511628211ull;}return h;
}
inline float random(std::uint32_t& word,float scale) noexcept {
    word=1664525u*word+1013904223u;return (float(word>>8)*0x1p-23f-1.f)*scale;
}
template<class Array>void fill(Array& a,std::uint32_t& word,float scale) noexcept {
    for(auto& f:a)f=random(word,scale);
}
template<class Neural>void warmNormal(Neural& n,std::uint32_t& word) noexcept {
    fill(n.condition.currentScale,word,.3f);fill(n.condition.currentOffset,word,.15f);
    fill(n.recurrent.hidden,word,.1f);fill(n.recurrent.scratch,word,.2f);
}
inline void warmAlternate(pe::LeadAlternateState& n,std::uint32_t& word) noexcept {
    fill(n.recurrent.scale,word,.3f);fill(n.recurrent.bias,word,.15f);fill(n.recurrent.hidden,word,.1f);
}
// Fully explicit OWN prepared state, using the existing PE prepare leaves only
// to populate their own model-dependent fields off the counted processing path.
// The Star side is assigned field-by-field; no Mac ctor/prepare is inferred.
inline void prepare(Fixture& f,unsigned selected,unsigned path,unsigned seed,bool warm=true){
    auto& s=f.state.value;std::memset(&s,0,sizeof(s));
    s.cleanControls={.41f,.63f,.22f,.37f};
    s.leadControls={.31f,.48f,1.f,0.f,.62f,.28f,.59f,.71f,.44f,.25f,1.f};
    pe::prepareD30Mono(48000,s.cleanControls,-1.5f,s.clean);
    pe::prepareLeadMono(48000,s.leadControls,-2.f,path,s.lead);
    auto& o=s.starOwner;
    for(unsigned i=0;i<25;++i){auto& n=node(o,i);
        n.declaredDefault=-.31f+float(i)*.01f;n.minimum=-float(i);n.maximum=float(i+1);n.skew=.7f;
        for(unsigned j=0;j<n.reserved14.size();++j)n.reserved14[j]=std::byte(31+i+j);
        for(unsigned j=0;j<n.ownerBytes.size();++j)n.ownerBytes[j]=std::byte(71+i+j);
        for(unsigned j=0;j<n.reserved2d.size();++j)n.reserved2d[j]=std::byte(113+i+j);
        n.increment=(float(i)+1.f)*-.0001f;
    }
    constexpr float physical[]{.53f,.34f,.39f,.61f,.27f,.66f,1.f,-3.f};
    for(unsigned i=0;i<8;++i){o.publicStar[i].current=o.publicStar[i].target=physical[i];
        o.mono[i].current=o.mono[i].target=physical[i];}
    o.publicStar[6].mode=o.mono[6].mode=1;o.mono[1].steps=96;o.audio[1].mode=2;
    require(mac::starGainTargetFromPhysical(physical[0],o.nativeCurrent[0]));
    o.nativeCurrent[1]=physical[2];o.nativeCurrent[2]=physical[3];o.nativeCurrent[3]=physical[4];
    o.nativeCurrent[4]=physical[5];o.nativeCurrent[5]=physical[1];o.nativeCurrent[6]=physical[6];
    for(unsigned i=0;i<7;++i)o.inner[i].current=o.inner[i].target=o.nativeCurrent[i];
    o.audio[0].current=o.audio[0].target=-3.f;o.audio[1].current=o.audio[1].target=0;
    mac::StarMasterLinear compensation;
    require(mac::macStarMasterLinearFromCurrent(o.nativeCurrent[5],compensation));o.compensationLinear=compensation.linearGain;
    o.outputTiming={48000,20};o.polarityTiming={48000,100};
    o.outputGain={.61f,.73f,384};o.polarityGain={.84f,1.f,640};
    require(mac::updateStarCondition(o.nativeCurrent,modelData,s.starNeural));
    const float values[]{s.cleanControls.volume,s.cleanControls.bass,s.cleanControls.cut,s.cleanControls.master,-1.5f,
        s.leadControls.master,s.leadControls.presence,s.leadControls.bright,s.leadControls.shift,
        s.leadControls.gain,s.leadControls.bass,s.leadControls.middle,s.leadControls.treble,s.leadControls.volume,-2.f,float(selected)};
    for(unsigned slot=0;slot<16;++slot){auto& n=s.otherPublic[slot];const unsigned id=slot<5?slot:slot+8;
        n.target=n.current=values[slot];n.increment=(float(slot)+1.f)*.0002f;
        n.mode=id==23?1u:(id==15||id==16?2u:0u);n.steps=id==3?256u:0u;}
    s.leadMaster.target=s.leadMaster.current=s.leadControls.master;s.leadMaster.steps=96;s.leadMaster.increment=-.0123f;
    s.router.currentModel=s.router.requestedModel=selected;s.router.pending=0;
    std::uint32_t word=0x81a72b93u+7919u*seed;
    for(unsigned i=0;i<3;++i){auto& ring=s.router.alignment[i];
        ring.writeIndex=(seed*13+i*29)%128;ring.delaySamples=13+i*31;
        if(warm)fill(ring.samples,word,.06f);
        s.router.fadeTiming[i]={48000,50};s.router.modelFade[i]={float(i==selected),float(i==selected),0};
    }
    s.lead.alignment.writeIndex=(seed*17+23)%128;s.lead.alignment.delaySamples=47;
    if(warm){
        warmNormal(s.clean.neural,word);warmNormal(s.starNeural,word);
        warmNormal(s.lead.front,word);warmNormal(s.lead.back,word);
        warmAlternate(s.lead.alternateFront,word);warmAlternate(s.lead.alternateBack,word);
        fill(s.lead.alignment.samples,word,.05f);
        s.clean.outputGain={.71f,.93f,448};s.clean.polarityGain={.83f,1,512};
        s.lead.outputGain[0]={.67f,.82f,352};s.lead.outputGain[1]={.56f,.79f,384};
        s.lead.polarityGain[0]={.75f,1,544};s.lead.polarityGain[1]={.82f,1,640};
        s.lead.shiftPolarity={.9f,1,352};
    }
    // Dormant clean ring may contain any object-representation payload. A real
    // invalid cursor + NaN floats prove that the driver never reads this field.
    s.clean.alignment.writeIndex=0xffffffffu;s.clean.alignment.delaySamples=0xfedcba98u;
    for(auto& v:s.clean.alignment.samples){const std::uint32_t bits=0x7fc12345u;std::memcpy(&v,&bits,4);}
    for(unsigned i=0;i<32;++i)f.audio.value[i]=random(word,.14f);
}
inline bool opaqueUnchanged(const mac::StarOwnerState& a,const mac::StarOwnerState& b){
    for(unsigned i=0;i<25;++i){
        const auto& x=node(const_cast<mac::StarOwnerState&>(a),i);
        const auto& y=node(const_cast<mac::StarOwnerState&>(b),i);
        if(std::memcmp(&x,&y,0x28)!=0||x.reserved2d!=y.reserved2d||x.steps!=y.steps)return false;
    }return true;
}
inline bool recurrenceSame(const pe::D30State& a,const pe::D30State& b){
    return same(a.recurrent,b.recurrent)&&same(a.condition.currentScale,b.condition.currentScale)
        &&same(a.condition.currentOffset,b.condition.currentOffset);
}
inline bool recurrenceSame(const pe::LeadNeuralState& a,const pe::LeadNeuralState& b){
    return same(a.recurrent,b.recurrent)&&same(a.condition.currentScale,b.condition.currentScale)
        &&same(a.condition.currentOffset,b.condition.currentOffset);
}
inline bool recurrenceSame(const pe::LeadAlternateState& a,const pe::LeadAlternateState& b){
    return same(a.recurrent.scale,b.recurrent.scale)&&same(a.recurrent.bias,b.recurrent.bias)
        &&same(a.recurrent.hidden,b.recurrent.hidden);
}
} // namespace preparedMixedTest
