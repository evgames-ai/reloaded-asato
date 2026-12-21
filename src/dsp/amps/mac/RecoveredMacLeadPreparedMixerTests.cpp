#include "MacLeadPreparedMixerTestCases.hpp"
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
namespace {
namespace t=ownedLeadMixerTests;namespace mac=t::mac;namespace ref=t::ref;
using t::State;using t::Work;using t::Models;using t::Audio;using t::word;
using Digest=std::array<unsigned char,32>;using Gain=reloaded::dsp::GainState;
std::atomic<bool> observe{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,blocks=0,controls=0,events=0,rejected=0,comparedBytes=0;
unsigned long long body0=0,body1=0,bypass=0,handoffs=0,noPending=0,nonzeroTargetHandoffs=0,epsHandoffs=0;
unsigned long long signedZero=0,branchWitnesses=0,writeBeforeRead=0,ignoredFields=0,lateRollbacks=0;
void expect(bool ok,const char* m){++checks;if(!ok){++failures;if(failures<12)std::fprintf(stderr,"FAIL %s\n",m);}}
template<class T>bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof a)==0;}
std::uint32_t bits(float v){return std::bit_cast<std::uint32_t>(v);}
Digest digest(const void* p,std::size_t n){Digest d{};CC_SHA256(p,static_cast<CC_LONG>(n),d.data());return d;}
std::uint64_t fpcr(){std::uint64_t v;asm volatile("mrs %0,fpcr":"=r"(v));return v;}
void fpcr(std::uint64_t v){asm volatile("msr fpcr,%0"::"r"(v):"memory");}
struct RestoreFp{std::uint64_t value=fpcr();~RestoreFp(){fpcr(value);}};
template<class T>struct Guarded{
    std::array<unsigned char,64> before{};T value{};std::array<unsigned char,64> after{};
    Guarded(){before.fill(0x6b);after.fill(0x93);}
    bool intact()const{for(auto x:before)if(x!=0x6b)return false;for(auto x:after)if(x!=0x93)return false;return true;}
};
struct AudioSpan{
    std::array<float,44> value{};unsigned offset;
    explicit AudioSpan(unsigned alignment):offset(4+alignment%4){value.fill(.3125f);}
    float* data(){return value.data()+offset;}
    bool intact()const{for(unsigned i=0;i<44;++i)if((i<offset||i>=offset+32)&&value[i]!=.3125f)return false;return true;}
};
void externalUnity(State& s){s.owner.externalOutputGain={1.f,1.f,0.f};s.owner.externalPolarityGain={1.f,1.f,0.f};}
bool fixed(const State& a,const State& b,const Audio& input){
    if(a.delayedBranch!=b.delayedBranch||a.alignment.delaySamples!=b.alignment.delaySamples||!same(a.opaque,b.opaque))return false;
    if(b.alignment.writeIndex!=((a.alignment.writeIndex+32)&127u))return false;
    for(unsigned cell=0;cell<128;++cell){const unsigned offset=(cell-a.alignment.writeIndex)&127u;
        if(bits(b.alignment.samples[cell])!=bits(offset<32?input[offset]:a.alignment.samples[cell]))return false;}
    const auto& x=a.owner;const auto& y=b.owner;
    if(std::memcmp(&x.controls,&y.controls,4288)||!same(x.controls.opaqueTail,y.controls.opaqueTail)
       ||!same(x.controls.selector.timing,y.controls.selector.timing)||!same(x.controls.selector.opaque,y.controls.selector.opaque)
       ||x.controls.selector.requested!=y.controls.selector.requested)return false;
    if(!same(x.front0,y.front0)||!same(x.back0,y.back0)||!same(x.front1,y.front1)||!same(x.back1,y.back1)
       ||!same(x.levels0,y.levels0)||!same(x.levels1,y.levels1)||!same(x.audioTiming,y.audioTiming))return false;
    const auto c=x.controls.selector.current;
    if(c!=0&&!same(x.path0,y.path0))return false;if(c!=1&&!same(x.path1,y.path1))return false;
    return bits(x.externalOutputGain.target)==bits(y.externalOutputGain.target)&&bits(x.externalPolarityGain.target)==bits(y.externalPolarityGain.target);
}
Audio compare(Guarded<State>& a,Guarded<State>& r,Guarded<Work>& w,const Models& model,const Audio& in,bool alias,unsigned alignment,std::uint64_t mode){
    const auto before=a.value;Audio expected{};t::reference(r.value,model,in,expected);
    AudioSpan source(alignment),dest(alignment+1);std::memcpy(source.data(),in.data(),128);const auto destBefore=dest.value;
    float* out=alias?source.data():dest.data();
    expect(mac::processPreparedLeadMixerBlock32(source.data(),out,model.view(),a.value,w.value),"prepared Lead submixer accepted");
    expect(same(a.value,r.value)&&std::memcmp(out,expected.data(),128)==0,"whole22920B state+audio128B exact independent OWN reference");
    expect(fixed(before,a.value,in),"ring original-input writes/index and all unselected/control/levels/timing fields preserved");
    expect(a.intact()&&r.intact()&&w.intact()&&source.intact()&&dest.intact(),"all state/Work/audio canaries intact");
    expect(alias?same(dest.value,destBefore):std::memcmp(source.data(),in.data(),128)==0,"unused output or disjoint input preserved");
    expect(fpcr()==mode,"caller FPCR preserved");for(unsigned i=0;i<32;++i)expect(std::isfinite(out[i]),"admitted fixture output finite");
    if(before.owner.controls.selector.current==0)++body0;else if(before.owner.controls.selector.current==1)++body1;else ++bypass;
    if(before.owner.controls.selector.current!=a.value.owner.controls.selector.current)++handoffs;
    Audio result{};std::memcpy(result.data(),out,128);++blocks;comparedBytes+=sizeof(State)+128;return result;
}
void fresh(const Models& model,std::uint64_t mode){
    constexpr std::uint32_t delays[]{0,1,31,32,127,128,129,0xffffffffu};unsigned id=0;
    for(int c:{0,1,2,-7})for(unsigned branch=0;branch<2;++branch)for(auto delay:delays)for(unsigned index:{0u,31u,127u})for(bool alias:{false,true}){
        Guarded<State>a,r;Guarded<Work>w;a.value=t::initial(model,id,c);a.value.delayedBranch=branch;a.value.alignment.delaySamples=delay;a.value.alignment.writeIndex=index;r.value=a.value;
        compare(a,r,w,model,t::input(id+13),alias,id%4,mode);++id;
    }
}
void streams(const Models& model,std::uint64_t mode){
    for(unsigned seed=0;seed<4;++seed)for(bool alias:{false,true}){Guarded<State>a,r;Guarded<Work>w;Guarded<mac::LeadPreparedOwnerWork>cw;
        a.value=r.value=t::initial(model,19+seed,int(seed&1u));
        for(unsigned frame=0;frame<96;++frame){
            if(frame%11==0)for(unsigned id=13;id<=22;++id){float v=.0625f*float((id*3+frame+seed)%16);if(id==15||id==16)v=((frame/11+id+seed)&1u)?1.f:0.f;
                expect(mac::forwardLeadPublicCurrent(id,v,a.value.owner.controls),"stream public-current event");ref::publicCurrent(r.value.owner,id,v);++events;}
            if(frame%13==0){const float v=float((frame/13+seed)&1u);expect(mac::deliverLeadExternalCurrent(3,v,a.value.owner.controls),"stream selector current event");ref::externalCurrent(r.value.owner,3,v);++events;}
            const bool force=frame==0||frame==37||frame==73;ref::control(r.value.owner,model.view(),force);
            expect(force?mac::forcePreparedLeadOwnerStages(model.view(),a.value.owner,cw.value):mac::advancePreparedLeadOwner32(model.view(),a.value.owner,cw.value),"complete owner control pass before submixer");
            expect(same(a.value,r.value)&&cw.intact(),"all22920B after separate control pass exact OWN");++controls;comparedBytes+=sizeof(State);
            compare(a,r,w,model,t::input(frame+seed*7),alias,frame%4,mode);
        }
    }
}
void corners(const Models& model,std::uint64_t mode){
    for(int old:{0,1}){
        Guarded<State>a,r;Guarded<Work>w;a.value=t::initial(model,41+old,old);auto& sel=a.value.owner.controls.selector;
        sel.requested=1-old;sel.pending=0;sel.fade[old]={.75f,.5f,0.f};sel.fade[1-old]={0.f,0.f,0.f};r.value=a.value;
        compare(a,r,w,model,t::input(71),false,0,mode);
        expect(a.value.owner.controls.selector.current==1-old&&a.value.owner.controls.selector.pending==0,"tail switches with pending0 and old targetNONZERO");++noPending;++nonzeroTargetHandoffs;
        expect(a.value.owner.controls.selector.fade[1-old].target==1.f,"tail schedules incoming target1 after audio");
        compare(a,r,w,model,t::input(72),true,1,mode);
    }
    {Guarded<State>a,r;Guarded<Work>w;a.value=t::initial(model,47,0);auto& sel=a.value.owner.controls.selector;
        sel.requested=1;sel.pending=0;sel.fade[0]={1.f-1.8e-5f,1.f,64.f};sel.fade[1]={0.f,0.f,0.f};r.value=a.value;
        compare(a,r,w,model,t::input(73),false,2,mode);
        expect(a.value.owner.controls.selector.current==1&&a.value.owner.controls.selector.fade[0].remainingSamples==32.f,"tail uses advanced fade EPS completion before countdownzero");++epsHandoffs;}
    {Guarded<State>a,r;Guarded<Work>w;a.value=t::initial(model,49,0);auto& sel=a.value.owner.controls.selector;
        sel.requested=1;sel.pending=0;sel.fade[0]={0.f,0.f,0.f};sel.fade[1]={0.f,1.f+4e-6f,64.f};sel.timing[1]={word(0x7fc12345),INFINITY};const auto target=sel.fade[1].target;r.value=a.value;
        compare(a,r,w,model,t::input(74),false,3,mode);
        expect(a.value.owner.controls.selector.current==1&&bits(a.value.owner.controls.selector.fade[1].target)==bits(target),"incoming epsilon duplicate keeps target bits and ignores invalid timing");++ignoredFields;}
    for(unsigned branch=0;branch<2;++branch){Guarded<State>a,r;Guarded<Work>w;a.value=t::initial(model,51,2);externalUnity(a.value);
        a.value.delayedBranch=branch;a.value.alignment.writeIndex=0;a.value.alignment.delaySamples=32;a.value.alignment.samples.fill(7.f);
        a.value.owner.controls.selector.fade[0]={1.f,1.f,0.f};a.value.owner.controls.selector.fade[1]={2.f,2.f,0.f};r.value=a.value;Audio in{};in.fill(1.f);
        const auto out=compare(a,r,w,model,in,false,branch,mode);for(float x:out)expect(x==(branch?15.f:9.f),"one selected delay branch,othercopyunmodified");++branchWitnesses;}
    for(unsigned branch=0;branch<2;++branch)for(auto delay:{0u,128u}){Guarded<State>a,r;Guarded<Work>w;a.value=t::initial(model,53,2);externalUnity(a.value);
        a.value.delayedBranch=branch;a.value.alignment.writeIndex=127;a.value.alignment.delaySamples=delay;for(unsigned i=0;i<128;++i)a.value.alignment.samples[i]=word(0x7fc20000u+i);
        a.value.owner.controls.selector.fade[0]={1.f,1.f,0.f};a.value.owner.controls.selector.fade[1]={0.f,0.f,0.f};r.value=a.value;const auto in=t::input(75);
        const auto out=compare(a,r,w,model,in,true,branch,mode);expect(same(out,in),"zero-modulo delay writes before reading,unreadNaNhistoryallowed");++writeBeforeRead;}
    {Guarded<State>a,r;Guarded<Work>w;a.value=t::initial(model,59,-7);externalUnity(a.value);a.value.alignment.delaySamples=0;
        a.value.owner.controls.selector.fade[0]={1.f,1.f,0.f};a.value.owner.controls.selector.fade[1]={1.f,1.f,0.f};r.value=a.value;Audio in{};in.fill(-0.f);
        const auto out=compare(a,r,w,model,in,false,0,mode);for(float x:out)expect(bits(x)==0x80000000u,"PATH1+PATH0 retains -0;no initial+0 seed");++signedZero;}
    {Guarded<State>a,r;Guarded<Work>w;a.value=t::initial(model,61,2);a.value.alignment.delaySamples=0;
        a.value.owner.controls.selector.fade[0]={1.f,1.f,0.f};a.value.owner.controls.selector.fade[1]={1.f,1.f,0.f};a.value.owner.externalOutputGain={.5f,.5f,0.f};a.value.owner.externalPolarityGain={-1.f,-1.f,0.f};r.value=a.value;
        Audio in{};in.fill(1.f);const auto out=compare(a,r,w,model,in,false,0,mode);for(float x:out)expect(x==-1.f,"external output/polarity ONCE after bothfades/mix");}
}
template<class Model>void poisonNetwork(Model& m){auto& n=m.network;for(auto& f:n.input)f=word(0x7fc30001);for(auto& f:n.recurrentFirst)f=word(0x7fc30002);for(auto& f:n.output)f=word(0x7fc30003);for(auto& f:n.biases)f=word(0x7fc30004);n.outputBias=word(0x7fc30005);
    if constexpr(requires{n.inputUpper;}){for(auto& f:n.inputUpper)f=word(0x7fc30006);for(auto& f:n.recurrentUpper)f=word(0x7fc30007);}else{for(auto& f:n.inputHigher)f=word(0x7fc30008);for(auto& f:n.recurrentHigher)f=word(0x7fc30009);}}
