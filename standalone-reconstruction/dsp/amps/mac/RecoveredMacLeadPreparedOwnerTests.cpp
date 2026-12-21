#include "RecoveredMacLeadPreparedOwner.hpp"
#include "MacLeadPreparedOwnerOwnedReference.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <new>
#include <utility>

namespace {
namespace amps=reloaded::dsp::amps;namespace mac=amps::mac;namespace ref=ownedPreparedLeadReference;
using State=mac::LeadPreparedOwnerState;using Work=mac::LeadPreparedOwnerWork;using Node=mac::StarParameter64;
using Audio=std::array<float,32>;using Digest=std::array<unsigned char,32>;
namespace p0 {
using amps::LeadFrontModelData;using amps::LeadBackModelData;
#include "../LeadFrontModelData.inc"
#include "../LeadBackModelData.inc"
}
namespace p1 {
using amps::LeadAlternateFrontModelData;using amps::LeadAlternateBackModelData;
#include "../LeadAlternateFrontModelData.inc"
#include "../LeadAlternateBackModelData.inc"
}
struct Models {
    amps::LeadFrontModelData front0;amps::LeadBackModelData back0;
    amps::LeadAlternateFrontModelData front1;amps::LeadAlternateBackModelData back1;
    mac::LeadPreparedOwnerModels view()const{return {front0,back0,front1,back1};}
};
std::atomic<bool> observe{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,controls=0,forces=0,blocks=0,rejected=0,events=0,comparedBytes=0;
unsigned long long cleanWitnesses=0,poisonEntries=0,inactiveConditions=0,categoryMask0=0,categoryMask1=0;
unsigned long long bodyRefreshProbes=0;
void expect(bool ok,const char* m){++checks;if(!ok){++failures;if(failures<12)std::fprintf(stderr,"FAIL %s\n",m);}}
template<class T>bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof a)==0;}
float word(std::uint32_t w){return std::bit_cast<float>(w);}
std::uint32_t bits(float v){return std::bit_cast<std::uint32_t>(v);}
float sample(unsigned i,unsigned seed){return (int((1664525u*(i+seed*37u)+1013904223u)>>21)-1024)*0x1p-13f;}
Digest digest(const void* p,std::size_t n){Digest d{};CC_SHA256(p,static_cast<CC_LONG>(n),d.data());return d;}
std::uint64_t fpcr(){std::uint64_t v;asm volatile("mrs %0,fpcr":"=r"(v));return v;}
void fpcr(std::uint64_t v){asm volatile("msr fpcr,%0"::"r"(v):"memory");}
struct RestoreFp{std::uint64_t value=fpcr();~RestoreFp(){fpcr(value);}};
template<class T>struct Guarded{
    std::array<unsigned char,64> before{};T value{};std::array<unsigned char,64> after{};
    Guarded(){before.fill(0x96);after.fill(0x4d);}
    bool intact()const{for(auto x:before)if(x!=0x96)return false;for(auto x:after)if(x!=0x4d)return false;return true;}
};
std::array<Node*,67> nodes(State& s){std::array<Node*,67> out{};unsigned k=0;auto& c=s.controls;
    for(auto& n:c.external)out[k++]=&n;for(auto& g:c.mono)for(auto& n:g)out[k++]=&n;
    for(auto& g:c.front)for(auto& n:g)out[k++]=&n;for(auto& g:c.back)for(auto& n:g)out[k++]=&n;
    for(auto& g:c.audio)for(auto& n:g)out[k++]=&n;return out;
}
template<unsigned Layers>void stage0(amps::LeadNeuralState& s,unsigned seed,bool poisonCore){
    for(unsigned i=0;i<288;++i){
        s.condition.targetScale[i]=word(0x7fc10000u+i+seed*512u);s.condition.targetOffset[i]=word(0xffc10000u+i+seed*512u);
        s.condition.currentScale[i]=i<Layers*96&&!poisonCore?sample(i,seed):word(0x7fc20000u+i+seed*512u);
        s.condition.currentOffset[i]=i<Layers*96&&!poisonCore?sample(i+288,seed):word(0xffc20000u+i+seed*512u);
    }
    for(unsigned i=0;i<48;++i)s.recurrent.hidden[i]=i<Layers*16&&!poisonCore?sample(i,seed+1):word(0x7fc30000u+i);
    for(unsigned i=0;i<128;++i)s.recurrent.scratch[i]=word(0xffc40000u+i);
    for(unsigned i=0;i<32;++i)s.features[i]=word(0x7fc50000u+i);
    for(unsigned i=0;i<64;++i)s.hyperScratch[i]=word(0xffc50000u+i);
}
void stage1(amps::LeadAlternateState& s,unsigned seed,bool poisonCore){
    for(unsigned i=0;i<144;++i){s.recurrent.targetScale[i]=word(0x7fc60000u+i);s.recurrent.targetBias[i]=word(0xffc60000u+i);
        s.recurrent.scale[i]=poisonCore?word(0x7fc70000u+i):sample(i,seed);s.recurrent.bias[i]=poisonCore?word(0xffc70000u+i):sample(i+144,seed);}
    for(unsigned i=0;i<24;++i)s.recurrent.hidden[i]=poisonCore?word(0x7fc80000u+i):sample(i,seed+1);
    for(unsigned i=0;i<32;++i)s.features[i]=word(0x7fc90000u+i);
    for(unsigned i=0;i<64;++i)s.hyperScratch[i]=word(0xffc90000u+i);
}
State initial(unsigned seed,bool controlOnly){
    State s{};auto ns=nodes(s);
    for(unsigned i=0;i<ns.size();++i){auto& n=*ns[i];n.mode=0;n.steps=0;n.remaining=0;n.increment=sample(i,seed)*.01f;n.current=n.target=.25f+float(i%5)*.125f;n.dirty=0;
        n.declaredDefault=word(0x7fca0000u+i);n.minimum=-.25f;n.maximum=1.25f;n.skew=word(0xffca0000u+i);
        for(unsigned j=0;j<16;++j)n.ownerBytes[j]=std::byte((seed+i*7+j)&255u);
        for(unsigned j=0;j<4;++j)n.reserved14[j]=std::byte(0xa1+j);for(unsigned j=0;j<3;++j)n.reserved2d[j]=std::byte(0xb1+j);
    }
    constexpr unsigned eModes[]{0,0,0,2,2,2,2,0,0,0,0,0,0};constexpr unsigned mModes[]{0,0,0,2,2,2,0,0,0,0,0,0};
    for(unsigned i=0;i<13;++i){s.controls.external[i].mode=eModes[i];s.controls.external[i].steps=i==0?96:0;}
    for(unsigned p=0;p<2;++p){
        for(unsigned i=0;i<12;++i)s.controls.mono[p][i].mode=mModes[i];
        for(unsigned i=5;i<8;++i){auto& n=s.controls.front[p][i];n.mode=1;n.target=n.current=float((seed>>(i-5))&1u);}
        s.controls.audio[p][1].mode=2;s.controls.audio[p][0].target=s.controls.audio[p][0].current=0.f;
        s.controls.audio[p][1].target=s.controls.audio[p][1].current=0.f;
    }
    s.controls.audio[2][1].mode=2;s.controls.audio[2][0].target=s.controls.audio[2][0].current=-5.f;s.controls.audio[2][1].target=s.controls.audio[2][1].current=0.f;
    s.controls.external[3].target=s.controls.external[3].current=float(seed&1u);
    for(unsigned i=4;i<7;++i)s.controls.external[i].target=s.controls.external[i].current=float((seed>>(i-4))&1u);
    for(unsigned p=0;p<2;++p)for(unsigned i=3;i<6;++i)s.controls.mono[p][i].target=s.controls.mono[p][i].current=float((seed>>(i-3))&1u);
    for(unsigned i=0;i<5;++i){s.front0.raw[i]=.1875f+i*.125f;s.front1.raw[i]=.21875f+i*.125f;}
    for(unsigned i=5;i<8;++i){s.front0.raw[i]=float((seed>>(i-5))&1u);s.front1.raw[i]=float(((seed^7u)>>(i-5))&1u);}
    s.back0.raw={.25f,.5f,.625f,.75f};s.back1.raw={.28125f,.53125f,.65625f,.78125f};
    s.front0.postGain=s.front1.postGain=1.f;s.back0.preGain=s.back1.preGain=1.f;s.back0.postGain=s.back1.postGain=1.f;
    s.levels0={.44668356f,7.9432826f};s.levels1={.39810717f,7.0794578f};
    if(controlOnly){s.levels0={word(0x7fcb0001),word(0xffcb0002)};s.levels1={word(0x7fcb0003),word(0xffcb0004)};}
    for(unsigned p=0;p<3;++p)for(unsigned i=0;i<2;++i)s.audioTiming[p][i]={p==1?44100.f:48000.f,i?.33333334f:3.5f};
    for(unsigned p=0;p<3;++p){ref::gain(s,p,0)={controlOnly?word(0x7fcc0000u+p):.875f,1.f,64.f};ref::gain(s,p,1)={controlOnly?word(0xffcc0000u+p):1.f,1.f,32.f};}
    auto& selector=s.controls.selector;selector.requested=seed&1u;selector.current=(seed>>1)&1u;selector.pending=seed%3?1:0;
    for(unsigned p=0;p<2;++p){selector.timing[p]={48000.f,2.5f};selector.fade[p]={controlOnly?word(0x7fcd0000u+p):float(p==unsigned(selector.current)),float(p==unsigned(selector.requested)),64.f};}
    stage0<2>(s.path0.front,seed+1,controlOnly);stage0<1>(s.path0.back,seed+2,controlOnly);
    stage1(s.path1.front,seed+3,controlOnly);stage1(s.path1.back,seed+4,controlOnly);
    for(unsigned i=0;i<64;++i){s.path1.frontScratch[i]=word(0x7fce0000u+i);s.path1.backScratch[i]=word(0xffce0000u+i);}
    s.path0.frontFrame.categories.fill(0xd3d3d3d3u);s.path1.frontFrame.categories.fill(0xe4e4e4e4u);
    for(auto& f:s.path0.frontFrame.embedding)f=word(0x7fcf0001);for(auto& f:s.path0.frontFrame.inputs)f=word(0xffcf0001);
    for(auto& f:s.path1.frontFrame.embedding)f=word(0x7fcf0002);for(auto& f:s.path1.frontFrame.inputs)f=word(0xffcf0002);
    return s;
}
template<class Model>void poisonUnread(Model& m,bool allNetwork){
    for(auto& f:m.initialHidden)f=word(0x7fd00001);
    if constexpr(std::tuple_size_v<decltype(m.hyperWeights)> == 2176)for(auto& f:m.embeddings)f=word(0xffd00002);
    if(allNetwork){auto& n=m.network;for(auto& f:n.input)f=word(0x7fd10001);for(auto& f:n.recurrentFirst)f=word(0x7fd10002);
        for(auto& f:n.output)f=word(0x7fd10003);for(auto& f:n.biases)f=word(0x7fd10004);n.outputBias=word(0x7fd10005);
        if constexpr(requires{n.inputUpper;}){for(auto& f:n.inputUpper)f=word(0x7fd10006);for(auto& f:n.recurrentUpper)f=word(0x7fd10007);}
        else{for(auto& f:n.inputHigher)f=word(0x7fd10008);for(auto& f:n.recurrentHigher)f=word(0x7fd10009);}
    }
}
template<unsigned Layers>bool preserved0(const amps::LeadNeuralState& a,const amps::LeadNeuralState& b){
    return same(a.condition.currentScale,b.condition.currentScale)&&same(a.condition.currentOffset,b.condition.currentOffset)&&same(a.recurrent,b.recurrent)
        &&std::memcmp(a.condition.targetScale.data()+Layers*96,b.condition.targetScale.data()+Layers*96,(288-Layers*96)*4)==0
        &&std::memcmp(a.condition.targetOffset.data()+Layers*96,b.condition.targetOffset.data()+Layers*96,(288-Layers*96)*4)==0;
}
bool preserved1(const amps::LeadAlternateState& a,const amps::LeadAlternateState& b){return same(a.recurrent.scale,b.recurrent.scale)&&same(a.recurrent.bias,b.recurrent.bias)&&same(a.recurrent.hidden,b.recurrent.hidden);}
bool preserved(const State& a,const State& b){
    if(!same(a.levels0,b.levels0)||!same(a.levels1,b.levels1)||!same(a.audioTiming,b.audioTiming)||!same(a.controls.selector.timing,b.controls.selector.timing))return false;
    for(unsigned p=0;p<3;++p)for(unsigned i=0;i<2;++i){auto x=a,y=b;if(bits(ref::gain(x,p,i).current)!=bits(ref::gain(y,p,i).current))return false;}
    for(unsigned p=0;p<2;++p)if(bits(a.controls.selector.fade[p].current)!=bits(b.controls.selector.fade[p].current))return false;
    const auto* x=reinterpret_cast<const unsigned char*>(&a.controls);const auto* y=reinterpret_cast<const unsigned char*>(&b.controls);
    for(unsigned i=0;i<67;++i)if(std::memcmp(x+i*64,y+i*64,40)||std::memcmp(x+i*64+45,y+i*64+45,7))return false;
    return preserved0<2>(a.path0.front,b.path0.front)&&preserved0<1>(a.path0.back,b.path0.back)&&preserved1(a.path1.front,b.path1.front)&&preserved1(a.path1.back,b.path1.back)
        &&same(a.path1.frontScratch,b.path1.frontScratch)&&same(a.path1.backScratch,b.path1.backScratch);
}
bool finiteTargets(const State& s){
    const auto p0=[](const amps::LeadNeuralState& n,unsigned k){for(unsigned i=0;i<k;++i)if(!std::isfinite(n.condition.targetScale[i])||!std::isfinite(n.condition.targetOffset[i]))return false;
        for(float x:n.features)if(!std::isfinite(x))return false;for(float x:n.hyperScratch)if(!std::isfinite(x))return false;return true;};
    const auto p1=[](const amps::LeadAlternateState& n){for(unsigned i=0;i<144;++i)if(!std::isfinite(n.recurrent.targetScale[i])||!std::isfinite(n.recurrent.targetBias[i]))return false;
        for(float x:n.features)if(!std::isfinite(x))return false;for(float x:n.hyperScratch)if(!std::isfinite(x))return false;return true;};
    return p0(s.path0.front,192)&&p0(s.path0.back,96)&&p1(s.path1.front)&&p1(s.path1.back);
}
void masks(const State& s){const auto mark=[](const auto& c,unsigned long long& mask){if(c[0]<2&&c[1]<2&&c[2]<2)mask|=1ull<<(c[0]+2u*(c[1]+2u*c[2]));};mark(s.path0.frontFrame.categories,categoryMask0);mark(s.path1.frontFrame.categories,categoryMask1);}
void checkControl(Guarded<State>& a,Guarded<State>& r,Guarded<Work>& w,const Models& model,bool force,std::uint64_t mode){
    const auto before=a.value;ref::control(r.value,model.view(),force);
    expect(force?mac::forcePreparedLeadOwnerStages(model.view(),a.value,w.value):mac::advancePreparedLeadOwner32(model.view(),a.value,w.value),"complete prepared control pass accepted");
    expect(same(a.value,r.value),"whole22392B exact independent OWN reference after control pass");
    expect(preserved(before,a.value),"all currents/hidden/scratches/tails/eightgaincurrents/metadata/timing/levels preserved");
    expect(finiteTargets(a.value),"all4writtenconditioners finite in admitted corpus");expect(a.intact()&&r.intact()&&w.intact(),"owner/reference/Work canaries intact");
    expect(fpcr()==mode,"control FPCR preserved");masks(a.value);++controls;forces+=force;comparedBytes+=sizeof(State);
}
void controlOnly(const Models& model,std::uint64_t mode){
    for(unsigned seed=0;seed<8;++seed)for(bool force:{false,true}){Guarded<State>a,r;Guarded<Work>w;a.value=r.value=initial(seed,true);
        // Without a callback, old delivered cache is authoritative; current
        // fields deliberately disagree. Derived gains and levels are unread.
        if(!force){for(auto* n:nodes(a.value))n->current=-.25f;a.value.front0.postGain=a.value.front1.postGain=INFINITY;r.value=a.value;}
        expect(!finiteTargets(a.value),"first prepared pass receives old NaN targets/features,not precleaned");++poisonEntries;
        const auto oldRaw0=a.value.front0.raw,oldRaw1=a.value.front1.raw;const auto oldBack0=a.value.back0.raw,oldBack1=a.value.back1.raw;
        checkControl(a,r,w,model,force,mode);
        if(!force){expect(same(a.value.front0.raw,oldRaw0)&&same(a.value.front1.raw,oldRaw1)&&same(a.value.back0.raw,oldBack0)&&same(a.value.back1.raw,oldBack1),"clean nodes preserve all deliveredRaw values despite different current fields");
            expect(std::isinf(a.value.front0.postGain)&&std::isnan(a.value.path0.outputGain.current),"control success does not claim Active readiness or scan unread fields");++cleanWitnesses;}
    }
}
Audio input(unsigned id){Audio a{};for(unsigned i=0;i<32;++i)a[i]=sample(i+id*32,19)*2.f;
    if(id%11==0)a.fill(0.f);if(id%11==1){a.fill(-0.f);a[id%32]=.375f;}if(id%11==2)for(unsigned i=0;i<32;++i)a[i]=word((i+1u)|((i&1u)<<31));return a;
}
void invalidateSelectedOldCondition(State& s,unsigned path){
    if(path==0){for(auto pair:{std::pair{&s.path0.front,192u},std::pair{&s.path0.back,96u}}){
        for(unsigned i=0;i<pair.second;++i){pair.first->condition.targetScale[i]=word(0x7fd50000u+i);pair.first->condition.targetOffset[i]=word(0xffd50000u+i);}
        for(auto& f:pair.first->features)f=word(0x7fd60001);for(auto& f:pair.first->hyperScratch)f=word(0xffd60001);
    }}else for(auto* n:{&s.path1.front,&s.path1.back}){
        for(unsigned i=0;i<144;++i){n->recurrent.targetScale[i]=word(0x7fd70000u+i);n->recurrent.targetBias[i]=word(0xffd70000u+i);}
        for(auto& f:n->features)f=word(0x7fd80001);for(auto& f:n->hyperScratch)f=word(0xffd80001);
    }
}
void programs(const Models& model,std::uint64_t mode){
    for(unsigned seed=0;seed<4;++seed){Guarded<State>a,r;Guarded<Work>w;a.value=r.value=initial(11+seed,false);
        for(unsigned block=0;block<64;++block){
            if(block%7==0)for(unsigned id=13;id<=22;++id){float v=.0625f*float((id*3+block+seed*5)%16);
                if(id==15||id==16)v=((block/7+seed+id)&1u)?1.f:0.f;
                expect(mac::forwardLeadPublicCurrent(id,v,a.value.controls),"public physical-current event accepted");ref::publicCurrent(r.value,id,v);++events;}
            if(block%9==0)for(unsigned id:{2u,3u,4u}){const float v=id==3?float((block/9+seed)&1u):id==4?float((block/9+seed/2)&1u):.5f;
                expect(mac::setStarParameter64Target(a.value.controls.external[id],v),"explicit internal target event");ownedStarReference::target(&r.value.controls.external[id],v);}
            const bool force=block==0||block==31||block==63;
            if(block==0){expect(!finiteTargets(a.value),"first program control sees poisoned old conditioner state");++poisonEntries;}
            checkControl(a,r,w,model,force,mode);
            const unsigned path=(block/3+seed)&1u;const auto in=input(block+seed*7);Audio out{},expected{};
            // OWN interposition probe: Active must refresh its own targets/
            // features even after a preceding successful owner condition pass.
            if(block%13==0){invalidateSelectedOldCondition(a.value,path);invalidateSelectedOldCondition(r.value,path);++bodyRefreshProbes;}
            const auto before=a.value;
            ref::active(r.value,model.view(),path,in,expected);
            const bool ok=path==0?mac::processLeadPath0ActiveBlock32(in.data(),out.data(),a.value.front0,a.value.back0,a.value.levels0,model.front0,model.back0,a.value.path0)
                :mac::processLeadPath1ActiveBlock32(in.data(),out.data(),a.value.front1,a.value.back1,a.value.levels1,model.front1,model.back1,a.value.path1);
            expect(ok,"explicit chosen prepared Active body after owner pass accepted");
            mac::processMonoGainBlock32(out.data(),a.value.externalOutputGain);mac::processMonoGainBlock32(out.data(),a.value.externalPolarityGain);
            expect(same(a.value,r.value)&&same(out,expected),"wholeowner22392B+audio128B exact independent OWN control->condition->Active->externalgain");
            expect(path==0?same(a.value.path1,before.path1):same(a.value.path0,before.path0),"unchosen path neural/gain/frame state unchanged by explicit Active");++inactiveConditions;
            expect(a.intact()&&r.intact()&&w.intact(),"composed owner/Work canaries");for(float x:out)expect(std::isfinite(x),"admitted composed audio finite");expect(fpcr()==mode,"body FPCR preserved");
            ++blocks;comparedBytes+=sizeof(State)+128;
        }
    }
}
void reject(State state,const Models& model,bool force,std::uint64_t mode){
    Guarded<State>s;Guarded<Work>w;s.value=state;
    expect(!(force?mac::forcePreparedLeadOwnerStages(model.view(),s.value,w.value):mac::advancePreparedLeadOwner32(model.view(),s.value,w.value)),"invalid prepared pass rejected");
    expect(same(s.value,state)&&s.intact()&&w.intact(),"rejection preserves entireowner22392B and canaries;Work payload maychange");expect(fpcr()==mode,"rejection FPCR preserved");++rejected;
}
void guards(Models& mutableModel,std::uint64_t mode){
    auto base=initial(0,true);for(unsigned i=5;i<8;++i)base.front1.raw[i]=0.f;
    for(float bad:{word(0x7fd20001),word(0xffd20002),INFINITY,-INFINITY}){
        for(unsigned p=0;p<2;++p){for(unsigned i=0;i<8;++i){auto s=base;(p?s.front1.raw:s.front0.raw)[i]=bad;reject(s,mutableModel,false,mode);}
            for(unsigned i=0;i<4;++i){auto s=base;(p?s.back1.raw:s.back0.raw)[i]=bad;reject(s,mutableModel,false,mode);}}
        auto s=base;s.controls.front[1][7].target=bad;s.controls.front[1][7].dirty=1;reject(s,mutableModel,false,mode);
        for(unsigned p=0;p<2;++p)for(unsigned i=0;i<16;++i){auto& e=p?mutableModel.front1.embeddings[i]:mutableModel.front0.embeddings[i];const float old=e;e=bad;reject(base,mutableModel,false,mode);e=old;}
    }
    for(float v:{2.f,3.5f,std::numeric_limits<float>::max()})for(unsigned p=0;p<2;++p)for(unsigned i=5;i<8;++i){auto s=base;(p?s.front1.raw:s.front0.raw)[i]=v;reject(s,mutableModel,false,mode);}
    for(unsigned slot=0;slot<2;++slot){auto s=base;s.controls.audio[2][slot].dirty=1;s.controls.audio[2][slot].target=slot?1.f:.5f;s.controls.audio[2][slot].remaining=0;
        s.audioTiming[2][slot].sampleRate=word(0x7fd30001);reject(s,mutableModel,false,mode);}
    auto s=base;s.controls.external[12].target=word(0x7fd40001);reject(s,mutableModel,true,mode);
    // Legitimately nested live objects, not type-punned invalid references.
    Guarded<Work>w;w.value.staged=base;const auto before=w.value;
    expect(!mac::advancePreparedLeadOwner32(mutableModel.view(),w.value.staged,w.value),"owner/Work overlap rejected before copy");
    expect(same(w.value,before)&&w.intact(),"overlap guard preserves even Work");++rejected;
}
} // namespace
extern "C" void ownedMacLeadSelectorGainReference(void* raw,unsigned path,float value) noexcept {
    auto& s=*static_cast<mac::LeadPathSelectorControl*>(raw);auto& g=s.fade[path];const auto& t=s.timing[path];std::array<unsigned char,168> carrier{};
    const float tuple[]{t.sampleRate,t.smoothingMilliseconds,g.current,g.target,g.remainingSamples};std::memcpy(carrier.data()+128,tuple,20);
    ownedMacGainLinearTarget(carrier.data(),value);std::memcpy(&g,carrier.data()+136,12);
}
void* operator new(std::size_t n){if(observe.load(std::memory_order_relaxed))++news;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(p&&observe.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){
    RestoreFp restore;auto models=std::make_unique<std::array<Guarded<Models>,3>>();
    for(auto& m:*models){m.value={p0::frontData,p0::backData,p1::frontData,p1::backData};}
    for(unsigned i=0;i<3;++i){auto& m=(*models)[i].value;poisonUnread(m.front0,i!=0);poisonUnread(m.back0,i!=0);poisonUnread(m.front1,i!=0);poisonUnread(m.back1,i!=0);}
    std::array<Digest,3> hashes{};for(unsigned i=0;i<3;++i)hashes[i]=digest(&(*models)[i].value,sizeof(Models));
    observe=true;
    for(auto mode:{std::uint64_t(0),std::uint64_t(1)<<24}){fpcr(mode);controlOnly((*models)[1].value,mode);programs((*models)[0].value,mode);guards((*models)[2].value,mode);}
    observe=false;
    expect(controls==544&&forces==40&&blocks==512&&events==800&&poisonEntries==40,"complete control-only and streaming corpus executed");
    expect(categoryMask0==255&&categoryMask1==255&&cleanWitnesses==16&&inactiveConditions==512&&bodyRefreshProbes==40,"all8rows/cachedclean/inactivepath and repeatedActiveconditioning covered");
    expect(news==0&&deletes==0,"zero observed C++ new/delete in complete numeric corpus");
    for(unsigned i=0;i<3;++i)expect((*models)[i].intact()&&digest(&(*models)[i].value,sizeof(Models))==hashes[i],"all4models immutable,including ignorednetwork/initialHidden/Backembeddings");
    std::printf("checks=%llu failures=%llu controls=%llu force_entries=%llu explicit_body_blocks=%llu audio_frames=%llu public_events=%llu rejected=%llu compared_bytes=%llu poison_entries=%llu clean_cache_witnesses=%llu inactive_path_bodies=%llu body_refresh_probes=%llu category_mask0=%llu category_mask1=%llu owner_bytes=%zu Work_bytes=%zu new=%llu delete=%llu Source_calls=0\n",checks,failures,controls,forces,blocks,blocks*32,events,rejected,comparedBytes,poisonEntries,cleanWitnesses,inactiveConditions,bodyRefreshProbes,categoryMask0,categoryMask1,sizeof(State),sizeof(Work),news.load(),deletes.load());
    return failures?1:0;
}
