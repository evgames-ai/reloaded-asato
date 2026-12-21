#include "MacLeadColdOwnerExpected.hpp"
#include "RecoveredMacLeadPrepareEffects.hpp"
#include "MacLeadPrepareEffectsOwnedReference.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>

namespace {
namespace t=ownedLeadMixerTests;namespace ref=t::ref;namespace prep=ownedLeadPrepareReference;
namespace cold=ownedLeadColdExpected;namespace mac=t::mac;
using t::State;using t::Work;using t::Models;using t::Audio;
using Digest=std::array<unsigned char,32>;
std::atomic<bool> observe{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,seeds=0,maskCases=0,prepares=0,snaps=0,controls=0,events=0,blocks=0,comparedBytes=0;
unsigned long long path0=0,path1=0,orderWitnesses=0,dirtyDuplicates=0,warmPreservations=0,warmRequestedOne=0;
void expect(bool value,const char* why){++checks;if(!value){++failures;if(failures<16)std::fprintf(stderr,"FAIL %s\n",why);}}
template<class T>bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof a)==0;}
std::uint32_t bits(float f){return std::bit_cast<std::uint32_t>(f);}
Digest digest(const void* p,std::size_t n){Digest d{};CC_SHA256(p,static_cast<CC_LONG>(n),d.data());return d;}
std::uint64_t fpcr(){std::uint64_t v;asm volatile("mrs %0,fpcr":"=r"(v));return v;}
void fpcr(std::uint64_t v){asm volatile("msr fpcr,%0"::"r"(v):"memory");}
struct RestoreFp{std::uint64_t value=fpcr();~RestoreFp(){fpcr(value);}};
template<class T>struct Guarded {
    std::array<unsigned char,64> before{};T value{};std::array<unsigned char,64> after{};
    Guarded(){before.fill(0xd1);after.fill(0x6b);}
    bool intact()const{for(auto v:before)if(v!=0xd1)return false;for(auto v:after)if(v!=0x6b)return false;return true;}
};
State poisoned(unsigned seed,bool complement=false){
    State s{};auto* p=reinterpret_cast<unsigned char*>(&s);std::uint32_t x=0x9632f15bu+seed*7919u;
    for(unsigned i=0;i<sizeof s;++i){x=x*1664525u+1013904223u;p[i]=static_cast<unsigned char>((x>>24)^(complement?255u:0u));}return s;
}
void expected(State& s){cold::seed(s);}
void actual(State& s){mac::seedLeadOwnerOperationalDefaults(s);++seeds;}
void masks(std::uint64_t mode){
    for(unsigned seed=0;seed<32;++seed)for(bool complement:{false,true}){
        Guarded<State>a,r;a.value=r.value=poisoned(seed,complement);const auto before=a.value;
        Guarded<Work>w;std::memset(&w.value,0xa7,sizeof w.value);const auto workBefore=w;
        std::array<mac::StarParameter64,24> public24{};std::memset(public24.data(),0x39,sizeof public24);const auto publicBefore=public24;
        actual(a.value);expected(r.value);
        expect(same(a.value,r.value),"all22920B exact independent final cold-store table");comparedBytes+=sizeof(State);
        const auto* ab=reinterpret_cast<const unsigned char*>(&a.value);const auto* bb=reinterpret_cast<const unsigned char*>(&before);
        bool preserved=true;for(unsigned i=0;i<sizeof(State);++i)if(!cold::mask[i]&&ab[i]!=bb[i])preserved=false;
        expect(preserved&&cold::writtenBytes==1992,"exact1992B allowed mask;metadata,opaque,neural,frame,scratch,history stay");
        expect(same(w,workBefore)&&same(public24,publicBefore),"unrelated Work and caller public24 storage unaffected");
        const auto& s=a.value.owner;const auto& c=s.controls;bool dirty=true;
        for(auto* n:t::nodes(a.value.owner))dirty&=n->dirty==1&&n->remaining==0;
        expect(dirty&&c.external[0].steps==96,"all67dirty and zero remaining;only E0 has steps96");
        expect(bits(c.external[2].target)==0x3e800000&&bits(c.external[2].current)==0x3f000000&&bits(c.external[2].increment)==0xbe800000,"E2targetquarter/currenthalf/incrementnegativequarter");
        expect(bits(c.external[3].increment)==0x80000000&&bits(c.audio[0][0].increment)==0x80000000&&bits(c.audio[0][1].increment)==0x80000000
            &&bits(c.audio[1][0].increment)==0x80000000&&bits(c.audio[1][1].increment)==0x80000000,"five exact negativezero increment witnesses");
        expect(bits(c.audio[2][0].target)==0xc0a00000&&bits(c.audio[2][0].current)==0&&bits(c.audio[2][0].increment)==0xc0a00000,"external output target/increment minus5 but current pluszero");
        expect(bits(s.levels0.inputLinear)==0x3ee4b3b6&&bits(s.levels0.outputLinear)==0x40fe2f60
            &&bits(s.levels1.inputLinear)==0x3ecbd4b4&&bits(s.levels1.outputLinear)==0x40e28aec,"four exact source body level immediates");
        expect(bits(c.selector.fade[0].current)==0&&c.selector.current==0&&bits(s.front0.postGain)==0,"cold seeds do not activate fade or derive curves");
        expect(a.intact()&&r.intact()&&w.intact()&&fpcr()==mode,"seed preserves canaries/FPCR");++maskCases;
    }
    State a=poisoned(81);actual(a);const auto rest=a;
    expect(mac::setStarParameter64Target(a.owner.controls.external[0],t::word(0x3e99999a)),"cold dirty duplicate Master is an accepted physical event");
    expect(a.owner.controls.external[0].remaining==96&&a.owner.controls.external[0].dirty==1,"duplicate rearms96remaining only on real target event");
    a.owner.controls.external[0]=rest.owner.controls.external[0];expect(same(a,rest),"duplicate touches one external node only");++dirtyDuplicates;
}
void prepare(float fs,const Models& model,Guarded<State>& a,Guarded<State>& r,Guarded<Work>& w,std::uint64_t mode){
    prep::prepare(fs,model,r.value);expect(mac::applyLeadPrepareEffect(fs,model.view(),a.value,w.value),"cold or warm numeric prepare accepted");++prepares;
    expect(same(a.value,r.value),"cold/warm prepare complete state exact OWN reference");comparedBytes+=sizeof(State);
    prep::external(fs,r.value);expect(mac::snapLeadExternalGainsForPrepare(fs,a.value,w.value),"separate external snap accepted");++snaps;
    expect(same(a.value,r.value)&&a.intact()&&r.intact()&&w.intact()&&fpcr()==mode,"external snap complete state/canaries/FPCR exact");comparedBytes+=sizeof(State);
}
void control(bool force,const Models& model,Guarded<State>& a,Guarded<State>& r,Guarded<mac::LeadPreparedOwnerWork>& w){
    ref::control(r.value.owner,model.view(),force);
    expect(force?mac::forcePreparedLeadOwnerStages(model.view(),a.value.owner,w.value):mac::advancePreparedLeadOwner32(model.view(),a.value.owner,w.value),"explicit force or control tick accepted");
    expect(same(a.value,r.value)&&w.intact(),"complete state exact after four real conditions and Audio2 stages");++controls;comparedBytes+=sizeof(State);
}
void publicEvents(State& a,State& r,unsigned seed,unsigned frame){
    for(unsigned id=13;id<=22;++id){const float v=id==15||id==16?float((seed+id+frame/16)&1u):float((id+seed+frame/16)%15+1)*.0625f;
        expect(mac::forwardLeadPublicCurrent(id,v,a.owner.controls),"explicit public current delivered after separate caller boundary");
        ref::publicCurrent(r.owner,id,v);++events;
    }
}
void streams(const Models& model,std::uint64_t mode){
    for(float fs:{44100.f,48000.f,96000.f,192000.f})for(unsigned seed=0;seed<4;++seed)for(bool alias:{false,true}){
        Guarded<State>a,r;Guarded<Work>w;Guarded<mac::LeadPreparedOwnerWork>cw;
        a.value=r.value=poisoned(seed+100);actual(a.value);expected(r.value);
        const auto history=a.value.alignment.samples;
        prepare(fs,model,a,r,w,mode);
        expect(!same(history,a.value.alignment.samples),"prepare,not cold seed,clears old history");
        expect(a.value.owner.controls.selector.fade[0].current==1.f&&a.value.owner.externalOutputGain.current>0.f
            &&bits(a.value.owner.front0.postGain)==0,"presnap activates fade0 and external gain while derived curves still cold");
        for(unsigned frame=0;frame<64;++frame){
            if(frame==33){const auto timing=a.value.owner.audioTiming;const auto idx=a.value.alignment.writeIndex;
                const auto delay=a.value.alignment.delaySamples,branch=a.value.delayedBranch;const auto nodes=a.value.owner.controls;
                const auto levels0=a.value.owner.levels0;const auto levels1=a.value.owner.levels1;
                prepare(fs,model,a,r,w,mode);
                expect(a.value.owner.controls.selector.current==1&&a.value.owner.controls.selector.requested==1,"warm prepare snaps existing nonzero selector without cold reseed");++warmRequestedOne;
                expect(same(timing,a.value.owner.audioTiming)&&same(nodes.external,a.value.owner.controls.external)
                    &&same(nodes.mono,a.value.owner.controls.mono)&&same(nodes.front,a.value.owner.controls.front)
                    &&same(nodes.back,a.value.owner.controls.back)&&same(nodes.audio,a.value.owner.controls.audio)
                    &&same(levels0,a.value.owner.levels0)&&same(levels1,a.value.owner.levels1)
                    &&a.value.alignment.writeIndex==idx&&a.value.alignment.delaySamples==delay&&a.value.delayedBranch==branch,
                    "warm prepare preserves live nodes/levels/ms and ring fields without cold reseed");++warmPreservations;
            }
            if(frame%16==0)publicEvents(a.value,r.value,seed,frame);
            if(frame==9||frame==27||frame==46||frame==56){const float v=frame<33?1.f:0.f;
                expect(mac::deliverLeadExternalCurrent(3,v,a.value.owner.controls),"separate internal selector event accepted");ref::externalCurrent(r.value.owner,3,v);++events;}
            control(frame==0||frame==33,model,a,r,cw);
            const auto entry=a.value.owner.controls.selector.current;if(entry==0)++path0;else if(entry==1)++path1;
            Guarded<Audio>in,out;in.value=t::input(frame+seed*11);const auto before=in;Audio expectedAudio{};
            t::reference(r.value,model,in.value,expectedAudio);float* dest=alias?in.value.data():out.value.data();
            expect(mac::processPreparedLeadMixerBlock32(in.value.data(),dest,model.view(),a.value,w.value),"fresh/warm prepared mixer accepts exact cold lineage");
            expect(same(a.value,r.value)&&std::memcmp(dest,expectedAudio.data(),128)==0,"all22920B plus32 raw audio words exact independent OWN composition");
            expect((alias||same(in,before))&&in.intact()&&out.intact()&&a.intact()&&r.intact()&&w.intact()&&fpcr()==mode,"stream input/canaries/FPCR preserved");
            for(unsigned i=0;i<32;++i)expect(std::isfinite(dest[i]),"stream output finite");++blocks;comparedBytes+=sizeof(State)+128;
        }
    }
}
void order(const Models& model,std::uint64_t mode){
    Guarded<State>a,r,wrong;Guarded<Work>w;Guarded<mac::LeadPreparedOwnerWork>cw;
    a.value=r.value=wrong.value=poisoned(901);actual(a.value);expected(r.value);expected(wrong.value);
    for(State* s:{&a.value,&r.value,&wrong.value}){ref::publicCurrent(s->owner,22,.75f);ref::publicCurrent(s->owner,16,1.f);}
    prepare(48000.f,model,a,r,w,mode);control(true,model,a,r,cw);
    ref::control(wrong.value.owner,model.view(),true);prep::prepare(48000.f,model,wrong.value);prep::external(48000.f,wrong.value);
    expect(!same(a.value,wrong.value)&&a.value.owner.path0.outputGain.remainingSamples>0.f&&wrong.value.owner.path0.outputGain.remainingSamples==0.f
        &&bits(a.value.owner.externalOutputGain.current)!=bits(wrong.value.owner.externalOutputGain.current),"force-before-prepare has different gain currents/countdowns;order witness discriminates");++orderWitnesses;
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
    RestoreFp restore;auto model=std::make_unique<Guarded<Models>>();model->value={t::data0::frontData,t::data0::backData,t::data1::frontData,t::data1::backData};
    const auto before=digest(&model->value,sizeof(Models));observe=true;
    for(auto mode:{std::uint64_t(0),std::uint64_t(1)<<24}){fpcr(mode);masks(mode);streams(model->value,mode);order(model->value,mode);}
    observe=false;
    expect(maskCases==128&&prepares==130&&snaps==130&&blocks==4096&&warmPreservations==64&&warmRequestedOne==64,"complete cold mask/Fs/fresh/warm/alias corpus executed");
    expect(path0>0&&path1>0&&orderWitnesses==2&&dirtyDuplicates==2,"both body entries,order reversal and dirty duplicate witnesses executed");
    expect(model->intact()&&digest(&model->value,sizeof(Models))==before,"four entire models unchanged");
    expect(news==0&&deletes==0,"zero observed C++ new/delete in seed/prepare/control/mixer and independent references");
    std::printf("checks=%llu failures=%llu seed_entries=%llu mask_cases=%llu written_bytes=%u prepares=%llu external_snaps=%llu control_passes=%llu events=%llu mixer_blocks=%llu audio_frames=%llu compared_bytes=%llu path0_entries=%llu path1_entries=%llu warm_preservations=%llu warm_requested_one=%llu order_witnesses=%llu dirty_duplicates=%llu state_bytes=%zu new=%llu delete=%llu Source_calls=0\n",
        checks,failures,seeds,maskCases,cold::writtenBytes,prepares,snaps,controls,events,blocks,blocks*32,comparedBytes,path0,path1,warmPreservations,warmRequestedOne,orderWitnesses,dirtyDuplicates,sizeof(State),news.load(),deletes.load());
    return failures?1:0;
}
