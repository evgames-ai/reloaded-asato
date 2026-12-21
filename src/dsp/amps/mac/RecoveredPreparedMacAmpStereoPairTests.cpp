#include "PreparedMacAmpStereoTestSupport.hpp"
#include <atomic>
#include <bit>
#include <cstdio>
#include <limits>
#include <memory>
#include <new>

namespace {
using namespace ownedMacAmpStereoTest;
std::atomic<bool> observe{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,stereo=0,mono=0,pairs=0,snapshots=0,rejected=0,rightLate=0,leftStop=0,compared=0,scratchCases=0;
unsigned long long signedZero=0,rawSelector=0,ignoredCache=0,unchanged=0,lastId=0;
void expect(bool b,const char* why){++checks;if(!b){++failures;if(failures<18)std::fprintf(stderr,"FAIL %s\n",why);}}
std::uint64_t fpcr(){std::uint64_t v;asm volatile("mrs %0,fpcr":"=r"(v));return v;}
void fpcr(std::uint64_t v){asm volatile("msr fpcr,%0"::"r"(v):"memory");}
struct Restore {std::uint64_t value=fpcr();~Restore(){fpcr(value);}};
void stream(Fixture& f,const Models& m,std::uint64_t mode){
    for(unsigned l=0;l<3;++l)for(unsigned r=0;r<3;++r)for(unsigned lp=0;lp<2;++lp)for(unsigned rp=0;rp<2;++rp)for(unsigned seed=0;seed<2;++seed){
        prepare(f,m,l,r,lp,rp,seed+13);
        for(unsigned block=0;block<32;++block){
            if(block%8==0)for(unsigned ch=0;ch<2;++ch){auto v=q::values(((ch?r:l)+block/8)%3,seed+block/8);
                v[3]=.43f;v[6]=.47f;v[13]=.53f;v[16]=float((seed+block/8)&1u);
                for(unsigned id=0;id<24;++id){q::require(mac::setPreparedMacAmpTarget(f.state.value[ch],static_cast<q::pe::AmpParameterId>(id),v[id]));
                    q::require(mac::setPreparedMacAmpTarget(f.expected[ch],static_cast<q::pe::AmpParameterId>(id),v[id]));}}
            fillAudio(f,block+seed*11);
            for(unsigned ch=0;ch<2;++ch){expect(mac::processPreparedMacAmpBlock32(f.referenceAudio[ch].data(),m.view(),f.expected[ch],f.referenceWork[ch]),"independent real mono accepted");++mono;}
            expect(mac::processPreparedMacAmpStereoBlock32(f.audio.value[0].data(),f.audio.value[1].data(),m.view(),f.state.value,f.work.value),"stereo pair accepted");
            expect(same(f.state.value,f.expected)&&same(f.audio.value,f.referenceAudio),"all78448 State and256audio bytes equal two independent qualified monos");compared+=sizeof(States)+sizeof(StereoAudio);
            expect(f.intact()&&fpcr()==mode,"stereo canaries/FPCR");++stereo;
        }
    }
}
enum class Life{fresh,keep,batch};
bool apply(Fixture& f,const Models& m,Life kind,const Values& v){
    if(kind==Life::fresh)return mac::applyFreshPreparedMacAmpPairLifecycle(v,m.view(),f.state.value,f.cache.value,f.work.value);
    if(kind==Life::batch)return mac::applyWarmPreparedMacAmpPairLifecycle(v,m.view(),f.state.value,f.cache.value,f.work.value);
    return mac::applyWarmPreparedMacAmpPairLifecycle(m.view(),f.state.value,f.cache.value,f.work.value);
}
void referenceLife(Fixture& f,const Models& m,Life kind,const Values& v){for(unsigned ch=0;ch<2;++ch){
    const bool ok=kind==Life::fresh?mac::applyFreshPreparedMacAmpLifecycle(v,m.view(),f.expected[ch],f.referenceWork[ch]):kind==Life::batch?
        mac::applyWarmPreparedMacAmpLifecycle(v,m.view(),f.expected[ch],f.referenceWork[ch]):mac::applyWarmPreparedMacAmpLifecycle(m.view(),f.expected[ch],f.referenceWork[ch]);q::require(ok);
}}
void pairCases(Fixture& f,const Models& m,std::uint64_t mode){
    for(unsigned selected=0;selected<3;++selected)for(unsigned seed=0;seed<4;++seed){
        prepare(f,m,selected,selected,seed&1u,(seed>>1)&1u,seed+51);
        for(Life kind:{Life::fresh,Life::keep,Life::batch}){
            auto v=q::values((selected+1)%3,seed);v[22]=float(seed)-2.f;
            f.expected=f.state.value;poisonAudio(f.work.value,seed+23);const auto audio=audioScratch(f.work.value);
            f.cache.value.opaque={std::byte(0x12),std::byte(0x97),std::byte(0xeb)};
            unsigned char flag=kind==Life::keep?255:2;std::memcpy(&f.cache.value.valid,&flag,1);
            for(auto& x:f.cache.value.physical)x=std::bit_cast<float>(0x7fc12345u);
            const auto before=bytes(f.cache.value);referenceLife(f,m,kind,v);
            expect(apply(f,m,kind,v)&&same(f.state.value,f.expected),"paired lifecycle equals two independent qualified mono lifecycles");compared+=sizeof(States);
            expect(same(audio,audioScratch(f.work.value))&&f.cache.value.opaque==std::array<std::byte,3>{std::byte(0x12),std::byte(0x97),std::byte(0xeb)},"all2048 designated scratch bytes and opaque3 preserved");++scratchCases;
            if(kind==Life::keep){expect(bytes(f.cache.value)==before,"keep-targets never reads/writes poisoned flag255/physical NaNs");++ignoredCache;}
            else {const auto b=bytes(f.cache.value);expect(b[96]==1&&same(v,f.cache.value.physical),"fresh/batch canonicalizes flag and accepts raw96B only after both successes");}
            expect(f.intact()&&fpcr()==mode,"pair lifecycle canaries/FPCR");++pairs;
        }
    }
}
void snapshot(Fixture& f,const Models& m,const Values& v,std::uint64_t mode){
    f.expected=f.state.value;const auto old=bytes(f.cache.value);poisonAudio(f.work.value,71);const auto audio=audioScratch(f.work.value);
    q::require(referenceSnapshot(v,f.cache.value,f.expected));
    expect(mac::setPreparedMacAmpPairSnapshot(v,m.view(),f.state.value,f.cache.value,f.work.value)&&same(f.state.value,f.expected),"snapshot changed-only float!= events equal independent LthenR setters");
    expect(same(v,f.cache.value.physical)&&bytes(f.cache.value)[96]==1&&bytes(f.cache.value)[97]==old[97]&&bytes(f.cache.value)[98]==old[98]&&bytes(f.cache.value)[99]==old[99],"raw96B cache accepted,opaque3 kept");
    expect(same(audio,audioScratch(f.work.value))&&f.intact()&&fpcr()==mode,"snapshot preserves2048scratch/canaries/FPCR");++snapshots;compared+=sizeof(States);
}
void cacheCases(Fixture& f,const Models& m,std::uint64_t mode){
    auto v=q::values(2,1);q::require(apply(f,m,Life::fresh,v));
    for(unsigned id=0;id<24;++id){v[id]=id==11?2.f:id==15||id==16?float(id&1u):id==23?3.f:id==4||id==12||id==22?-1.f:.71f;snapshot(f,m,v,mode);}
    const auto old=f.state.value;v[23]=4.f;snapshot(f,m,v,mode);
    expect(f.state.value[0].otherPublic[10].target==4.f&&f.state.value[1].otherPublic[10].target==4.f&&!same(old,f.state.value),"rawselector3to4 is a real event despite same clamped route");++rawSelector;
    // Cache adopts signedzero,while float!= schedules no setters for it.
    v[4]=0.f;snapshot(f,m,v,mode);const auto state=f.state.value;v[4]=-0.f;snapshot(f,m,v,mode);
    expect(same(state,f.state.value)&&std::bit_cast<unsigned>(f.cache.value.physical[4])==0x80000000u,"signedzero updates cache bits without touching DSP nodes");++signedZero;
    f.state.value[0].lead.owner.controls.external[0].increment=NAN;const auto notReady=f.state.value;
    snapshot(f,m,v,mode);expect(same(notReady,f.state.value),"unchanged snapshot is no readiness validation or recovery");++unchanged;
    for(unsigned char bad:{0u,2u,255u}){std::memcpy(&f.cache.value.valid,&bad,1);f.saved=f.state.value;const auto c=bytes(f.cache.value);const auto w=digest(f.work.value);
        expect(!mac::setPreparedMacAmpPairSnapshot(v,m.view(),f.state.value,f.cache.value,f.work.value)&&same(f.saved,f.state.value)&&bytes(f.cache.value)==c&&digest(f.work.value)==w,"raw invalid cache flag rejected before physical/work reads or writes");++rejected;}
    // Keep-targets ignores noncanonical flag2 as well as255,with valid DSP.
    prepare(f,m,0,1,0,1,95);unsigned char bad=2;std::memcpy(&f.cache.value.valid,&bad,1);for(auto& x:f.cache.value.physical)x=NAN;
    const auto c=bytes(f.cache.value);expect(apply(f,m,Life::keep,v)&&bytes(f.cache.value)==c,"keep-targets accepts flag2/NaN cache and preserves all100B");++ignoredCache;
}
void latePair(Fixture& f,const Models& m,std::uint64_t mode){
    for(bool batch:{false,true}){auto v=q::values(2,1);q::require(apply(f,m,Life::fresh,v));
        f.state.value[1].otherPublic[10].current=-std::numeric_limits<float>::max();f.saved=f.state.value;
        v[0]=.81f;v[22]=3.f;v[23]=std::numeric_limits<float>::max();const auto cache=bytes(f.cache.value);
        f.expected=f.state.value;
        if(batch)q::require(mac::applyWarmPreparedMacAmpLifecycle(v,m.view(),f.expected[0],f.referenceWork[0]));
        else expect(!referenceSnapshot(v,f.cache.value,f.expected),"independent setter sequence also fails last R id23 after L succeeds");
        // referenceSnapshot above also reaches the intentionally failing R;
        // use the already accepted L prefix as the boundary witness instead.
        const bool ok=batch?apply(f,m,Life::batch,v):mac::setPreparedMacAmpPairSnapshot(v,m.view(),f.state.value,f.cache.value,f.work.value);
        expect(!ok&&same(f.state.value,f.saved)&&bytes(f.cache.value)==cache,"right last-id failure rolls back both States and cache");
        expect(same(f.work.value.candidate[0],f.expected[0])&&!same(f.work.value.candidate[0],f.saved[0]),"left candidate genuinely completed before R failure");
        const auto& prefix=batch?f.work.value.mono[1].staged:f.work.value.candidate[1];
        expect(prefix.otherPublic[9].target==3.f&&prefix.otherPublic[10].current==-std::numeric_limits<float>::max(),"R reached last23 setter after prefix IDs0..22");
        expect(f.intact()&&fpcr()==mode,"late pair canaries/FPCR");++lastId;++rejected;
    }
}
void audioGuards(Fixture& f,const Models& m,std::uint64_t mode){
    for(bool leftBad:{false,true}){prepare(f,m,2,1,1,0,101);fillAudio(f,3);f.saved=f.state.value;const auto before=f.audio.value;
        if(leftBad)f.audio.value[0][3]=NAN;else f.audio.value[1][3]=NAN;const auto actualInput=f.audio.value;
        if(!leftBad){q::require(mac::processPreparedMacAmpBlock32(f.referenceAudio[0].data(),m.view(),f.expected[0],f.referenceWork[0]));}
        std::memset(&f.work.value.mono[1],0xa5,sizeof(Work));const auto right=digest(f.work.value.mono[1]);
        expect(!mac::processPreparedMacAmpStereoBlock32(f.audio.value[0].data(),f.audio.value[1].data(),m.view(),f.state.value,f.work.value)
            &&same(f.state.value,f.saved)&&same(actualInput,f.audio.value),"invalid channel audio rejects both caller States and audio");
        if(leftBad){expect(digest(f.work.value.mono[1])==right,"left rejection stops before touching right MonoWork");++leftStop;}
        else {expect(same(f.work.value.candidate[0],f.expected[0])&&same(f.work.value.audio[0],f.referenceAudio[0]),"real left mono completes exactly before right input refusal");++rightLate;}
        expect(f.intact()&&fpcr()==mode,"audio rejection canaries/FPCR");++rejected;(void)before;
    }
    prepare(f,m,0,2,0,1,111);fillAudio(f,7);f.saved=f.state.value;
    for(unsigned kind=0;kind<4;++kind){const auto work=digest(f.work.value);const auto audio=f.audio.value;
        bool ok=false;
        if(kind==0)ok=mac::processPreparedMacAmpStereoBlock32(f.audio.value[0].data(),f.audio.value[0].data(),m.view(),f.state.value,f.work.value);
        if(kind==1)ok=mac::processPreparedMacAmpStereoBlock32(f.audio.value[0].data(),f.audio.value[0].data()+1,m.view(),f.state.value,f.work.value);
        if(kind==2)ok=mac::processPreparedMacAmpStereoBlock32(nullptr,f.audio.value[1].data(),m.view(),f.state.value,f.work.value);
        if(kind==3)ok=mac::processPreparedMacAmpStereoBlock32(f.work.value.audio[0].data(),f.audio.value[1].data(),m.view(),f.state.value,f.work.value);
        expect(!ok&&same(f.saved,f.state.value)&&same(audio,f.audio.value)&&digest(f.work.value)==work,"legal exact/partial/null/audioWork aliases rejected before stores");++rejected;}
    auto v=q::values(1,0);q::require(apply(f,m,Life::fresh,v));const auto cache=bytes(f.cache.value);const auto work=digest(f.work.value);f.saved=f.state.value;
    expect(!mac::setPreparedMacAmpPairSnapshot(f.cache.value.physical,m.view(),f.state.value,f.cache.value,f.work.value)&&same(f.saved,f.state.value)&&bytes(f.cache.value)==cache&&digest(f.work.value)==work,"values=cache.physical alias rejected before writes");++rejected;
    expect(!mac::applyWarmPreparedMacAmpPairLifecycle(m.view(),f.work.value.candidate,f.cache.value,f.work.value)&&digest(f.work.value)==work&&bytes(f.cache.value)==cache,"StatePair=Work.candidate alias rejected before writes");++rejected;
    for(unsigned id=0;id<24;++id){auto bad=v;bad[id]=NAN;const auto state=f.state.value;const auto c=bytes(f.cache.value);
        expect(!apply(f,m,Life::batch,bad)&&same(state,f.state.value)&&bytes(f.cache.value)==c,"all24nonfinite batch requests reject pair/cache atomically");++rejected;}
}
} // namespace
void* operator new(std::size_t n){if(observe)++news;if(auto*p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}void operator delete(void*p)noexcept{if(p&&observe)++deletes;std::free(p);}
void operator delete[](void*p)noexcept{::operator delete(p);}void operator delete(void*p,std::size_t)noexcept{::operator delete(p);}void operator delete[](void*p,std::size_t)noexcept{::operator delete(p);}
int main(){Restore restore;auto m=std::make_unique<Models>();auto f=std::make_unique<Fixture>();*m={q::starData::modelData,{q::t::data0::frontData,q::t::data0::backData,q::t::data1::frontData,q::t::data1::backData}};
    const auto model=digest(*m);observe=true;
    for(auto mode:{std::uint64_t(0),std::uint64_t(1)<<24}){fpcr(mode);stream(*f,*m,mode);pairCases(*f,*m,mode);cacheCases(*f,*m,mode);latePair(*f,*m,mode);audioGuards(*f,*m,mode);}
    observe=false;
    expect(stereo==4608&&mono==9216&&pairs==72&&scratchCases==72&&signedZero==2&&rawSelector==2&&ignoredCache==26&&unchanged==2&&lastId==4&&leftStop==2&&rightLate==2,"full stereo/lifecycle/cache/rollback witness corpus executed");
    expect(digest(*m)==model&&f->intact(),"all models immutable and final canaries intact");expect(news==0&&deletes==0,"zero observed C++ new/delete in wrappers and real mono compositions");
    std::printf("checks=%llu failures=%llu stereo_blocks=%llu reference_mono_blocks=%llu audio_frames=%llu pair_lifecycles=%llu snapshots=%llu rejected=%llu compared_bytes=%llu scratch2048_cases=%llu signedzero=%llu rawselector=%llu ignored_cache=%llu unchanged=%llu last_id=%llu real_right_late=%llu real_left_stop=%llu State_pair_bytes=%zu StereoWork_bytes=%zu new=%llu delete=%llu Source_calls=0\n",
        checks,failures,stereo,mono,stereo*64,pairs,snapshots,rejected,compared,scratchCases,signedZero,rawSelector,ignoredCache,unchanged,lastId,rightLate,leftStop,sizeof(States),sizeof(StereoWork),news.load(),deletes.load());return failures?1:0;
}
