#include "RecoveredMacLeadPrepareEffects.hpp"
#include "MacLeadPrepareEffectsOwnedReference.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <new>

namespace {
namespace t=ownedLeadMixerTests;namespace ref=t::ref;namespace prep=ownedLeadPrepareReference;namespace mac=t::mac;
using t::State;using t::Work;using t::Models;using t::Audio;using t::word;using Gain=reloaded::dsp::GainState;
using Digest=std::array<unsigned char,32>;
std::atomic<bool> observe{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,prepares=0,externals=0,matrices=0,blocks=0,controls=0,events=0,rejected=0,comparedBytes=0;
unsigned long long ignored=0,epsRetained=0,epsChanged=0,negativeZero=0,orderWitnesses=0,realConditions=0,lateWitnesses=0,categoryMask0=0,categoryMask1=0;
void expect(bool value,const char* message){++checks;if(!value){++failures;if(failures<16)std::fprintf(stderr,"FAIL %s\n",message);}}
template<class T>bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof a)==0;}
std::uint32_t bits(float value){return std::bit_cast<std::uint32_t>(value);}
Digest digest(const void* p,std::size_t n){Digest d{};CC_SHA256(p,static_cast<CC_LONG>(n),d.data());return d;}
std::uint64_t fpcr(){std::uint64_t v;asm volatile("mrs %0,fpcr":"=r"(v));return v;}
void fpcr(std::uint64_t v){asm volatile("msr fpcr,%0"::"r"(v):"memory");}
struct RestoreFp{std::uint64_t value=fpcr();~RestoreFp(){fpcr(value);}};
template<class T>struct Guarded {
    std::array<unsigned char,64> before{};T value{};std::array<unsigned char,64> after{};
    Guarded(){before.fill(0x71);after.fill(0x9b);}
    bool intact()const{for(auto v:before)if(v!=0x71)return false;for(auto v:after)if(v!=0x9b)return false;return true;}
};
template<class T>bool positiveZero(const T& values,unsigned count){for(unsigned i=0;i<count;++i)if(bits(values[i])!=0)return false;return true;}
template<class T>void poison(T& values,std::uint32_t tag){for(unsigned i=0;i<values.size();++i)values[i]=word(tag+i);}
void poisonOverwritten(State& state,unsigned seed){
    auto& s=state.owner;auto ns=t::nodes(s);
    for(unsigned i=0;i<ns.size();++i){auto& n=*ns[i];n.target=word(0x7fc10000u+seed*1024+i);n.current=word(0xffc10000u+seed*1024+i);n.increment=INFINITY;
        n.mode=0x80000000u+i;n.dirty=0xa3;n.steps=~i;n.remaining=~(i+1u);}
    for(unsigned p=0;p<3;++p){s.controls.audio[p][0].target=-12.f+float((seed+p*3)%17);s.controls.audio[p][1].target=float(int(seed%5)-2)*.5f;
        for(unsigned slot=0;slot<2;++slot){s.audioTiming[p][slot]={word(0x7fc20000u+seed*8+p*2+slot),word(0xffc20000u+seed*8+p*2+slot)};
            auto& g=ref::gain(s,p,slot);g={word(0x7fc30000u+p),slot?1.f:.25f,word(0xffc30000u+p)};}}
    for(unsigned p=0;p<2;++p){s.controls.selector.timing[p]={word(0x7fc40000u+p),word(0xffc40000u+p)};s.controls.selector.fade[p]={INFINITY,p?.25f:.75f,word(0x7fc50000u+p)};}
    for(auto* n:{&s.path0.front,&s.path0.back}){auto& c=n->condition;poison(c.currentScale,0x7fc60000u+seed*1024);poison(c.currentOffset,0xffc60000u+seed*1024);
        poison(c.targetScale,0x7fc70000u+seed*1024);poison(c.targetOffset,0xffc70000u+seed*1024);poison(n->recurrent.hidden,0x7fc80000u+seed*1024);
        poison(n->recurrent.scratch,0xffc80000u+seed*1024);poison(n->features,0x7fc90000u);poison(n->hyperScratch,0xffc90000u);}
    for(auto* n:{&s.path1.front,&s.path1.back}){auto& c=n->recurrent;poison(c.scale,0x7fca0000u+seed*1024);poison(c.bias,0xffca0000u+seed*1024);
        poison(c.targetScale,0x7fcb0000u+seed*1024);poison(c.targetBias,0xffcb0000u+seed*1024);poison(c.hidden,0x7fcc0000u+seed*1024);
        poison(n->features,0x7fcd0000u);poison(n->hyperScratch,0xffcd0000u);}
    poison(s.path1.frontScratch,0x7fce0000u+seed*1024);poison(s.path1.backScratch,0xffce0000u+seed*1024);
    s.front0.postGain=s.front1.postGain=word(0x7fcf0001);s.back0.preGain=s.back1.preGain=INFINITY;s.back0.postGain=s.back1.postGain=-INFINITY;
    s.levels0={word(0x7fcf0002),INFINITY};s.levels1={-INFINITY,word(0xffcf0003)};
    poison(state.alignment.samples,0x7fd00000u+seed*1024);state.alignment.delaySamples=~(seed*31u);state.alignment.writeIndex=~(seed*17u);state.delayedBranch=~seed;
}
template<unsigned Layers>void permit0(t::amps::LeadNeuralState& masked,const t::amps::LeadNeuralState& actual){
    const auto words=Layers*96;
    std::memcpy(masked.condition.targetScale.data(),actual.condition.targetScale.data(),words*4);
    std::memcpy(masked.condition.targetOffset.data(),actual.condition.targetOffset.data(),words*4);
    std::memcpy(masked.condition.currentScale.data(),actual.condition.currentScale.data(),words*4);
    std::memcpy(masked.condition.currentOffset.data(),actual.condition.currentOffset.data(),words*4);
    std::memcpy(masked.recurrent.hidden.data(),actual.recurrent.hidden.data(),Layers*64);
    masked.features=actual.features;masked.hyperScratch=actual.hyperScratch;
}
bool internalMask(const State& before,const State& after){
    State masked=before;auto& s=masked.owner;const auto& a=after.owner;
    permit0<2>(s.path0.front,a.path0.front);permit0<1>(s.path0.back,a.path0.back);s.path0.frontFrame=a.path0.frontFrame;
    s.path1.front=a.path1.front;s.path1.back=a.path1.back;s.path1.frontFrame=a.path1.frontFrame;
    s.path0.outputGain=a.path0.outputGain;s.path0.polarityGain=a.path0.polarityGain;s.path1.outputGain=a.path1.outputGain;s.path1.polarityGain=a.path1.polarityGain;
    for(unsigned p=0;p<2;++p)for(unsigned slot=0;slot<2;++slot)s.audioTiming[p][slot].sampleRate=a.audioTiming[p][slot].sampleRate;
    auto& sel=s.controls.selector;sel.current=a.controls.selector.current;sel.fade=a.controls.selector.fade;
    for(unsigned p=0;p<2;++p)sel.timing[p].sampleRate=a.controls.selector.timing[p].sampleRate;
    masked.alignment.samples=after.alignment.samples;return same(masked,after);
}
bool externalMask(const State& before,const State& after){State masked=before;
    masked.owner.externalOutputGain=after.owner.externalOutputGain;masked.owner.externalPolarityGain=after.owner.externalPolarityGain;
    for(unsigned slot=0;slot<2;++slot)masked.owner.audioTiming[2][slot].sampleRate=after.owner.audioTiming[2][slot].sampleRate;
    return same(masked,after);
}
bool zeroed(const State& s){const auto& a=s.owner;
    return positiveZero(a.path0.front.condition.currentScale,192)&&positiveZero(a.path0.front.condition.currentOffset,192)
        &&positiveZero(a.path0.back.condition.currentScale,96)&&positiveZero(a.path0.back.condition.currentOffset,96)
        &&positiveZero(a.path0.front.recurrent.hidden,32)&&positiveZero(a.path0.back.recurrent.hidden,16)
        &&positiveZero(a.path1.front.recurrent.scale,144)&&positiveZero(a.path1.front.recurrent.bias,144)&&positiveZero(a.path1.front.recurrent.hidden,24)
        &&positiveZero(a.path1.back.recurrent.scale,144)&&positiveZero(a.path1.back.recurrent.bias,144)&&positiveZero(a.path1.back.recurrent.hidden,24)
        &&positiveZero(s.alignment.samples,128);
}
void comparePrepare(float fs,const Models& model,Guarded<State>& a,Guarded<State>& r,Guarded<Work>& work,std::uint64_t mode){
    const auto before=a.value;const auto branches=work.value.branches;const auto mixed=work.value.mixed;
    prep::prepare(fs,model,r.value);
    expect(mac::applyLeadPrepareEffect(fs,model.view(),a.value,work.value),"prepared numeric Lead effect accepted");
    expect(same(a.value,r.value),"whole22920B exact independent OWN resets/real conditions/direct presnaps");
    expect(internalMask(before,a.value),"only documented fields change; scratch/tails/nodes/Raw/levels/ms/pending/delay/branch/index/external preserved");
    expect(zeroed(a.value),"active currents and hidden prefixes plus exactly history512 positivezero");
    expect(a.value.owner.controls.selector.current==before.owner.controls.selector.requested,"signed requested copied exactly without clamp");
    expect(a.intact()&&r.intact()&&work.intact()&&same(branches,work.value.branches)&&same(mixed,work.value.mixed),"state/Work canaries and unused Work audio preserved");
    expect(fpcr()==mode,"prepare inherits/preserves FPCR");
    for(unsigned p=0;p<2;++p){const auto& c=p?a.value.owner.path1.frontFrame.categories:a.value.owner.path0.frontFrame.categories;
        const bool valid=c[0]<2&&c[1]<2&&c[2]<2;expect(valid,"category result bounded before coverage mask shift");
        if(valid)(p?categoryMask1:categoryMask0)|=1ull<<(c[0]+2*(c[1]+2*c[2]));}
    ++prepares;comparedBytes+=sizeof(State);
}
void compareExternal(float fs,Guarded<State>& a,Guarded<State>& r,Guarded<Work>& work,std::uint64_t mode){
    const auto before=a.value;const auto branches=work.value.branches;const auto mixed=work.value.mixed;
    prep::external(fs,r.value);
    expect(mac::snapLeadExternalGainsForPrepare(fs,a.value,work.value),"separate external presnap accepted");
    expect(same(a.value,r.value)&&externalMask(before,a.value),"external only two gains/Fs; all internal/state metadata preserved");
    expect(a.intact()&&r.intact()&&work.intact()&&same(branches,work.value.branches)&&same(mixed,work.value.mixed),"external canaries/unused Work audio preserved");
    expect(fpcr()==mode,"external presnap FPCR preserved");++externals;comparedBytes+=sizeof(State);
}
void matrix(const std::array<Guarded<Models>,4>& models,std::uint64_t mode){
    constexpr std::int32_t requested[]{0,1,2,-7,INT32_MIN,INT32_MAX};
    for(unsigned kind=0;kind<3;++kind)for(float fs:{0.f,44100.f,48000.f,192000.f})for(auto req:requested)for(unsigned seed=0;seed<8;++seed){
        Guarded<State>a,r;Guarded<Work>w;a.value=t::initial(models[kind].value,seed,1);poisonOverwritten(a.value,seed);
        a.value.owner.controls.selector.requested=req;a.value.owner.controls.selector.pending=0xf3;r.value=a.value;
        comparePrepare(fs,models[kind].value,a,r,w,mode);compareExternal(fs,a,r,w,mode);++matrices;if(kind==2)++ignored;
    }
}
void boundaries(const Models& model,std::uint64_t mode){
    constexpr std::uint32_t targets[]{0u,0x80000000u,0x3727c5acu,0xb727c5acu,0x3727c5adu,0xb727c5adu};
    for(auto target:targets){Guarded<State>a,r;Guarded<Work>w;a.value=t::initial(model,11,1);poisonOverwritten(a.value,11);auto& sel=a.value.owner.controls.selector;
        sel.requested=2;sel.fade[0].target=sel.fade[1].target=word(target);r.value=a.value;comparePrepare(48000.f,model,a,r,w,mode);
        const auto expected=(target&0x7fffffffu)<=0x3727c5acu?target:0u;
        for(const auto& fade:a.value.owner.controls.selector.fade)expect(bits(fade.target)==expected&&bits(fade.current)==expected&&bits(fade.remainingSamples)==0,"epsilon boundary selectedbits and countdownpositivezero");
        if(expected==target)++epsRetained;else ++epsChanged;if(target==0x80000000u){++negativeZero;expect(std::signbit(a.value.owner.controls.selector.fade[0].current),"retained negativezero copied to current");}
    }
    {Guarded<State>a,r;Guarded<Work>w;a.value=t::initial(model,13,0);poisonOverwritten(a.value,13);
        a.value.owner.controls.audio[2][0].target=-10000.f;a.value.owner.externalOutputGain.target=-0.f;r.value=a.value;
        compareExternal(48000.f,a,r,w,mode);expect(bits(a.value.owner.externalOutputGain.current)==0x80000000u,"underflow dB desired0 retains old negativezero");++negativeZero;}
    {Guarded<State>a,r;Guarded<Work>w;a.value=t::initial(model,17,0);const auto before=a.value;
        auto n0=a.value.owner.path0.front;auto n1=a.value.owner.path1.front;
        prep::reset0(model.front0,n0,2);prep::reset1(model.front1,n1);r.value=a.value;
        comparePrepare(48000.f,model,a,r,w,mode);
        expect(!same(n0.condition.targetScale,a.value.owner.path0.front.condition.targetScale)&&!same(n1.recurrent.targetScale,a.value.owner.path1.front.recurrent.targetScale),"real Raw condition replaces neutral .5 targets in BOTH front models");
        expect(std::memcmp(&before.owner.controls,&a.value.owner.controls,4288)==0,"all67 nodes preserved while real conditions run without callbacks");++realConditions;
    }
    // FCVTZU negative/fractional controls are converted, not raw range-clamped.
    {Guarded<State>a,r;Guarded<Work>w;a.value=t::initial(model,19,0);
        a.value.owner.front0.raw[5]=-1.f;a.value.owner.front0.raw[6]=1.75f;a.value.owner.front1.raw[7]=-.75f;r.value=a.value;
        comparePrepare(48000.f,model,a,r,w,mode);expect(a.value.owner.path0.frontFrame.categories[0]==0&&a.value.owner.path0.frontFrame.categories[1]==1&&a.value.owner.path1.frontFrame.categories[2]==0,"FCVTZU conversion retained before category bounds");}
}
void order(const Models& model,std::uint64_t mode){
    for(int old:{0,1}){Guarded<State>a,r,wrong;Guarded<Work>w;Guarded<mac::LeadPreparedOwnerWork>cw;
        a.value=t::initial(model,23+old,1-old);a.value.owner.controls.selector.requested=old;a.value.owner.controls.selector.pending=1;
        a.value.owner.controls.external[3].target=float(1-old);
        a.value.owner.controls.audio[0][0].target=-6.f;a.value.owner.controls.audio[1][0].target=-9.f;
        a.value.owner.controls.audio[2][0].target=-12.f;r.value=wrong.value=a.value;
        comparePrepare(48000.f,model,a,r,w,mode);compareExternal(48000.f,a,r,w,mode);
        ref::control(r.value.owner,model.view(),true);expect(mac::forcePreparedLeadOwnerStages(model.view(),a.value.owner,cw.value),"force follows all presnaps");
        expect(same(a.value,r.value),"prepare then force matches independent OWN order");++controls;comparedBytes+=sizeof(State);
        ref::control(wrong.value.owner,model.view(),true);prep::prepare(48000.f,model,wrong.value);prep::external(48000.f,wrong.value);
        expect(!same(a.value,wrong.value)&&a.value.owner.controls.selector.current==old&&wrong.value.owner.controls.selector.current==1-old,"reversing force/prep changes selector CURRENT and gain ramps; wrong order discriminated");++orderWitnesses;
    }
}
void streams(const Models& model,std::uint64_t mode){
    for(unsigned seed=0;seed<4;++seed)for(bool alias:{false,true}){Guarded<State>a,r;Guarded<Work>w;Guarded<mac::LeadPreparedOwnerWork>cw;
        a.value=r.value=t::initial(model,31+seed,int(seed&1u));
        for(unsigned frame=0;frame<64;++frame){
            if(frame==0||frame==33){comparePrepare(48000.f,model,a,r,w,mode);compareExternal(48000.f,a,r,w,mode);}
            if(frame%16==0)for(unsigned id=13;id<=22;++id){const float v=id==15||id==16?float((id+seed+frame/16)&1u):.0625f*float((id+seed+frame)%16);
                expect(mac::forwardLeadPublicCurrent(id,v,a.value.owner.controls),"public current event after prepare");ref::publicCurrent(r.value.owner,id,v);++events;}
            if(frame%9==0){const float v=float((seed+frame/9)&1u);expect(mac::deliverLeadExternalCurrent(3,v,a.value.owner.controls),"selector event after prepare");ref::externalCurrent(r.value.owner,3,v);++events;}
            const bool force=frame==0||frame==33;ref::control(r.value.owner,model.view(),force);
            expect(force?mac::forcePreparedLeadOwnerStages(model.view(),a.value.owner,cw.value):mac::advancePreparedLeadOwner32(model.view(),a.value.owner,cw.value),"separate downstream force/poll before audio");
            expect(same(a.value,r.value)&&cw.intact(),"control state exact after prepared/warm effect");++controls;comparedBytes+=sizeof(State);
            auto input=t::input(frame+seed*11);const auto original=input;Audio expected{},out{};t::reference(r.value,model,input,expected);
            float* destination=alias?input.data():out.data();
            expect(mac::processPreparedLeadMixerBlock32(input.data(),destination,model.view(),a.value,w.value),"mixer accepts explicitly prepared state");
            expect(same(a.value,r.value)&&std::memcmp(destination,expected.data(),128)==0,"complete22920B and128B audio exact after prepare/controls/mixer");
            expect(alias||same(input,original),"disjoint input preserved");expect(a.intact()&&r.intact()&&w.intact()&&fpcr()==mode,"stream canaries/FPCR preserved");
            for(unsigned i=0;i<32;++i)expect(std::isfinite(destination[i]),"prepared fixture stream output finite");++blocks;comparedBytes+=sizeof(State)+128;
        }
    }
}
void reject(bool external,float fs,const Models& model,Guarded<State>& s,Guarded<Work>& w,std::uint64_t mode){
    const auto before=s.value;const auto modelBefore=digest(&model,sizeof(Models));std::memset(&w.value,0xa7,sizeof(Work));
    expect(!(external?mac::snapLeadExternalGainsForPrepare(fs,s.value,w.value):mac::applyLeadPrepareEffect(fs,model.view(),s.value,w.value)),"invalid prepare invocation rejected");
    expect(same(before,s.value)&&digest(&model,sizeof(Models))==modelBefore&&s.intact()&&w.intact(),"every byte of owner and models preserved on rejected transaction");expect(fpcr()==mode,"rejected prepare FPCR preserved");++rejected;
}
void guards(const Models& model,Guarded<Models>& scratch,std::uint64_t mode){
    Guarded<State>s;Guarded<Work>w;auto base=t::initial(model,43,0);
    base.owner.front0.raw[5]=base.owner.front0.raw[6]=base.owner.front0.raw[7]=0.f;
    base.owner.front1.raw[5]=base.owner.front1.raw[6]=base.owner.front1.raw[7]=0.f;
    constexpr std::uint32_t badWords[]{0x7fc10001u,0xffc10002u,0x7f800000u,0xff800000u};
    for(auto bad:badWords){
        for(bool external:{false,true}){s.value=base;reject(external,word(bad),model,s,w,mode);}
        for(unsigned path=0;path<2;++path)for(unsigned slot=0;slot<12;++slot){s.value=base;
            if(slot<8)(path?s.value.owner.front1.raw:s.value.owner.front0.raw)[slot]=word(bad);else(path?s.value.owner.back1.raw:s.value.owner.back0.raw)[slot-8]=word(bad);
            reject(false,48000.f,model,s,w,mode);}
        for(unsigned path=0;path<3;++path)for(unsigned slot=0;slot<2;++slot){s.value=base;s.value.owner.controls.audio[path][slot].target=word(bad);reject(path==2,48000.f,model,s,w,mode);
            s.value=base;ref::gain(s.value.owner,path,slot).target=word(bad);reject(path==2,48000.f,model,s,w,mode);}
        for(unsigned path=0;path<2;++path){s.value=base;s.value.owner.controls.selector.fade[path].target=word(bad);reject(false,48000.f,model,s,w,mode);}
        for(unsigned path=0;path<2;++path)for(unsigned cell=0;cell<16;++cell){scratch.value=model;s.value=base;
            if(path)scratch.value.front1.embeddings[cell]=word(bad);else scratch.value.front0.embeddings[cell]=word(bad);
            reject(false,48000.f,scratch.value,s,w,mode);}
    }
    for(unsigned path=0;path<2;++path)for(unsigned slot=5;slot<8;++slot)for(float bad:{2.f,3.f,std::numeric_limits<float>::max()}){s.value=base;(path?s.value.owner.front1.raw:s.value.owner.front0.raw)[slot]=bad;reject(false,48000.f,model,s,w,mode);}
    for(unsigned modelIndex=0;modelIndex<4;++modelIndex)for(auto bad:{0x80000000u,0x7fc12345u,0x7f800000u,0xff800000u,0x3f800000u}){
        scratch.value=model;float* bias[]{&scratch.value.front0.network.outputBias,&scratch.value.back0.network.outputBias,&scratch.value.front1.network.outputBias,&scratch.value.back1.network.outputBias};
        *bias[modelIndex]=word(bad);s.value=base;reject(false,48000.f,scratch.value,s,w,mode);
    }
    // Finite targets can still overflow dB conversion or old-desired subtraction;
    // these are guarded OWN-domain refusals, not Source rejection claims.
    for(unsigned path=0;path<3;++path){s.value=base;s.value.owner.controls.audio[path][0].target=std::numeric_limits<float>::max();reject(path==2,48000.f,model,s,w,mode);
        s.value=base;s.value.owner.controls.audio[path][0].target=760.f;ref::gain(s.value.owner,path,0).target=-std::numeric_limits<float>::max();reject(path==2,48000.f,model,s,w,mode);}
    // A late neural/Audio failure must leave evidence of preceding staged work.
    s.value=base;s.value.owner.back1.raw[3]=word(0x7fc51111);reject(false,48000.f,model,s,w,mode);
    expect(positiveZero(w.value.staged.owner.path0.front.recurrent.hidden,32)&&!same(w.value.staged.owner.path0.front,base.owner.path0.front),"Work shows real earlier neural reset/condition before late Back1 rejection");++lateWitnesses;
    s.value=base;s.value.owner.controls.selector.current=1;s.value.owner.controls.selector.fade[1].target=INFINITY;reject(false,48000.f,model,s,w,mode);
    expect(w.value.staged.owner.controls.selector.current==base.owner.controls.selector.requested&&positiveZero(w.value.staged.owner.path1.back.recurrent.hidden,24),"Work shows all networks/current copy before second fade rejection");++lateWitnesses;
    s.value=base;s.value.owner.externalPolarityGain.target=INFINITY;reject(true,48000.f,model,s,w,mode);
    expect(bits(w.value.staged.owner.externalOutputGain.current)==bits(w.value.staged.owner.externalOutputGain.target)&&!same(w.value.staged.owner.externalOutputGain,base.owner.externalOutputGain),"Work shows output presnap before late external polarity rejection");++lateWitnesses;
    for(bool external:{false,true}){Guarded<Work>alias;alias.value.staged=base;const auto before=alias.value;
        expect(!(external?mac::snapLeadExternalGainsForPrepare(48000.f,alias.value.staged,alias.value):mac::applyLeadPrepareEffect(48000.f,model.view(),alias.value.staged,alias.value)),"legal nested state/Work alias rejected before copy");
        expect(same(alias.value,before)&&alias.intact(),"entire aliased Work preserved");++rejected;}
    scratch.value=model;
}
template<class Model>void synthetic(Model& m,unsigned seed){
    for(unsigned i=0;i<m.hyperWeights.size();++i)m.hyperWeights[i]=t::sample(i,seed)*.25f;
    for(unsigned i=0;i<m.hyperBias.size();++i)m.hyperBias[i]=t::sample(i,seed+1);
    for(unsigned i=0;i<m.scaleMatrix.size();++i){m.scaleMatrix[i]=t::sample(i,seed+2);m.offsetMatrix[i]=t::sample(i,seed+3);}
    for(unsigned i=0;i<m.scaleBias.size();++i){m.scaleBias[i]=t::sample(i,seed+4);m.offsetBias[i]=t::sample(i,seed+5);}
}
template<class Model>void unused(Model& m){auto& n=m.network;
    poison(n.input,0x7fc10000);poison(n.output,0xffc10000);poison(n.biases,0x7fc20000);poison(n.recurrentFirst,0xffc20000);
    if constexpr(requires{n.inputUpper;}){poison(n.inputUpper,0x7fc30000);poison(n.recurrentUpper,0xffc30000);}else{poison(n.inputHigher,0x7fc40000);poison(n.recurrentHigher,0xffc40000);}
    poison(m.initialHidden,0x7fc50000);if constexpr(std::is_same_v<Model,t::amps::LeadBackModelData>||std::is_same_v<Model,t::amps::LeadAlternateBackModelData>)poison(m.embeddings,0x7fc60000);
    n.outputBias=0.f;
}
} // namespace
extern "C" void ownedMacLeadSelectorGainReference(void* raw,unsigned path,float value) noexcept {
    auto& s=*static_cast<mac::LeadPathSelectorControl*>(raw);auto& g=s.fade[path];const auto& time=s.timing[path];std::array<unsigned char,168> carrier{};
    const float tuple[]{time.sampleRate,time.smoothingMilliseconds,g.current,g.target,g.remainingSamples};std::memcpy(carrier.data()+128,tuple,20);
    ownedMacGainLinearTarget(carrier.data(),value);std::memcpy(&g,carrier.data()+136,12);
}
void* operator new(std::size_t n){if(observe.load(std::memory_order_relaxed))++news;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p) noexcept{if(p&&observe.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p) noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t) noexcept{::operator delete(p);}
int main(){
    RestoreFp restore;auto models=std::make_unique<std::array<Guarded<Models>,4>>();
    for(auto& m:*models)m.value={t::data0::frontData,t::data0::backData,t::data1::frontData,t::data1::backData};
    auto& s=(*models)[1].value;synthetic(s.front0,53);synthetic(s.back0,59);synthetic(s.front1,61);synthetic(s.back1,67);
    auto& u=(*models)[2].value;unused(u.front0);unused(u.back0);unused(u.front1);unused(u.back1);
    std::array<Digest,3> hashes{};for(unsigned i=0;i<3;++i)hashes[i]=digest(&(*models)[i].value,sizeof(Models));
    observe=true;
    for(auto mode:{std::uint64_t(0),std::uint64_t(1)<<24}){fpcr(mode);matrix(*models,mode);boundaries((*models)[0].value,mode);order((*models)[0].value,mode);streams((*models)[0].value,mode);guards((*models)[0].value,(*models)[3],mode);}
    observe=false;
    expect(matrices==1152&&ignored==384&&blocks==1024&&events==768,"entire model/Fs/requested/category/poison and streaming matrix completed");
    expect(epsRetained==8&&epsChanged==4&&negativeZero==4&&orderWitnesses==4&&realConditions==2&&lateWitnesses==6,"all discriminating boundary/order/late-rollback witnesses executed");
    expect(categoryMask0==255&&categoryMask1==255,"all eight selected embeddings exercised in both front models");
    expect(news==0&&deletes==0,"zero observed C++ new/delete in prepared effects/control/mixer/reference corpus");
    for(unsigned i=0;i<3;++i)expect((*models)[i].intact()&&digest(&(*models)[i].value,sizeof(Models))==hashes[i],"all models immutable including unused poison");
    expect((*models)[3].intact()&&same((*models)[3].value,(*models)[0].value),"mutable guard model restored and canaries intact");
    std::printf("checks=%llu failures=%llu prepares=%llu external_snaps=%llu matrix_cases=%llu ignored_model_cases=%llu mixer_blocks=%llu audio_frames=%llu control_passes=%llu public_selector_events=%llu rejected=%llu compared_bytes=%llu eps_retained=%llu eps_changed=%llu negativezero_witnesses=%llu order_witnesses=%llu real_condition_witnesses=%llu late_rollback_witnesses=%llu category_mask0=%llu category_mask1=%llu state_bytes=%zu Work_bytes=%zu new=%llu delete=%llu Source_calls=0\n",checks,failures,prepares,externals,matrices,ignored,blocks,blocks*32,controls,events,rejected,comparedBytes,epsRetained,epsChanged,negativeZero,orderWitnesses,realConditions,lateWitnesses,categoryMask0,categoryMask1,sizeof(State),sizeof(Work),news.load(),deletes.load());
    return failures?1:0;
}
