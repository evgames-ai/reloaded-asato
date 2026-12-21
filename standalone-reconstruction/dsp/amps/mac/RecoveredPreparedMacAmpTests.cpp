#include "PreparedMacAmpOwnedReference.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <limits>
#include <memory>
#include <new>

namespace {
namespace q=ownedMacAmpTest;namespace mac=q::mac;namespace t=q::t;
using q::State;using q::Work;using q::Models;using q::Values;using q::Audio;
std::atomic<bool> observe{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,freshes=0,warms=0,blocks=0,events=0,rejections=0,compared=0,orders=0,ramps=0;
unsigned long long bodyCounts[3]{},pathCounts[2]{},lateWork=0,ignored=0,ignoredClean=0;
void expect(bool b,const char* why){++checks;if(!b){++failures;if(failures<18)std::fprintf(stderr,"FAIL %s\n",why);}}
template<class T>bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof a)==0;}
template<class T>auto digest(const T& o){std::array<unsigned char,32>d{};CC_SHA256(&o,sizeof o,d.data());return d;}
std::uint64_t fpcr(){std::uint64_t v;asm volatile("mrs %0,fpcr":"=r"(v));return v;}
void fpcr(std::uint64_t v){asm volatile("msr fpcr,%0"::"r"(v):"memory");}
struct Restore{std::uint64_t value=fpcr();~Restore(){fpcr(value);}};
template<class T>struct Guarded{
    std::array<unsigned char,64> before{};T value{};std::array<unsigned char,64> after{};
    Guarded(){before.fill(0xac);after.fill(0x53);}
    bool intact()const{for(auto v:before)if(v!=0xac)return false;for(auto v:after)if(v!=0x53)return false;return true;}
};
State raw(unsigned seed){State s{};auto* p=reinterpret_cast<unsigned char*>(&s);std::uint32_t x=0x628a39d1+seed*7919;
    for(unsigned i=0;i<sizeof s;++i){x=1664525u*x+1013904223u;p[i]=x>>24;}return s;}