void ignored(const std::array<Guarded<Models>,4>& models,std::uint64_t mode){
    for(unsigned kind=1;kind<4;++kind){const int current=kind==1?1:kind==2?0:2;const auto& m=models[kind].value;Guarded<State>a,r;Guarded<Work>w;a.value=t::initial(m,67+kind,current);
        const auto poison=[&](unsigned path){if(path==0){a.value.owner.levels0={word(0x7fc40001),INFINITY};a.value.owner.front0.raw.fill(word(0x7fc40002));a.value.owner.path0.outputGain.current=word(0x7fc40003);}
            else{a.value.owner.levels1={word(0x7fc40001),INFINITY};a.value.owner.front1.raw.fill(word(0x7fc40002));a.value.owner.path1.outputGain.current=word(0x7fc40003);}};
        if(current!=0)poison(0);if(current!=1)poison(1);
        for(auto& group:a.value.owner.audioTiming)for(auto& time:group)time={word(0x7fc40004),INFINITY};
        a.value.owner.controls.selector.timing[0]={word(0x7fc40005),INFINITY};a.value.owner.controls.selector.timing[1]={word(0x7fc40006),INFINITY};
        r.value=a.value;compare(a,r,w,m,t::input(79),false,kind,mode);++ignoredFields;
    }
}
void reject(Guarded<State>& s,Guarded<Work>& w,const Models& m,const float* in,float* out,Guarded<Audio>& originalIn,Guarded<Audio>& originalOut,std::uint64_t mode){
    const auto before=s.value;const auto ib=originalIn.value,ob=originalOut.value;
    expect(!mac::processPreparedLeadMixerBlock32(in,out,m.view(),s.value,w.value),"invalid submixer invocation rejected");
    expect(same(s.value,before)&&same(originalIn.value,ib)&&same(originalOut.value,ob),"whole22920B state andbothcaller audio preservedonreject");
    expect(s.intact()&&w.intact()&&originalIn.intact()&&originalOut.intact(),"rejection state/Work/audio canaries");expect(fpcr()==mode,"rejection FPCR preserved");++rejected;
}
void guards(const Models& m,std::uint64_t mode){
    Guarded<State>s;Guarded<Work>w;Guarded<Audio>in,out;const auto base=t::initial(m,71,0);s.value=base;in.value=t::input(81);
    const auto call=[&](const float* ip=nullptr,float* op=nullptr){reject(s,w,m,ip?ip:in.value.data(),op?op:out.value.data(),in,out,mode);};
    for(float bad:{word(0x7fc50001),word(0xffc50002),INFINITY,-INFINITY}){
        s.value=base; // Isolate every input class from earlier bad Raw state.
        for(auto& v:in.value){const float old=v;v=bad;call();v=old;}
        for(unsigned group=0;group<4;++group)for(unsigned field=0;field<3;++field){s.value=base;Gain* g=group<2?&s.value.owner.controls.selector.fade[group]:group==2?&s.value.owner.externalOutputGain:&s.value.owner.externalPolarityGain;
            (field==0?g->current:field==1?g->target:g->remainingSamples)=bad;call();}
        for(unsigned path=0;path<2;++path)for(unsigned raw=0;raw<12;++raw){s.value=base;s.value.owner.controls.selector.current=s.value.owner.controls.selector.requested=int(path);
            if(raw<8)(path?s.value.owner.front1.raw:s.value.owner.front0.raw)[raw]=bad;else(path?s.value.owner.back1.raw:s.value.owner.back0.raw)[raw-8]=bad;call();}
    }
    for(unsigned branch:{2u,~0u}){s.value=base;s.value.delayedBranch=branch;call();}
    for(unsigned index:{128u,~0u}){s.value=base;s.value.alignment.writeIndex=index;call();}
    s.value=base;reject(s,w,m,nullptr,out.value.data(),in,out,mode);reject(s,w,m,in.value.data(),nullptr,in,out,mode);
    call(reinterpret_cast<const float*>(UINTPTR_MAX-3u));call(in.value.data(),reinterpret_cast<float*>(UINTPTR_MAX-3u));
    call(reinterpret_cast<const float*>(reinterpret_cast<const unsigned char*>(in.value.data())+1));
    call(in.value.data(),reinterpret_cast<float*>(reinterpret_cast<unsigned char*>(out.value.data())+1));
    call(in.value.data(),in.value.data()+1);call(in.value.data()+1,in.value.data());
    call(s.value.owner.path0.front.hyperScratch.data());call(in.value.data(),s.value.owner.path0.front.hyperScratch.data());
    call(w.value.mixed.data());call(in.value.data(),w.value.mixed.data());
    call(m.front0.hyperWeights.data());call(in.value.data(),const_cast<float*>(m.front0.hyperWeights.data()));
    call(m.front1.hyperWeights.data());call(in.value.data(),const_cast<float*>(m.front1.hyperWeights.data()));
    s.value=base;s.value.alignment.delaySamples=1;s.value.alignment.samples[(s.value.alignment.writeIndex-1)&127u]=word(0x7fc60001);call();
    // Body rejection occurs after the staged history advanced.
    s.value=base;s.value.owner.front0.raw[5]=2.f;call();expect(w.value.staged.alignment.writeIndex==((base.alignment.writeIndex+32)&127u),"Work shows ring advancedbefore bodyrejection");++lateRollbacks;
    // Incoming scheduler failure is after body/fades/mix. Original state and
    // caller audio stay intact; staged GRU/ring prove this was a late path.
    s.value=base;s.value.owner.controls.selector.requested=1;s.value.owner.controls.selector.pending=0;
    s.value.owner.controls.selector.fade[0]={0.f,0.f,0.f};s.value.owner.controls.selector.fade[1]={0.f,0.f,0.f};s.value.owner.controls.selector.timing[1].sampleRate=word(0x7fc70001);
    const auto oldNeural=s.value.owner.path0;call();
    expect(w.value.staged.owner.controls.selector.current==1&&!same(w.value.staged.owner.path0,oldNeural),"Work shows body+handoff before incoming schedulerrejection");++lateRollbacks;
    Guarded<Work>alias;alias.value.staged=base;const auto old=alias.value;const auto ob=out.value;
    expect(!mac::processPreparedLeadMixerBlock32(in.value.data(),out.value.data(),m.view(),alias.value.staged,alias.value),"legal nested owner/Work alias rejected");
    expect(same(alias.value,old)&&same(out.value,ob)&&alias.intact(),"alias rejection precedes evencopytoWork");++rejected;
}
} // namespace
extern "C" void ownedMacLeadSelectorGainReference(void* raw,unsigned path,float value) noexcept {
    auto& s=*static_cast<mac::LeadPathSelectorControl*>(raw);auto& g=s.fade[path];const auto& time=s.timing[path];std::array<unsigned char,168> carrier{};
    const float tuple[]{time.sampleRate,time.smoothingMilliseconds,g.current,g.target,g.remainingSamples};std::memcpy(carrier.data()+128,tuple,20);
    ownedMacGainLinearTarget(carrier.data(),value);std::memcpy(&g,carrier.data()+136,12);
}
void* operator new(std::size_t n){if(observe.load(std::memory_order_relaxed))++news;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(p&&observe.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){
    RestoreFp restore;auto models=std::make_unique<std::array<Guarded<Models>,4>>();
    for(auto& m:*models)m.value={t::data0::frontData,t::data0::backData,t::data1::frontData,t::data1::backData};
    poisonNetwork((*models)[1].value.front0);poisonNetwork((*models)[1].value.back0);
    poisonNetwork((*models)[2].value.front1);poisonNetwork((*models)[2].value.back1);
    poisonNetwork((*models)[3].value.front0);poisonNetwork((*models)[3].value.back0);poisonNetwork((*models)[3].value.front1);poisonNetwork((*models)[3].value.back1);
    std::array<Digest,4> hashes{};for(unsigned i=0;i<4;++i)hashes[i]=digest(&(*models)[i].value,sizeof(Models));
    observe=true;
    for(auto mode:{std::uint64_t(0),std::uint64_t(1)<<24}){fpcr(mode);fresh((*models)[0].value,mode);streams((*models)[0].value,mode);corners((*models)[0].value,mode);ignored(*models,mode);guards((*models)[0].value,mode);}
    observe=false;
    expect(controls==1536&&events==1568,"entire separate control/eventstream completed");
    expect(noPending==4&&nonzeroTargetHandoffs==4&&epsHandoffs==2&&signedZero==2&&branchWitnesses==4&&writeBeforeRead==8&&ignoredFields==8&&lateRollbacks==4,"all boundary witnesses executed");
    expect(body0&&body1&&bypass&&handoffs,"both bodies,bypass andpostaudiohandoff exercised");expect(news==0&&deletes==0,"zero observed C++ new/delete in mixer/control/reference corpus");
    for(unsigned i=0;i<4;++i)expect((*models)[i].intact()&&digest(&(*models)[i].value,sizeof(Models))==hashes[i],"all4models immutable withunusedpoisonpreserved");
    std::printf("checks=%llu failures=%llu mixer_blocks=%llu audio_frames=%llu control_passes=%llu public_selector_events=%llu rejected=%llu compared_bytes=%llu body0=%llu body1=%llu bypass=%llu handoffs=%llu pending0_handoffs=%llu nonzero_target_handoffs=%llu eps_handoffs=%llu signedzero_witnesses=%llu branch_witnesses=%llu write_before_read=%llu ignored_cases=%llu late_rollback_witnesses=%llu state_bytes=%zu Work_bytes=%zu new=%llu delete=%llu Source_calls=0\n",checks,failures,blocks,blocks*32,controls,events,rejected,comparedBytes,body0,body1,bypass,handoffs,noPending,nonzeroTargetHandoffs,epsHandoffs,signedZero,branchWitnesses,writeBeforeRead,ignoredFields,lateRollbacks,sizeof(State),sizeof(Work),news.load(),deletes.load());
    return failures?1:0;
}
