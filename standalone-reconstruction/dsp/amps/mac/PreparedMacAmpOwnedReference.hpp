#pragma once
// Test-only orchestration. Public ticks use OWN A64; Lead cold/prepare/control/
// bodies use independent OWN tables/A64. D30/Star and outerRouter are explicitly
// shared, previously qualified leaves. This is not a new Original oracle.
#include "RecoveredPreparedMacAmp.hpp"
#include "MacLeadColdOwnerExpected.hpp"
#include "MacLeadPrepareEffectsOwnedReference.hpp"
#include "RecoveredMacD30ColdOwner.hpp"
#include "RecoveredMacD30Lifecycle.hpp"
#include "RecoveredMacD30Model.hpp"
#include "RecoveredMacStarLifecycle.hpp"
#include "RecoveredMacStarActive.hpp"
#include "RecoveredMacAmpRoutingLifecycle.hpp"
#include <cstdlib>

namespace ownedMacAmpTest {
namespace mac=reloaded::dsp::amps::mac;namespace pe=reloaded::dsp::amps;
namespace t=ownedLeadMixerTests;namespace leadRef=t::ref;namespace prep=ownedLeadPrepareReference;
using State=mac::PreparedMacAmpState;using Work=mac::PreparedMacAmpWork;using Values=mac::PreparedMacAmpPhysical24;
using Audio=std::array<float,32>;
namespace starData {
using pe::StarModelData;
#include "../StarModelData.inc"
}
struct Models {
    pe::StarModelData star; t::Models lead;
    mac::PreparedMacAmpModels view()const{return {star,lead.view()};}
};
inline void require(bool b){if(!b)std::abort();}
inline Values values(unsigned selected,unsigned seed){return {{.41f,.63f,.22f,.37f,-1.5f,
    .53f,.34f,.39f,.61f,.27f,.66f,float(seed%3),-3.f,.31f,.48f,1.f,0.f,.62f,.28f,.59f,.71f,.44f,-2.f,float(selected)}};}
inline mac::StarParameter64& publicNode(State& s,unsigned id){return id<5?s.d30Owner.publicD30[id]:id<13?s.starOwner.publicStar[id-5]:s.otherPublic[id-13];}
inline void events(State& s,const Values& v){for(unsigned id=0;id<24;++id)ownedStarReference::target(&publicNode(s,id),v[id]);}
inline void fresh(State& s){
    std::memset(&s.d30Neural,0,sizeof s.d30Neural);std::memset(&s.starNeural,0,sizeof s.starNeural);
    std::memset(&s.lead.owner.path0,0,sizeof s.lead.owner.path0);std::memset(&s.lead.owner.path1,0,sizeof s.lead.owner.path1);
    mac::seedD30OwnerOperationalDefaults(s.d30Owner);mac::seedStarOwnerOperationalDefaults(s.starOwner);
    ownedLeadColdExpected::seed(s.lead);mac::seedMacAmpRoutingOperationalFields(s.router);
    constexpr unsigned modes[]{0,0,2,2,0,0,0,0,0,0,1};
    constexpr std::uint32_t words[]{0x3e99999a,0x3f000000,0x3f800000,0,0x3f000000,0x3f000000,0x3f000000,0x3f000000,0x3f000000,0,0};
    for(unsigned i=0;i<11;++i){auto* b=reinterpret_cast<unsigned char*>(&s.otherPublic[i]);
        const std::uint32_t zero=0;std::memcpy(b,&modes[i],4);std::memcpy(b+40,&words[i],4);b[44]=1;
        std::memcpy(b+48,&zero,4);std::memcpy(b+52,&zero,4);std::memcpy(b+56,&zero,4);std::memcpy(b+60,&words[i],4);}
}
inline void publicPass(State& s,bool force){
    for(unsigned id=0;id<24;++id){float v;if(!ownedStarReference::tick(&publicNode(s,id),v,true,force?1:0))continue;
        if(id<5)ownedStarReference::target(&s.d30Owner.mono[id],v);
        else if(id<13)ownedStarReference::target(&s.starOwner.mono[id-5],v);
        else if(id<23)leadRef::publicCurrent(s.lead.owner,id,v);
        else require(mac::requestMacAmpModel(v,s.router));
    }
}
inline void downstream(State& s,const Models& m,bool force){
    if(force){require(mac::forceOwnerMono5(s.d30Owner));require(mac::forceOwnerInner4(s.d30Owner,mac::macD30ModelData(),s.d30Neural));require(mac::forceOwnerOutputPolarity2(s.d30Owner));
        require(mac::forceOwnerMono8(s.starOwner));require(mac::forceOwnerInner7(s.starOwner,m.star,s.starNeural));require(mac::forceOwnerOutputPolarity2(s.starOwner));}
    else {require(mac::advanceOwnerDownstream32(s.d30Owner,mac::macD30ModelData(),s.d30Neural));require(mac::advanceOwnerDownstream32(s.starOwner,m.star,s.starNeural));}
    leadRef::control(s.lead.owner,m.lead.view(),force);
}
inline void lifecycle(State& s,const Models& m,bool isFresh,const Values* v=nullptr,unsigned wrong=0){
    if(isFresh)fresh(s);if(v)events(s,*v);
    require(mac::applyD30NeuralPrepareEffect(s.d30Owner.nativeCurrent.data(),mac::macD30ModelData(),s.d30Neural));require(mac::snapD30GainsFromExistingNodeTargets(s.d30Owner,48000.f));
    require(mac::applyStarNeuralPrepareEffect(s.starOwner.nativeCurrent.data(),m.star,s.starNeural));require(mac::snapStarGainsFromExistingNodeTargets(s.starOwner,48000.f));
    if(wrong!=1){prep::prepare(48000.f,m.lead,s.lead);prep::external(48000.f,s.lead);}
    if(wrong!=2)require(mac::snapMacAmpRoutingForPrepare(s.router,48000.f));
    publicPass(s,true);
    if(wrong==2)require(mac::snapMacAmpRoutingForPrepare(s.router,48000.f));
    downstream(s,m,true);
    if(wrong==1){prep::prepare(48000.f,m.lead,s.lead);prep::external(48000.f,s.lead);}
}
struct Body {State* state;const Models* models;unsigned calls[3]{};};
inline void d30(float* a,void* raw)noexcept {auto& b=*static_cast<Body*>(raw);++b.calls[0];auto& s=*b.state;auto& o=s.d30Owner;
    require(mac::processD30ActiveBlock32(a,a,o.nativeCurrent,o.levels,mac::macD30ModelData(),s.d30Neural,o.outputGain,o.polarityGain));}
inline void star(float* a,void* raw)noexcept {auto& b=*static_cast<Body*>(raw);++b.calls[1];auto& s=*b.state;auto& o=s.starOwner;
    require(mac::processStarActiveBlock32(a,a,o.nativeCurrent,o.compensationLinear,b.models->star,s.starNeural,o.outputGain,o.polarityGain));}
inline void lead(float* a,void* raw)noexcept {auto& b=*static_cast<Body*>(raw);++b.calls[2];Audio in{},out{};std::memcpy(in.data(),a,128);
    t::reference(b.state->lead,b.models->lead,in,out);std::memcpy(a,out.data(),128);}
inline std::array<unsigned,3> process(Audio& a,State& s,const Models& m){
    publicPass(s,false);downstream(s,m,false);Body b{&s,&m};
    const std::array<mac::MacAmpActiveBody32,3> bodies{{{d30,&b},{star,&b},{lead,&b}}};
    require(mac::processMacAmpRoutingBlock32(a.data(),bodies,s.router));return {b.calls[0],b.calls[1],b.calls[2]};
}
} // namespace ownedMacAmpTest
