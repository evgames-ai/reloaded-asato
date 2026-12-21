#pragma once
// OWN test fixtures and independent composition; no Source runtime/ABI.
#include "RecoveredMacLeadPreparedMixer.hpp"
#include "MacLeadPreparedOwnerOwnedReference.hpp"
#include <bit>
#include <cstring>

extern "C" void ownedMacLeadRingReference(float*,void*) noexcept;
extern "C" void ownedMacLeadPairMixReference(const float*,const float*,float*) noexcept;
extern "C" void ownedMacLeadHandoffReference(void*) noexcept;
namespace ownedLeadMixerTests {
namespace amps=reloaded::dsp::amps;namespace mac=amps::mac;namespace ref=ownedPreparedLeadReference;
using State=mac::LeadPreparedMixerState;using Work=mac::LeadPreparedMixerWork;
using Audio=std::array<float,32>;using Node=mac::StarParameter64;
namespace data0 {
using amps::LeadFrontModelData;using amps::LeadBackModelData;
#include "../LeadFrontModelData.inc"
#include "../LeadBackModelData.inc"
}
namespace data1 {
using amps::LeadAlternateFrontModelData;using amps::LeadAlternateBackModelData;
#include "../LeadAlternateFrontModelData.inc"
#include "../LeadAlternateBackModelData.inc"
}
struct Models {
    amps::LeadFrontModelData front0;amps::LeadBackModelData back0;
    amps::LeadAlternateFrontModelData front1;amps::LeadAlternateBackModelData back1;
    mac::LeadPreparedOwnerModels view()const{return {front0,back0,front1,back1};}
};
inline float word(std::uint32_t w){return std::bit_cast<float>(w);}
inline float sample(unsigned i,unsigned seed){return (int((1664525u*(i+seed*37u)+1013904223u)>>21)-1024)*0x1p-13f;}
inline std::array<Node*,67> nodes(mac::LeadPreparedOwnerState& s){std::array<Node*,67> ns{};unsigned k=0;auto& c=s.controls;
    for(auto& n:c.external)ns[k++]=&n;for(auto& g:c.mono)for(auto& n:g)ns[k++]=&n;
    for(auto& g:c.front)for(auto& n:g)ns[k++]=&n;for(auto& g:c.back)for(auto& n:g)ns[k++]=&n;for(auto& g:c.audio)for(auto& n:g)ns[k++]=&n;return ns;
}
template<unsigned Layers>void init0(amps::LeadNeuralState& s,unsigned seed){
    for(unsigned i=0;i<288;++i){s.condition.targetScale[i]=word(0x7fc10000u+i);s.condition.targetOffset[i]=word(0xffc10000u+i);
        s.condition.currentScale[i]=i<Layers*96?sample(i,seed):word(0x7fc20000u+i);s.condition.currentOffset[i]=i<Layers*96?sample(i+288,seed):word(0xffc20000u+i);}
    for(unsigned i=0;i<48;++i)s.recurrent.hidden[i]=i<Layers*16?sample(i,seed+1):word(0x7fc30000u+i);
    for(unsigned i=0;i<128;++i)s.recurrent.scratch[i]=word(0xffc40000u+i);
}
inline void init1(amps::LeadAlternateState& s,unsigned seed){
    for(unsigned i=0;i<144;++i){s.recurrent.targetScale[i]=word(0x7fc50000u+i);s.recurrent.targetBias[i]=word(0xffc50000u+i);
        s.recurrent.scale[i]=sample(i,seed);s.recurrent.bias[i]=sample(i+144,seed);}
    for(unsigned i=0;i<24;++i)s.recurrent.hidden[i]=sample(i,seed+1);
}
inline State initial(const Models& model,unsigned seed,int current){
    State s{};auto& o=s.owner;auto ns=nodes(o);
    for(unsigned i=0;i<ns.size();++i){auto& n=*ns[i];n.mode=0;n.steps=0;n.remaining=0;n.increment=sample(i,seed)*.01f;n.current=n.target=.25f+float(i%5)*.125f;n.dirty=0;
        n.declaredDefault=word(0x7fc60000u+i);n.minimum=-.25f;n.maximum=1.25f;n.skew=word(0xffc60000u+i);
        for(unsigned j=0;j<16;++j)n.ownerBytes[j]=std::byte((seed+i*7+j)&255u);for(unsigned j=0;j<4;++j)n.reserved14[j]=std::byte(0xa1+j);for(unsigned j=0;j<3;++j)n.reserved2d[j]=std::byte(0xb1+j);}
    constexpr unsigned eMode[]{0,0,0,2,2,2,2,0,0,0,0,0,0},mMode[]{0,0,0,2,2,2,0,0,0,0,0,0};
    for(unsigned i=0;i<13;++i){o.controls.external[i].mode=eMode[i];o.controls.external[i].steps=i==0?96:0;}
    for(unsigned i=4;i<7;++i)o.controls.external[i].target=o.controls.external[i].current=float((seed>>(i-4))&1u);
    o.controls.external[3].target=o.controls.external[3].current=0.f;
    for(unsigned p=0;p<2;++p){for(unsigned i=0;i<12;++i)o.controls.mono[p][i].mode=mMode[i];
        for(unsigned i=5;i<8;++i){o.controls.front[p][i].mode=1;o.controls.front[p][i].target=o.controls.front[p][i].current=float((seed>>(i-5))&1u);}
        o.controls.audio[p][1].mode=2;o.controls.audio[p][0].target=o.controls.audio[p][0].current=0.f;o.controls.audio[p][1].target=o.controls.audio[p][1].current=0.f;}
    o.controls.audio[2][1].mode=2;o.controls.audio[2][0].target=o.controls.audio[2][0].current=-5.f;o.controls.audio[2][1].target=o.controls.audio[2][1].current=0.f;
    o.levels0={.44668356f,7.9432826f};o.levels1={.39810717f,7.0794578f};
    for(unsigned p=0;p<3;++p)for(unsigned slot=0;slot<2;++slot)o.audioTiming[p][slot]={p==1?44100.f:48000.f,slot?.33333334f:3.5f};
    for(unsigned p=0;p<3;++p){ref::gain(o,p,0)={.875f,1.f,64.f};ref::gain(o,p,1)={1.f,1.f,0.f};}
    for(unsigned p=0;p<2;++p){o.controls.selector.timing[p]={1000.f,32.f};o.controls.selector.fade[p]={float(int(p)==current),float(int(p)==current),0.f};}
    init0<2>(o.path0.front,seed);init0<1>(o.path0.back,seed+1);init1(o.path1.front,seed+2);init1(o.path1.back,seed+3);
    for(unsigned i=0;i<64;++i){o.path1.frontScratch[i]=word(0x7fc70000u+i);o.path1.backScratch[i]=word(0xffc70000u+i);}
    // Reference preparation here is only an explicit fixture, not a Source
    // constructor/prepare port. Both tested states receive the identical seed.
    ref::control(o,model.view(),true);
    o.controls.selector.current=o.controls.selector.requested=current;o.controls.selector.pending=0;
    for(unsigned p=0;p<2;++p)o.controls.selector.fade[p]={float(int(p)==current),float(int(p)==current),0.f};
    s.alignment.writeIndex=(seed*17)%128;s.alignment.delaySamples=(seed*13)%129;s.delayedBranch=seed&1u;
    for(unsigned i=0;i<128;++i)s.alignment.samples[i]=sample(i,seed+7);
    s.opaque={std::byte(0x12),std::byte(0x34),std::byte(0x56),std::byte(0x78)};return s;
}
inline Audio input(unsigned id){Audio a{};for(unsigned i=0;i<32;++i)a[i]=sample(i+id*32,19)*2.f;
    if(id%11==0)a.fill(0.f);if(id%11==1){a.fill(-0.f);a[id%32]=.375f;}if(id%11==2)for(unsigned i=0;i<32;++i)a[i]=word((i+1u)|((i&1u)<<31));return a;
}
inline void bodyOnly(mac::LeadPreparedOwnerState& s,mac::LeadPreparedOwnerModels m,unsigned path,Audio& a){
    if(path==0){ref::scale(a,s.levels0.inputLinear);ownedMacLeadPath0InputFrameReference(s.front0.raw.data(),m.front0.embeddings.data(),&s.path0.frontFrame);
        ref::condition0(s.path0.frontFrame.inputs.data(),m.front0,s.path0.front);ref::network0(a,m.front0.network,s.path0.front,2);
        ref::scale(a,s.front0.postGain);ref::scale(a,s.back0.preGain);ref::condition0(s.back0.raw.data(),m.back0,s.path0.back);ref::network0(a,m.back0.network,s.path0.back,1);
        ref::scale(a,s.back0.postGain);ref::scale(a,s.levels0.outputLinear);ref::gainAudio(a,s.path0.outputGain);ref::gainAudio(a,s.path0.polarityGain);
    }else{ref::scale(a,s.levels1.inputLinear);ownedMacLeadPath1InputFrameReference(s.front1.raw.data(),m.front1.embeddings.data(),&s.path1.frontFrame);
        ref::condition1(s.path1.frontFrame.inputs.data(),m.front1,s.path1.front,false);ref::network1(a,m.front1.network,s.path1.front,s.path1.frontScratch);
        ref::scale(a,s.front1.postGain);ref::scale(a,s.back1.preGain);ref::condition1(s.back1.raw.data(),m.back1,s.path1.back,true);ref::network1(a,m.back1.network,s.path1.back,s.path1.backScratch);
        ref::scale(a,s.back1.postGain);ref::scale(a,s.levels1.outputLinear);ref::gainAudio(a,s.path1.outputGain);ref::gainAudio(a,s.path1.polarityGain);
    }
}
inline void reference(State& s,const Models& m,const Audio& in,Audio& out){
    std::array<Audio,2> b{in,in};ownedMacLeadRingReference(b[s.delayedBranch].data(),&s.alignment);
    auto& sel=s.owner.controls.selector;
    if(sel.current==0)bodyOnly(s.owner,m.view(),0,b[0]);
    if(sel.current==1)bodyOnly(s.owner,m.view(),1,b[1]);
    ref::gainAudio(b[0],sel.fade[0]);ref::gainAudio(b[1],sel.fade[1]);
    ownedMacLeadPairMixReference(b[0].data(),b[1].data(),out.data());ownedMacLeadHandoffReference(&sel);
    ref::gainAudio(out,s.owner.externalOutputGain);ref::gainAudio(out,s.owner.externalPolarityGain);
}
} // namespace ownedLeadMixerTests
