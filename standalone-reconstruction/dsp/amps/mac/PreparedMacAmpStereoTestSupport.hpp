#pragma once
#include "RecoveredPreparedMacAmpPairControl.hpp"
#include "PreparedMacAmpOwnedReference.hpp"
#include <CommonCrypto/CommonDigest.h>

namespace ownedMacAmpStereoTest {
namespace q=ownedMacAmpTest;namespace mac=q::mac;
using q::State;using q::Work;using q::Models;using q::Values;using q::Audio;
using States=mac::PreparedMacAmpStatePair;using StereoWork=mac::PreparedMacAmpStereoWork;
using Cache=mac::PreparedMacAmpPairControlCache;using StereoAudio=std::array<Audio,2>;
template<class T>bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof a)==0;}
template<class T>auto bytes(const T& value){std::array<unsigned char,sizeof(T)> b{};std::memcpy(b.data(),&value,sizeof value);return b;}
template<class T>auto digest(const T& value){std::array<unsigned char,32>d{};CC_SHA256(&value,sizeof value,d.data());return d;}
template<class T>struct Guarded {std::array<unsigned char,64>before{};T value{};std::array<unsigned char,64>after{};
    Guarded(){before.fill(0x39);after.fill(0x72);}bool intact()const{for(auto b:before)if(b!=0x39)return false;for(auto b:after)if(b!=0x72)return false;return true;}};
struct Fixture {
    Guarded<States> state;Guarded<StereoWork> work;Guarded<Cache> cache;Guarded<StereoAudio> audio;
    States expected{},saved{};std::array<Work,2> referenceWork{};StereoAudio referenceAudio{};
    bool intact()const{return state.intact()&&work.intact()&&cache.intact()&&audio.intact();}
};
inline void prepareMono(State& s,Work& w,const Models& m,unsigned model,unsigned path,unsigned seed){
    std::memset(&s,0xa5,sizeof s);auto v=q::values(model,seed);
    q::require(mac::applyFreshPreparedMacAmpLifecycle(v,m.view(),s,w));
    if(path){q::require(mac::setStarParameter64Target(s.lead.owner.controls.external[3],1.f));q::require(mac::deliverLeadExternalCurrent(3,1.f,s.lead.owner.controls));}
    q::require(mac::applyWarmPreparedMacAmpLifecycle(m.view(),s,w));
    // Explicit OWN prepared fixture variations; no Source stereo lifecycle
    // policy or extra public selector is inferred from these assignments.
    for(unsigned i=0;i<3;++i){auto& r=s.router.alignment[i];r.writeIndex=(seed*17+i*29)%128;r.delaySamples=17+i*47;
        for(unsigned k=0;k<128;++k)r.samples[k]=q::t::sample(k,seed+i);}
    s.lead.alignment.writeIndex=(seed*31)%128;s.lead.alignment.delaySamples=41;s.lead.delayedBranch=seed&1u;
    for(unsigned k=0;k<128;++k)s.lead.alignment.samples[k]=q::t::sample(k,seed+19);
}
inline void prepare(Fixture& f,const Models& m,unsigned left,unsigned right,unsigned lp,unsigned rp,unsigned seed){
    prepareMono(f.state.value[0],f.work.value.mono[0],m,left,lp,seed);
    prepareMono(f.state.value[1],f.work.value.mono[1],m,right,rp,seed+37);
    f.expected=f.state.value;
}
inline void fillAudio(Fixture& f,unsigned block){for(unsigned ch=0;ch<2;++ch)f.audio.value[ch]=q::t::input(block+ch*23);f.referenceAudio=f.audio.value;}
inline std::array<unsigned char,2048> audioScratch(const StereoWork& w){
    std::array<unsigned char,2048>b{};unsigned at=0;
    auto take=[&](const auto& a){std::memcpy(b.data()+at,&a,sizeof a);at+=sizeof a;};
    take(w.audio);for(const auto& m:w.mono){take(m.audio);take(m.branches);take(m.leadAudio.branches);take(m.leadAudio.mixed);}
    q::require(at==b.size());return b;
}
inline void poisonAudio(StereoWork& w,unsigned seed){
    auto fill=[&](auto& a){auto*p=reinterpret_cast<unsigned char*>(&a);for(unsigned i=0;i<sizeof a;++i)p[i]=(seed+i*73u)&255u;};
    fill(w.audio);for(auto& m:w.mono){fill(m.audio);fill(m.branches);fill(m.leadAudio.branches);fill(m.leadAudio.mixed);}
}
inline void cacheAccept(Cache& c,const Values& v){const bool yes=true;std::memcpy(&c.physical,&v,sizeof v);std::memcpy(&c.valid,&yes,1);}
inline bool referenceSnapshot(const Values& v,const Cache& c,States& s){
    for(unsigned ch=0;ch<2;++ch)for(unsigned id=0;id<24;++id)
        if(v[id]!=c.physical[id]&&!mac::setPreparedMacAmpTarget(s[ch],static_cast<q::pe::AmpParameterId>(id),v[id]))return false;
    return true;
}
} // namespace ownedMacAmpStereoTest