struct Fixture{Guarded<State>a,r;Guarded<Work>w;bool intact()const{return a.intact()&&r.intact()&&w.intact();}};
void life(Fixture& f,const Models& m,bool fresh,const Values* v,std::uint64_t mode){
    const auto before=f.a.value;const auto audio=f.w.value.audio;const auto branches=f.w.value.branches;
    q::lifecycle(f.r.value,m,fresh,v);
    const bool ok=fresh?mac::applyFreshPreparedMacAmpLifecycle(*v,m.view(),f.a.value,f.w.value):v?
        mac::applyWarmPreparedMacAmpLifecycle(*v,m.view(),f.a.value,f.w.value):mac::applyWarmPreparedMacAmpLifecycle(m.view(),f.a.value,f.w.value);
    expect(ok&&same(f.a.value,f.r.value),"all State bytes equal independent public/Lead and shared qualified D30/Star lifecycle");compared+=sizeof(State);
    expect(same(f.w.value.audio,audio)&&same(f.w.value.branches,branches),"lifecycle preserves Work audio/branches");
    if(fresh){++freshes;expect(f.a.value.otherPublic[0].steps==0&&f.a.value.lead.owner.controls.external[0].steps==96,"unique public13steps0 and downstream LeadMaster96");}
    else {++warms;expect(same(before.d30Neural.recurrent.scratch,f.a.value.d30Neural.recurrent.scratch)
        &&same(before.starNeural.recurrent.scratch,f.a.value.starNeural.recurrent.scratch)
        &&same(before.lead.owner.path0.front.recurrent.scratch,f.a.value.lead.owner.path0.front.recurrent.scratch)
        &&same(before.lead.owner.path0.back.recurrent.scratch,f.a.value.lead.owner.path0.back.recurrent.scratch)
        &&same(before.lead.owner.path1.frontScratch,f.a.value.lead.owner.path1.frontScratch)&&same(before.lead.owner.path1.backScratch,f.a.value.lead.owner.path1.backScratch),"warm keeps all recurrent scratches,not a cold reseed");
        expect(f.a.value.lead.alignment.writeIndex==before.lead.alignment.writeIndex&&f.a.value.lead.alignment.delaySamples==before.lead.alignment.delaySamples
            &&f.a.value.lead.delayedBranch==before.lead.delayedBranch,"warm preserves internal ring fields");}
    for(const auto& ring:f.a.value.router.alignment)for(float x:ring.samples)expect(std::bit_cast<unsigned>(x)==0,"outer history cleared by prepare");
    for(float x:f.a.value.lead.alignment.samples)expect(std::bit_cast<unsigned>(x)==0,"ONE internal Lead history cleared by prepare");
    expect(f.intact()&&fpcr()==mode,"lifecycle canaries/FPCR");
}
void set(Fixture& f,const Values& v){for(unsigned id=0;id<24;++id){
    expect(mac::setPreparedMacAmpTarget(f.a.value,static_cast<q::pe::AmpParameterId>(id),v[id]),"physical event accepted without dispatch");
    ownedStarReference::target(&q::publicNode(f.r.value,id),v[id]);++events;
}expect(same(f.a.value,f.r.value),"all physical events exact OWN A64 setter");}
void setup(Fixture& f,const Models& m,unsigned selected,unsigned path,unsigned seed,std::uint64_t mode){
    f.a.value=f.r.value=raw(seed);const auto v=q::values(selected,seed);life(f,m,true,&v,mode);
    if(path){
        expect(mac::setStarParameter64Target(f.a.value.lead.owner.controls.external[3],1.f),"explicit OWN internal E3 target for path1 fixture");
        ownedStarReference::target(&f.r.value.lead.owner.controls.external[3],1.f);
        expect(mac::deliverLeadExternalCurrent(3,1.f,f.a.value.lead.owner.controls),"explicit OWN E3current delivery fixture");q::leadRef::externalCurrent(f.r.value.lead.owner,3,1.f);
    }
    life(f,m,false,nullptr,mode);expect(f.a.value.router.currentModel==selected&&f.a.value.lead.owner.controls.selector.current==static_cast<int>(path),"second explicit warm uses existing requested model/path");
}
void streams(const Models& m,std::uint64_t mode){
    for(unsigned selected=0;selected<3;++selected)for(unsigned path=0;path<2;++path)for(unsigned seed=0;seed<3;++seed){
        Fixture f;setup(f,m,selected,path,seed+17,mode);
        for(unsigned block=0;block<96;++block){
            if(block==49){for(State* s:{&f.a.value,&f.r.value}){s->lead.alignment.writeIndex=37;s->lead.alignment.delaySamples=47;s->lead.delayedBranch=seed&1u;
                    for(unsigned i=0;i<3;++i){s->router.alignment[i].writeIndex=13+i*29;s->router.alignment[i].delaySamples=17+i*47;}}
                life(f,m,false,nullptr,mode);}
            if(block%16==0){auto v=q::values((selected+block/16)%3,seed+block/16);v[3]=.43f+float(block/16)*.01f;v[6]=.47f;v[13]=.53f+float(block/16)*.01f;
                v[16]=float((seed+block/16)&1u);v[22]=-2.f+float(block/16);set(f,v);}
            Guarded<Audio>a;a.value=t::input(block+seed*11);auto expected=a.value;const auto calls=q::process(expected,f.r.value,m);
            expect(mac::processPreparedMacAmpBlock32(a.value.data(),m.view(),f.a.value,f.w.value),"prepared three-Mac-amp block accepts");
            expect(same(f.a.value,f.r.value)&&same(a.value,expected),"complete State/audio exact public/Lead OWN + qualified outer/D30/Star composition");compared+=sizeof(State)+128;
            unsigned sum=0;for(unsigned i=0;i<3;++i){sum+=calls[i];bodyCounts[i]+=calls[i];}
            expect(sum==1,"exactly one amp body,all controls and all3outer rings still run");
            if(calls[2]){const auto p=f.w.value.staged.lead.owner.controls.selector.current;
                // No internal path events during these streams,so entry path is stable.
                if(p==0||p==1)++pathCounts[p];}
            if(block==0){expect(f.a.value.d30Owner.publicD30[3].remaining==255&&f.a.value.starOwner.mono[1].remaining==95
                &&f.a.value.lead.owner.controls.external[0].remaining==95,"global public/D30Master256 and downstreamStar/LeadMaster96 each tick once");++ramps;}
            expect(f.intact()&&a.intact()&&fpcr()==mode,"block canaries/FPCR");for(float x:a.value)expect(std::isfinite(x),"all output finite");++blocks;
        }
    }
}
void rejectProcess(Fixture& f,const Models& m,std::uint64_t mode){
    Guarded<Audio>a;a.value=t::input(7);const auto before=f.a.value;const auto audio=a.value;std::memset(&f.w.value,0x57,sizeof(Work));
    expect(!mac::processPreparedMacAmpBlock32(a.value.data(),m.view(),f.a.value,f.w.value),"invalid prepared block rejected");
    expect(same(before,f.a.value)&&same(audio,a.value)&&f.intact()&&a.intact()&&fpcr()==mode,"all State/audio preserved on refusal");++rejections;
}
void guards(const Models& m,Models& scratch,std::uint64_t mode){
    Fixture f;setup(f,m,2,0,71,mode);const auto base=f.a.value;const auto expected=f.r.value;
    for(auto bits:{0x7fc12345u,0x7f800000u,0xff800000u}){
        const float bad=std::bit_cast<float>(bits);
        for(unsigned id=0;id<24;++id){f.a.value=base;const auto before=f.a.value;expect(!mac::setPreparedMacAmpTarget(f.a.value,static_cast<q::pe::AmpParameterId>(id),bad)&&same(before,f.a.value),"all24nonfiniteevents rejected atomically");++rejections;}
        for(unsigned field=0;field<10;++field){f.a.value=base;
            switch(field){case 0:f.a.value.otherPublic[0].current=bad;break;case 1:f.a.value.otherPublic[0].increment=bad;break;
            case 2:f.a.value.otherPublic[0].target=bad;break;case 3:f.a.value.lead.owner.controls.external[0].increment=bad;f.a.value.lead.owner.controls.external[0].dirty=1;break;
            case 4:f.a.value.lead.owner.levels0.inputLinear=bad;break;case 5:f.a.value.router.alignment[0].samples[99]=bad;break;
            case 6:f.a.value.lead.owner.controls.selector.fade[0].target=bad;break;case 7:f.a.value.lead.owner.externalOutputGain.current=bad;break;
            case 8:f.a.value.router.fadeTiming[2].smoothingMilliseconds=bad;break;case 9:f.a.value.lead.owner.audioTiming[0][0].sampleRate=bad;break;}
            rejectProcess(f,m,mode);}
        f.a.value=base;auto v=q::values(2,1);v[23]=bad;const auto before=f.a.value;
        expect(!mac::applyWarmPreparedMacAmpLifecycle(v,m.view(),f.a.value,f.w.value)&&same(before,f.a.value),"nonfinitephysical24 rejects warm transaction");++rejections;
    }
    // Clean control nodes do not consume increment/target, even if nonfinite.
    // These are accepted ignored fields, not a reason for a whole-state scan.
    for(unsigned k=0;k<4;++k){f.a.value=f.r.value=base;
        for(State* s:{&f.a.value,&f.r.value}){
            if(k<3)s->lead.owner.controls.external[0].increment=std::bit_cast<float>(std::array<unsigned,3>{0x7fc12345u,0x7f800000u,0xff800000u}[k]);
            else s->lead.owner.controls.audio[2][1].target=INFINITY;
        }
        Audio a=t::input(7),b=a;q::process(b,f.r.value,m);
        expect(mac::processPreparedMacAmpBlock32(a.data(),m.view(),f.a.value,f.w.value)&&same(f.a.value,f.r.value)&&same(a,b),"clean unread control fields accepted byte-exactly without implicit force");++ignoredClean;
    }
    // Dirty public13 has finite fields but current+increment overflows. Its
    // rejected tick must not be interpreted as clean/no callback.
    f.a.value=base;auto& n=f.a.value.otherPublic[0];n.dirty=1;n.remaining=1;n.current=n.increment=std::numeric_limits<float>::max();
    rejectProcess(f,m,mode);expect(f.w.value.staged.otherPublic[0].remaining==1,"dirty arithmetic failure retained in Work without decrement");++lateWork;
    // Actual late Owner rejection after both preceding Mac downstreams run.
    f.a.value=base;expect(mac::setPreparedMacAmpTarget(f.a.value,q::pe::AmpParameterId::cleanVolume,.81f),"early public witness event accepted");
    f.a.value.lead.owner.controls.audio[2][1].target=INFINITY;f.a.value.lead.owner.controls.audio[2][1].dirty=1;rejectProcess(f,m,mode);
    expect(f.w.value.staged.d30Owner.nativeCurrent[0]==.81f,"Work proves early phases ran before late Lead refusal");++lateWork;
    // Selected neural currents reject before use; overwritten scratches are not
    // inspected. Poisoned inactive currents can survive an unselected block.
    for(unsigned selected=0;selected<3;++selected){setup(f,m,selected,1,81+selected,mode);for(State* s:{&f.a.value,&f.r.value}){
            for(auto& x:s->d30Neural.recurrent.scratch)x=NAN;for(auto& x:s->starNeural.recurrent.scratch)x=NAN;
            for(auto& x:s->lead.owner.path0.front.recurrent.scratch)x=NAN;for(auto& x:s->lead.owner.path0.back.recurrent.scratch)x=NAN;
            for(auto& x:s->lead.owner.path1.frontScratch)x=NAN;for(auto& x:s->lead.owner.path1.backScratch)x=NAN;
            if(selected!=0)s->d30Neural.condition.currentScale[0]=NAN;
            if(selected!=1)s->starNeural.recurrent.hidden[0]=NAN;
            if(selected!=2)s->lead.owner.path1.front.recurrent.scale[0]=NAN;
            s->lead.owner.path0.front.condition.currentScale[220]=NAN;}
        Audio a=t::input(8),b=a;q::process(b,f.r.value,m);
        expect(mac::processPreparedMacAmpBlock32(a.data(),m.view(),f.a.value,f.w.value)&&same(f.a.value,f.r.value)&&same(a,b),"unselected neural currents/tails and overwritten old scratch poison accepted");++ignored;}
    f.a.value=base;f.a.value.lead.owner.path0.front.condition.currentScale[0]=NAN;rejectProcess(f,m,mode);
    // Models are readonly. Deliberate invalid outputBias is checked by warm
    // prepare after D30/Star staged progress; source would overwrite that bias.
    scratch=m;scratch.lead.front1.network.outputBias=-0.f;f.a.value=base;const auto before=f.a.value;
    expect(!mac::applyWarmPreparedMacAmpLifecycle(scratch.view(),f.a.value,f.w.value)&&same(before,f.a.value),"late model precondition rejects whole warm transaction");++rejections;scratch=m;
    f.w.value.staged=base;const auto workBefore=f.w.value;
    expect(!mac::applyWarmPreparedMacAmpLifecycle(m.view(),f.w.value.staged,f.w.value)&&same(workBefore,f.w.value),"nested State/Work overlap rejects before stores");++rejections;
    f.a.value=base;const auto sBefore=f.a.value;
    expect(!mac::processPreparedMacAmpBlock32(nullptr,m.view(),f.a.value,f.w.value)&&same(sBefore,f.a.value),"null audio rejects before copies");++rejections;
    f.r.value=expected;
}
void ordering(const Models& m,std::uint64_t mode){
    Fixture f;setup(f,m,2,0,91,mode);const auto base=f.a.value;auto v=q::values(1,2);v[22]=6.f;v[16]=1.f;
    for(unsigned wrong=1;wrong<=2;++wrong){f.a.value=f.r.value=base;State inverted=base;life(f,m,false,&v,mode);q::lifecycle(inverted,m,false,&v,wrong);
        expect(!same(f.a.value,inverted),"moving Lead effects after forces or Router snap after public force changes final state");++orders;}
}
} // namespace
extern "C" void ownedMacLeadSelectorGainReference(void* raw,unsigned path,float value) noexcept {
    auto& s=*static_cast<mac::LeadPathSelectorControl*>(raw);auto& g=s.fade[path];const auto& t=s.timing[path];std::array<unsigned char,168> c{};
    const float tuple[]{t.sampleRate,t.smoothingMilliseconds,g.current,g.target,g.remainingSamples};std::memcpy(c.data()+128,tuple,20);
    ownedMacGainLinearTarget(c.data(),value);std::memcpy(&g,c.data()+136,12);
}
void* operator new(std::size_t n){if(observe)++news;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(p&&observe)++deletes;std::free(p);}void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){Restore restore;auto m=std::make_unique<Guarded<Models>>();auto scratch=std::make_unique<Guarded<Models>>();
    m->value={q::starData::modelData,{t::data0::frontData,t::data0::backData,t::data1::frontData,t::data1::backData}};scratch->value=m->value;
    const auto hash=digest(m->value);observe=true;
    for(auto mode:{std::uint64_t(0),std::uint64_t(1)<<24}){fpcr(mode);streams(m->value,mode);guards(m->value,scratch->value,mode);ordering(m->value,mode);}
    observe=false;
    expect(blocks==3456&&ramps==36&&orders==4&&ignored==6&&lateWork==4&&ignoredClean==8,"entire stream/order/guard witness corpus completed");
    expect(bodyCounts[0]>0&&bodyCounts[1]>0&&bodyCounts[2]>0&&pathCounts[0]>0&&pathCounts[1]>0,"all three amp bodies and both Lead paths exercised");
    expect(m->intact()&&scratch->intact()&&digest(m->value)==hash&&same(m->value,scratch->value),"all models unchanged and scratch model restored");
    expect(news==0&&deletes==0,"zero observed C++ new/delete during actual/reference compositions");
    std::printf("checks=%llu failures=%llu fresh=%llu warm=%llu blocks=%llu audio_frames=%llu events=%llu rejected=%llu compared_bytes=%llu d30=%llu star=%llu lead=%llu lead0=%llu lead1=%llu ramp_witnesses=%llu order_witnesses=%llu late_work=%llu ignored_poison=%llu ignored_clean_controls=%llu State_bytes=%zu Work_bytes=%zu new=%llu delete=%llu Source_calls=0\n",
        checks,failures,freshes,warms,blocks,blocks*32,events,rejections,compared,bodyCounts[0],bodyCounts[1],bodyCounts[2],pathCounts[0],pathCounts[1],ramps,orders,lateWork,ignored,ignoredClean,sizeof(State),sizeof(Work),news.load(),deletes.load());return failures?1:0;
}
