#pragma once
// OWN test storage/fixtures only; not production defaults or Source lifecycle.
#include "RecoveredPreparedD30StarAmpStereo.hpp"
#include "RecoveredPreparedD30StarAmpLifecycle.hpp"
#include "PreparedMixedAmpTestSupport.hpp"

namespace preparedD30StarTest {
namespace pe=reloaded::dsp::amps;namespace mac=pe::mac;namespace pt=preparedMixedTest;
using State=mac::PreparedD30StarAmpState;using MonoWork=mac::PreparedD30StarAmpWork;
using StereoWork=mac::PreparedD30StarAmpStereoWork;
using States=std::array<State,2>;using Audio=std::array<std::array<float,32>,2>;
using Slice=mac::PreparedD30StarAmpLeadSlice;using Values=mac::PreparedD30StarAmpPhysical24;
using pt::same;using pt::Guarded;using pt::require;
inline const auto& modelData=pt::modelData;
struct Data {
    Guarded<States> state;Guarded<StereoWork> work;Guarded<Audio> audio;
    States expected,saved;std::array<MonoWork,2> referenceWork;Audio referenceAudio,savedAudio;
    Data(){std::memset(&expected,0,sizeof(expected));std::memset(&saved,0,sizeof(saved));
        std::memset(&referenceWork,0,sizeof(referenceWork));std::memset(&referenceAudio,0,sizeof(referenceAudio));
        std::memset(&savedAudio,0,sizeof(savedAudio));}
    bool intact()const{return state.intact()&&work.intact()&&audio.intact();}
};
inline Values physical(unsigned selected,unsigned seed){
    const float d=float(seed%3)*.02f;
    return {{.41f+d,.63f,.22f,.37f,-1.5f+d,.53f,.34f,.39f,.61f,.27f,.66f,float(seed%3),-3,
        .31f,.48f,1,0,.62f,.28f,.59f,.71f,.44f+d,-2,float(selected)}};
}
inline mac::StarParameter64& d30Node(mac::D30OwnerState& s,unsigned i){
    if(i<5)return s.publicD30[i];i-=5;if(i<5)return s.mono[i];i-=5;
    if(i<4)return s.inner[i];return s.audio[i-4];
}
template<class Node>void metadata(Node& n,unsigned i){
    const std::uint32_t nan=0x7fc12345;std::memcpy(&n.declaredDefault,&nan,4);
    n.minimum=-float(i);n.maximum=float(i+1);n.skew=.7f;
    for(unsigned j=0;j<n.reserved14.size();++j)n.reserved14[j]=std::byte(i+j+31);
    for(unsigned j=0;j<n.ownerBytes.size();++j)n.ownerBytes[j]=std::byte(i+j+71);
    for(unsigned j=0;j<n.reserved2d.size();++j)n.reserved2d[j]=std::byte(i+j+113);
}
inline void prepareMono(State& s,MonoWork& work,unsigned selected,unsigned path,unsigned seed){
    std::memset(&s,0,sizeof(s));
    for(unsigned i=0;i<16;++i)metadata(d30Node(s.d30Owner,i),seed+i);
    for(unsigned i=0;i<25;++i)metadata(pt::node(s.starOwner,i),seed+i+16);
    Slice p;std::memset(&p,0,sizeof(p));p.leadControls={.31f,.48f,1,0,.62f,.28f,.59f,.71f,.44f,.25f,1};
    pe::prepareLeadMono(48000,p.leadControls,-2,path,p.lead);const auto v=physical(selected,seed);
    for(unsigned i=0;i<11;++i){auto& n=p.otherPublic[i];const unsigned id=i+13;
        n.mode=id==23?1u:(id==15||id==16?2u:0u);n.target=n.current=v[id];n.dirty=0;n.increment=(i+1)*.0002f;}
    p.leadMaster.target=p.leadMaster.current=p.leadControls.master;p.leadMaster.steps=96;p.leadMaster.dirty=0;
    std::uint32_t random=0x3725a179u+seed*7919u;
    pt::warmNormal(p.lead.front,random);pt::warmNormal(p.lead.back,random);
    pt::warmAlternate(p.lead.alternateFront,random);pt::warmAlternate(p.lead.alternateBack,random);
    pt::fill(p.lead.alignment.samples,random,.04f);p.lead.alignment.writeIndex=(seed*17+23)%128;p.lead.alignment.delaySamples=47;
    require(mac::applyFreshPreparedD30StarAmpLifecycle(p,v,modelData,s,work));
    // Qualified OWN reprepare resolves the existing requested selector. No
    // Source factory/preset or direct currentModel assignment is inferred.
    require(mac::applyWarmPreparedD30StarAmpLifecycle(modelData,s,work));
    require(s.router.currentModel==selected);
    pt::warmNormal(s.d30Neural,random);pt::warmNormal(s.starNeural,random);
    for(unsigned i=0;i<3;++i){auto& r=s.router.alignment[i];pt::fill(r.samples,random,.05f);
        r.writeIndex=(seed*13+i*29)%128;r.delaySamples=13+i*31;}
    s.d30Owner.outputGain={.71f,.93f,448};s.d30Owner.polarityGain={.83f,1,512};
    s.starOwner.outputGain={.61f,.73f,384};s.starOwner.polarityGain={.84f,1,640};
}
inline void refresh(Data& f,unsigned tick){
    std::uint32_t random=0x19537ab1u+tick*7919u;
    for(unsigned ch=0;ch<2;++ch)for(unsigned i=0;i<32;++i)f.audio.value[ch][i]=pt::random(random,.12f);
}
inline void prepare(Data& f,unsigned left,unsigned right,unsigned leftPath,unsigned rightPath,unsigned seed){
    prepareMono(f.state.value[0],f.work.value.mono[0],left,leftPath,seed);
    prepareMono(f.state.value[1],f.work.value.mono[1],right,rightPath,seed+41);
    refresh(f,seed);std::memcpy(&f.expected,&f.state.value,sizeof(f.expected));std::memcpy(&f.referenceAudio,&f.audio.value,sizeof(f.referenceAudio));
}
inline void snapshot(Data& f){std::memcpy(&f.saved,&f.state.value,sizeof(f.saved));std::memcpy(&f.savedAudio,&f.audio.value,sizeof(f.savedAudio));}
} // namespace preparedD30StarTest
