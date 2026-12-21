#include "RecoveredPreparedD30StarAmpPairControl.hpp"
#include "RecoveredMacD30Model.hpp"
#include <CommonCrypto/CommonDigest.h>
#include "PreparedD30StarAmpTestSupport.hpp"
#include <atomic>
#include <limits>
#include <memory>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error OWN prepared pair-control tests require Apple ARM64.
#endif
namespace {
using namespace preparedD30StarTest;
using pt::random;
using States=mac::PreparedD30StarAmpStatePair;
using Cache=mac::PreparedD30StarAmpPairControlCache;
using LeadPair=mac::PreparedD30StarAmpLeadPair;
using Values=mac::PreparedD30StarAmpPhysical24;
using Work=mac::PreparedD30StarAmpStereoWork;
std::atomic<bool> countHeap{false};
std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,entries=0,monoReferences=0,lateRight=0,orderWitnesses=0;
unsigned long long rawSelectorCases=0,rawRouteWitnesses=0,cacheFlagCases=0,finiteExtremeCases=0;
const char* phase="start";
std::uint64_t fpcr(){std::uint64_t x;asm volatile("mrs %0,fpcr":"=r"(x));return x;}
void fpcr(std::uint64_t x){asm volatile("msr fpcr,%0"::"r"(x):"memory");}
struct RestoreFp{std::uint64_t saved=fpcr();~RestoreFp(){fpcr(saved);}};
float f32(std::uint32_t x){float f;std::memcpy(&f,&x,4);return f;}
std::uint32_t bits(float f){std::uint32_t x;std::memcpy(&x,&f,4);return x;}
void expect(bool b,const char* m){++checks;if(!b){++failures;if(failures<24)std::fprintf(stderr,"FAIL [%s] %s\n",phase,m);}}
void bytes(const void* a,const void* b,std::size_t n,const char* m){expect(std::memcmp(a,b,n)==0,m);}

// All large objects, references and rollback snapshots are allocated together
// before counting. No automatic State/Work/PE-slice copies in the test calls.
struct PairFixture {
    Guarded<States> state;
    Guarded<Work> work;
    Guarded<Cache> cache;
    States expected,saved;
    Cache expectedCache,savedCache;
    LeadPair pe,peSaved;
    Values values,valuesSaved;
    std::array<mac::PreparedD30StarAmpWork,2> referenceWork;
    std::array<unsigned char,512> audioBefore;
    std::array<std::array<float,32>,2> audio{};
    bool intact()const{return state.intact()&&work.intact()&&cache.intact();}
};
enum class Operation {fresh,keep,batch,snapshot};
unsigned char flagByte(const Cache& c){unsigned char v;std::memcpy(&v,&c.valid,1);return v;}
void physical(const mac::PreparedD30StarAmpState& s,Values& v){
    for(unsigned id=0;id<24;++id)v[id]=id<5?s.d30Owner.publicD30[id].target
        :(id<13?s.starOwner.publicStar[id-5].target:s.otherPublic[id-13].target);
}
float target(const mac::PreparedD30StarAmpState& s,unsigned id){
    return id<5?s.d30Owner.publicD30[id].target
        :(id<13?s.starOwner.publicStar[id-5].target:s.otherPublic[id-13].target);
}
void slice(const mac::PreparedD30StarAmpState& s,mac::PreparedD30StarAmpLeadSlice& p){
    std::memcpy(&p.lead,&s.lead,sizeof(p.lead));std::memcpy(&p.otherPublic,&s.otherPublic,sizeof(p.otherPublic));
    std::memcpy(&p.leadMaster,&s.leadMaster,sizeof(p.leadMaster));std::memcpy(&p.leadControls,&s.leadControls,sizeof(p.leadControls));
}
void audioBytes(const Work& w,std::array<unsigned char,512>& out){
    std::memcpy(out.data(),&w.audio,256);
    std::memcpy(out.data()+256,&w.mono[0].audio,128);std::memcpy(out.data()+384,&w.mono[1].audio,128);
}
bool audioUnchanged(const PairFixture& f){
    return std::memcmp(f.audioBefore.data(),&f.work.value.audio,256)==0
        &&std::memcmp(f.audioBefore.data()+256,&f.work.value.mono[0].audio,128)==0
        &&std::memcmp(f.audioBefore.data()+384,&f.work.value.mono[1].audio,128)==0;
}
void markAudio(PairFixture& f){
    for(unsigned ch=0;ch<2;++ch)for(unsigned i=0;i<32;++i){
        f.work.value.audio[ch][i]=f32(0x7fc10000u+ch*128+i);
        f.work.value.mono[ch].audio[i]=f32(0xffc20000u+ch*128+i);
    }
    audioBytes(f.work.value,f.audioBefore);
}
void initialize(PairFixture& f,unsigned lm,unsigned lp,unsigned rm,unsigned rp,unsigned seed){
    std::memset(&f.pe,0,sizeof(f.pe));std::memset(&f.referenceWork,0,sizeof(f.referenceWork));
    prepareMono(f.state.value[0],f.work.value.mono[0],lm,lp,seed);slice(f.state.value[0],f.pe[0]);
    prepareMono(f.state.value[1],f.work.value.mono[1],rm,rp,seed+37);slice(f.state.value[1],f.pe[1]);
    physical(f.state.value[0],f.values);
    for(auto& x:f.cache.value.physical)x=f32(0x7fc61e57);
    f.cache.value.valid=false;
    auto* representation=reinterpret_cast<unsigned char*>(&f.cache.value);
    for(std::size_t i=offsetof(Cache,valid)+sizeof(bool);i<sizeof(Cache);++i)representation[i]=0xb7;
    markAudio(f);
}
void save(PairFixture& f){
    std::memcpy(&f.saved,&f.state.value,sizeof(f.saved));std::memcpy(&f.expected,&f.state.value,sizeof(f.expected));
    std::memcpy(&f.savedCache,&f.cache.value,sizeof(f.savedCache));std::memcpy(&f.expectedCache,&f.cache.value,sizeof(f.expectedCache));
    std::memcpy(&f.peSaved,&f.pe,sizeof(f.pe));f.valuesSaved=f.values;audioBytes(f.work.value,f.audioBefore);
}
void accept(const Values& v,Cache& c){const bool valid=true;std::memcpy(&c.physical,&v,sizeof(v));std::memcpy(&c.valid,&valid,sizeof(valid));}
bool monoLifecycle(Operation op,unsigned ch,PairFixture& f){
    ++monoReferences;
    if(op==Operation::fresh)return mac::applyFreshPreparedD30StarAmpLifecycle(f.pe[ch],f.values,modelData,f.expected[ch],f.referenceWork[ch]);
    if(op==Operation::batch)return mac::applyWarmPreparedD30StarAmpLifecycle(f.values,modelData,f.expected[ch],f.referenceWork[ch]);
    return mac::applyWarmPreparedD30StarAmpLifecycle(modelData,f.expected[ch],f.referenceWork[ch]);
}
bool reference(Operation op,PairFixture& f){
    if(op==Operation::snapshot){
        if(flagByte(f.expectedCache)!=1)return false;
        for(unsigned ch=0;ch<2;++ch)for(unsigned id=0;id<24;++id)
            if(f.values[id]!=f.expectedCache.physical[id]
               &&!mac::setPreparedD30StarAmpTarget(f.expected[ch],static_cast<pe::AmpParameterId>(id),f.values[id]))return false;
    }else if(!monoLifecycle(op,0,f)||!monoLifecycle(op,1,f))return false;
    if(op!=Operation::keep)accept(f.values,f.expectedCache);
    return true;
}
bool call(Operation op,PairFixture& f){countHeap=true;bool ok;
    if(op==Operation::fresh)ok=mac::applyFreshPreparedD30StarAmpPairLifecycle(f.pe,f.values,modelData,f.state.value,f.cache.value,f.work.value);
    else if(op==Operation::keep)ok=mac::applyWarmPreparedD30StarAmpPairLifecycle(modelData,f.state.value,f.cache.value,f.work.value);
    else if(op==Operation::batch)ok=mac::applyWarmPreparedD30StarAmpPairLifecycle(f.values,modelData,f.state.value,f.cache.value,f.work.value);
    else ok=mac::setPreparedD30StarAmpPairSnapshot(f.values,modelData,f.state.value,f.cache.value,f.work.value);
    countHeap=false;++entries;return ok;
}
void positive(Operation op,PairFixture& f,std::uint64_t mode){
    save(f);countHeap=true;const bool ref=reference(op,f);countHeap=false;
    const bool ok=call(op,f);expect(ref&&ok,"real pair and two explicit mono references accept");
    if(ref&&ok){bytes(&f.state.value,&f.expected,sizeof(f.expected),"all67424 State bytes match independent mono sequence");
        bytes(&f.cache.value,&f.expectedCache,sizeof(f.expectedCache),"accepted cache and its padding match explicit policy");}
    expect(audioUnchanged(f)&&f.intact(),"control/lifecycle never touches512 Work audio bytes or canaries");
    expect(same(f.pe,f.peSaved)&&same(f.values,f.valuesSaved),"const slices and physical input remain bytewise unchanged");
    expect(fpcr()==mode,"pair/mono references preserve caller FPCR");
}
void admit(PairFixture& f,std::uint64_t mode){positive(Operation::batch,f,mode);require(flagByte(f.cache.value)==1);}
void newValues(Values& v){
    v.fill(.83f);v[4]=-4.25f;v[12]=-6.25f;v[22]=-3.75f;v[11]=2.f;v[15]=0.f;v[16]=1.f;v[23]=2.f;
}
void lifecycleCases(std::uint64_t mode){unsigned serial=0;
    for(unsigned lm=0;lm<3;++lm)for(unsigned rm=0;rm<3;++rm)for(unsigned lp=0;lp<2;++lp)for(unsigned rp=0;rp<2;++rp){
        auto f=std::make_unique<PairFixture>();initialize(*f,lm,lp,rm,rp,200+serial++);
        f->values[5]=.71f;f->values[6]=.29f;f->values[11]=2.f;f->values[12]=-4.25f;f->values[23]=float((lm+rm)%3);
        positive(Operation::fresh,*f,mode);expect(flagByte(f->cache.value)==1,"fresh explicit physical establishes cache");
        initialize(*f,lm,lp,rm,rp,400+serial);
        positive(Operation::keep,*f,mode);
        expect(flagByte(f->cache.value)==0&&same(f->cache.value,f->savedCache),"warm keep preserves invalid cache including unread NaNs");
        save(*f);auto workBefore=std::make_unique<Work>();std::memcpy(workBefore.get(),&f->work.value,sizeof(Work));
        expect(!call(Operation::snapshot,*f)&&same(f->state.value,f->saved)&&same(f->cache.value,f->savedCache)
            &&same(f->work.value,*workBefore),"ordinary snapshot requires valid cache before writes");
        f->values[0]=.63f;f->values[6]=.67f;f->values[13]=.61f;f->values[23]=float((lm+rm+1)%3);
        positive(Operation::batch,*f,mode);expect(flagByte(f->cache.value)==1,"warm batch establishes common accepted physical cache");
        positive(Operation::keep,*f,mode);expect(same(f->cache.value,f->savedCache),"warm keep preserves valid cache bytewise");
    }
}
void snapshotsAndMaster(std::uint64_t mode){
    for(unsigned id=0;id<24;++id){auto f=std::make_unique<PairFixture>();initialize(*f,0,0,2,1,600+id);admit(*f,mode);
        Values changed;newValues(changed);if(id==11&&changed[id]==f->cache.value.physical[id])changed[id]=1.f;
        require(changed[id]!=f->cache.value.physical[id]);f->values[id]=changed[id];
        positive(Operation::snapshot,*f,mode);
        positive(Operation::snapshot,*f,mode);expect(same(f->state.value,f->saved),"identical accepted snapshot does not force/tick/condition owners");
    }
    auto f=std::make_unique<PairFixture>();initialize(*f,0,0,2,1,650);admit(*f,mode);
    f->values[3]=.88f;f->values[6]=.77f;f->values[13]=.66f;positive(Operation::snapshot,*f,mode);
    for(unsigned tick=1;tick<=12;++tick){
        markAudio(*f);positive(Operation::snapshot,*f,mode);expect(same(f->state.value,f->saved),"repeated snapshot cannot restart pending Master ramps");
        std::uint32_t word=7919u+tick;for(auto& c:f->audio)for(auto& x:c)x=random(word,.01f);
        countHeap=true;const bool ok=mac::processPreparedD30StarAmpStereoBlock32(f->audio[0].data(),f->audio[1].data(),modelData,f->state.value,f->work.value);countHeap=false;
        expect(ok,"frozen real stereo body advances prepared ramp fixture");if(!ok)return;
        for(const auto& s:f->state.value)expect(s.d30Owner.publicD30[3].remaining==256-tick
            &&s.starOwner.mono[1].remaining==96-tick&&s.leadMaster.remaining==96-tick,
            "one shared snapshot event leaves each independent256/96/96 owner progressing once per block");
    }
    f->values[16]=0.f;markAudio(*f);positive(Operation::snapshot,*f,mode);
    f->values[16]=f32(0x80000000u);positive(Operation::snapshot,*f,mode);
    expect(same(f->state.value,f->saved)&&bits(f->cache.value.physical[16])==0x80000000u,
        "+0/-0 emit no setters while accepted cache adopts the new request bits");
    f->values[23]=0.f;positive(Operation::snapshot,*f,mode);
    f->values[23]=f32(0x80000000u);positive(Operation::snapshot,*f,mode);
    expect(same(f->state.value,f->saved)&&bits(f->cache.value.physical[23])==0x80000000u,
        "+0/-0 selector changes cache bits without dispatch or setters");
}
void naturalRightFailures(std::uint64_t mode){
    for(Operation op:{Operation::fresh,Operation::keep,Operation::batch,Operation::snapshot}){
        auto f=std::make_unique<PairFixture>();initialize(*f,0,0,2,1,700+unsigned(op));admit(*f,mode);
        f->state.value[0].starNeural.recurrent.hidden[0]=.125f;
        f->state.value[0].router.alignment[0].samples[0]=.0625f;
        if(op==Operation::fresh)f->pe[1].lead.outputTiming.sampleRate=44100.f;
        else if(op==Operation::keep)f->state.value[1].starOwner.audio[0].target=std::numeric_limits<float>::max();
        else if(op==Operation::batch)f->state.value[1].lead.fadeTiming.sampleRate=44100.f;
        else {f->state.value[1].otherPublic[0].mode=7;newValues(f->values);}
        // Defensive negatives outside prepared/range/finite-derived positive
        // preconditions. Real frozen guards supply false; no stand-in/math fit.
        save(*f);countHeap=true;bool left;
        if(op==Operation::snapshot){left=true;for(unsigned id=0;id<24&&left;++id)
            if(f->values[id]!=f->savedCache.physical[id])left=mac::setPreparedD30StarAmpTarget(f->expected[0],static_cast<pe::AmpParameterId>(id),f->values[id]);}
        else left=monoLifecycle(op,0,*f);countHeap=false;
        expect(left,"independent real left accepts before right rejection");if(!left)continue;
        expect(!call(op,*f),"right natural guard propagates false");++lateRight;
        expect(same(f->state.value,f->saved)&&same(f->cache.value,f->savedCache),"right false preserves both caller States and all cache bytes");
        bytes(&f->work.value.candidate[0],&f->expected[0],sizeof(f->expected[0]),"left candidate reached complete successful mono result");
        expect(!same(f->work.value.candidate[0],f->saved[0]),"left success was not an early preflight return");
        expect(audioUnchanged(*f)&&same(f->pe,f->peSaved)&&same(f->values,f->valuesSaved)&&f->intact()&&fpcr()==mode,
            "right rollback preserves const inputs/audio/canaries/FPCR");
        if(op==Operation::snapshot){
            expect(target(f->work.value.candidate[1],0)==f->values[0]&&target(f->work.value.candidate[1],5)==f->values[5]
                &&target(f->work.value.candidate[1],13)==target(f->saved[1],13),"right snapshot prefix D30/Star staged before bad Lead13, with rejected node untouched");
        }else expect(same(f->work.value.candidate[1],f->saved[1]),"right rejected mono lifecycle never commits its partial monoWork to pair candidate");
    }
}
void rawSelectors(std::uint64_t mode){
    for(float raw:{-1.f,1.75f,3.75f})for(Operation op:{Operation::fresh,Operation::batch,Operation::snapshot}){
        auto f=std::make_unique<PairFixture>();initialize(*f,0,0,2,1,1000+unsigned(op));
        if(op==Operation::snapshot)admit(*f,mode);
        f->values[23]=raw;positive(op,*f,mode);++rawSelectorCases;
        for(unsigned ch=0;ch<2;++ch){
            expect(bits(target(f->state.value[ch],23))==bits(raw)&&bits(f->cache.value.physical[23])==bits(raw),"cache and public selector retain raw accepted bits outside old OWN0..2 narrowing");
            if(op==Operation::snapshot)expect(same(f->state.value[ch].router,f->saved[ch].router),"snapshot only schedules raw selector, never dispatches clamp/floor");
            else expect(f->state.value[ch].router.requestedModel==unsigned(std::floor(std::fmax(0.f,std::fmin(raw,2.f)))),"qualified force dispatch alone applies selector clamp/floor");
        }
    }
    auto changed=std::make_unique<PairFixture>();initialize(*changed,0,0,0,1,1010);changed->values[23]=3.f;
    positive(Operation::batch,*changed,mode);
    for(const auto& s:changed->state.value)require(s.router.currentModel==0&&s.router.requestedModel==2&&s.router.pending==1);
    auto identical=std::make_unique<PairFixture>();std::memcpy(identical.get(),changed.get(),sizeof(PairFixture));
    changed->values[23]=4.f;positive(Operation::snapshot,*changed,mode);
    identical->values[23]=3.f;positive(Operation::snapshot,*identical,mode);
    expect(same(identical->state.value,identical->saved)&&!same(changed->state.value,identical->state.value),"raw3->4 is a distinct event despite identical clamped route2; identical3 is deduplicated");
    for(unsigned ch=0;ch<2;++ch)expect(same(changed->state.value[ch].router,identical->state.value[ch].router),"raw snapshot leaves pending Router unchanged until processing");
    for(unsigned ch=0;ch<2;++ch)for(unsigned i=0;i<32;++i)changed->audio[ch][i]=identical->audio[ch][i]=float(i+1)*.0003f;
    countHeap=true;
    const bool a=mac::processPreparedD30StarAmpStereoBlock32(changed->audio[0].data(),changed->audio[1].data(),modelData,changed->state.value,changed->work.value);
    const bool b=mac::processPreparedD30StarAmpStereoBlock32(identical->audio[0].data(),identical->audio[1].data(),modelData,identical->state.value,identical->work.value);
    countHeap=false;expect(a&&b,"real stereo dispatch accepts raw-selector witness fixtures");
    for(unsigned ch=0;ch<2;++ch)expect(changed->state.value[ch].router.currentModel==2&&changed->state.value[ch].router.pending==0
        &&identical->state.value[ch].router.currentModel==0&&identical->state.value[ch].router.pending==1,"new raw4 callback resolves old pending before same-route comparison; suppressing it changes model timing");
    expect(changed->intact()&&identical->intact()&&fpcr()==mode,"raw route witness canaries/FPCR");++rawRouteWitnesses;
}
void cacheFlagsAndUnchanged(std::uint64_t mode){
    for(unsigned char flag:{0u,2u,255u}){auto f=std::make_unique<PairFixture>();initialize(*f,0,0,2,1,1100+flag);admit(*f,mode);
        std::memcpy(&f->cache.value.valid,&flag,1);for(auto& x:f->cache.value.physical)x=f32(0x7fc21635);
        save(*f);auto oldWork=std::make_unique<Work>();std::memcpy(oldWork.get(),&f->work.value,sizeof(Work));
        expect(!call(Operation::snapshot,*f)&&same(f->state.value,f->saved)&&same(f->cache.value,f->savedCache)&&same(f->work.value,*oldWork),"flag0/2/ff snapshot rejects by representation without reading invalid bool or cached physical");++cacheFlagCases;
        positive(Operation::keep,*f,mode);expect(flagByte(f->cache.value)==flag&&same(f->cache.value,f->savedCache),"keep-targets preserves all100 cache bytes, even invalid flag/NaN physical");
        positive(Operation::fresh,*f,mode);expect(flagByte(f->cache.value)==1,"fresh canonicalizes flag only after both channels accept");
        std::memcpy(&f->cache.value.valid,&flag,1);for(auto& x:f->cache.value.physical)x=f32(0x7fc21635);
        positive(Operation::batch,*f,mode);expect(flagByte(f->cache.value)==1,"batch never consults old flag/physical and canonicalizes after two successes");
        expect(f->intact()&&fpcr()==mode,"flag-domain redzones and inherited FPCR");
    }
    {
        auto f=std::make_unique<PairFixture>();initialize(*f,0,0,1,1,1110);admit(*f,mode);
        f->cache.value.physical[7]=f32(0x7fc12345);save(*f);auto oldWork=std::make_unique<Work>();std::memcpy(oldWork.get(),&f->work.value,sizeof(Work));
        expect(!call(Operation::snapshot,*f)&&same(f->state.value,f->saved)&&same(f->cache.value,f->savedCache)&&same(f->work.value,*oldWork),"valid flag with nonfinite cached physical rejects before staging");
    }
    {
        auto f=std::make_unique<PairFixture>();initialize(*f,0,0,1,1,1111);admit(*f,mode);
        f->state.value[1].d30Owner.outputGain.current=f32(0x7fc12345);physical(f->state.value[0],f->values);
        save(*f);auto oldWork=std::make_unique<Work>();std::memcpy(oldWork.get(),&f->work.value,sizeof(Work));
        expect(call(Operation::snapshot,*f)&&same(f->state.value,f->saved)&&same(f->work.value,*oldWork)&&audioUnchanged(*f),"unchanged accepted snapshot is not readiness/recovery: no setters or Work writes despite bad DSP field");
        expect(f->intact()&&fpcr()==mode,"unchanged policy canaries/FPCR");
    }
}
void finiteRightOverflow(std::uint64_t mode){
    auto f=std::make_unique<PairFixture>();initialize(*f,0,0,0,1,1200);admit(*f,mode);
    f->state.value[1].otherPublic[10].current=-std::numeric_limits<float>::max();
    f->values[0]=.81f;f->values[5]=.74f;f->values[23]=std::numeric_limits<float>::max();save(*f);
    expect(!call(Operation::snapshot,*f)&&same(f->state.value,f->saved)&&same(f->cache.value,f->savedCache),"finite max raw selector reaches leaves: right subtraction overflow rolls back both States/cache");++finiteExtremeCases;
    expect(target(f->work.value.candidate[0],23)==std::numeric_limits<float>::max()
        &&target(f->work.value.candidate[1],0)==.81f&&target(f->work.value.candidate[1],5)==.74f
        &&target(f->work.value.candidate[1],23)==target(f->saved[1],23),"finite extreme witness: complete left and right prefix precede last-ID failure");
    expect(audioUnchanged(*f)&&f->intact()&&fpcr()==mode,"finite overflow preserves all512 scratch-audio bytes/canaries/FPCR");
}
void ascendingOrder(std::uint64_t mode){
    for(unsigned fail=0;fail<24;++fail){auto f=std::make_unique<PairFixture>();initialize(*f,0,0,2,1,800+fail);admit(*f,mode);newValues(f->values);
        if(fail<5){f->state.value[0].d30Owner.publicD30[fail].current=-std::numeric_limits<float>::max();f->values[fail]=std::numeric_limits<float>::max();}
        else if(fail<12)f->values[fail]=fail==11?2.25f:1.25f;
        else if(fail==12){f->state.value[0].starOwner.publicStar[7].current=-std::numeric_limits<float>::max();f->values[12]=std::numeric_limits<float>::max();}
        else f->state.value[0].otherPublic[fail-13].mode=7;
        // Finite computed-overflow negatives preserve the full prepared node
        // profile before their own ID. Do not poison a later D30/Star mode:
        // the full owner guard would then legitimately reject at its FIRST ID.
        save(*f);expect(!call(Operation::snapshot,*f),"ascending-ID boundary rejects at selected natural guard");++orderWitnesses;
        expect(same(f->state.value,f->saved)&&same(f->cache.value,f->savedCache),"rejected ordered snapshot is not cached or partially committed");
        for(unsigned id=0;id<24;++id)expect(bits(target(f->work.value.candidate[0],id))==bits(id<fail?f->values[id]:target(f->saved[0],id)),
            "left Work contains exactly the changed-ID prefix before failure");
        expect(same(f->work.value.candidate[1],f->saved[1]),"right receives no setters until complete successful left sequence");
        expect(audioUnchanged(*f)&&f->intact()&&fpcr()==mode,"ordered failure preserves audio/canaries/FPCR");
    }
}
void preflightAndAliases(std::uint64_t mode){auto f=std::make_unique<PairFixture>();initialize(*f,1,0,2,1,900);admit(*f,mode);
    auto workBefore=std::make_unique<Work>();
    for(Operation op:{Operation::fresh,Operation::batch,Operation::snapshot})for(unsigned id=0;id<24;++id)
        for(float invalid:{f32(0x7fc12345),f32(0x7f800000),f32(0xff800000)}){
            physical(f->state.value[0],f->values);f->values[id]=invalid;
            save(*f);std::memcpy(workBefore.get(),&f->work.value,sizeof(Work));expect(!call(op,*f),"each nonfinite lane rejects before staging");
            expect(same(f->state.value,f->saved)&&same(f->cache.value,f->savedCache)&&same(f->work.value,*workBefore),"nonfinite preflight preserves every State/cache/Work byte");
        }
    physical(f->state.value[0],f->values);
    // Both aliases are actual C++ subobjects, never forged typed references.
    for(Operation op:{Operation::fresh,Operation::batch,Operation::snapshot}){
        save(*f);std::memcpy(workBefore.get(),&f->work.value,sizeof(Work));countHeap=true;bool ok;
        if(op==Operation::fresh)ok=mac::applyFreshPreparedD30StarAmpPairLifecycle(f->pe,f->cache.value.physical,modelData,f->state.value,f->cache.value,f->work.value);
        else if(op==Operation::batch)ok=mac::applyWarmPreparedD30StarAmpPairLifecycle(f->cache.value.physical,modelData,f->state.value,f->cache.value,f->work.value);
        else ok=mac::setPreparedD30StarAmpPairSnapshot(f->cache.value.physical,modelData,f->state.value,f->cache.value,f->work.value);
        countHeap=false;++entries;expect(!ok&&same(f->state.value,f->saved)&&same(f->cache.value,f->savedCache)&&same(f->work.value,*workBefore),"physical=cache.physical legal containment alias rejects without writes");
    }
    for(Operation op:{Operation::fresh,Operation::keep,Operation::batch,Operation::snapshot}){
        std::memcpy(&f->work.value.candidate,&f->state.value,sizeof(States));save(*f);std::memcpy(workBefore.get(),&f->work.value,sizeof(Work));countHeap=true;bool ok;
        if(op==Operation::fresh)ok=mac::applyFreshPreparedD30StarAmpPairLifecycle(f->pe,f->values,modelData,f->work.value.candidate,f->cache.value,f->work.value);
        else if(op==Operation::keep)ok=mac::applyWarmPreparedD30StarAmpPairLifecycle(modelData,f->work.value.candidate,f->cache.value,f->work.value);
        else if(op==Operation::batch)ok=mac::applyWarmPreparedD30StarAmpPairLifecycle(f->values,modelData,f->work.value.candidate,f->cache.value,f->work.value);
        else ok=mac::setPreparedD30StarAmpPairSnapshot(f->values,modelData,f->work.value.candidate,f->cache.value,f->work.value);
        countHeap=false;++entries;expect(!ok&&same(f->state.value,f->saved)&&same(f->cache.value,f->savedCache)&&same(f->work.value,*workBefore),"live states=Work.candidate alias rejects before mutation");
    }
    expect(f->intact()&&fpcr()==mode,"all preflight negatives preserve canaries and FPCR");
}
template<class T>auto modelDigest(const T& object){std::array<unsigned char,CC_SHA256_DIGEST_LENGTH> d{};CC_SHA256(&object,sizeof(object),d.data());return d;}
auto modelHashes(){return std::array<std::array<unsigned char,CC_SHA256_DIGEST_LENGTH>,6>{{modelDigest(modelData),modelDigest(mac::macD30ModelData()),
    modelDigest(pe::leadFrontModelData()),modelDigest(pe::leadBackModelData()),modelDigest(pe::leadAlternateFrontModelData()),modelDigest(pe::leadAlternateBackModelData())}};}
} // namespace
void* operator new(std::size_t n){if(countHeap.load(std::memory_order_relaxed))++news;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(countHeap.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
void* operator new(std::size_t n,std::align_val_t a){if(countHeap.load(std::memory_order_relaxed))++news;void* p=nullptr;if(posix_memalign(&p,static_cast<std::size_t>(a),n?n:1)!=0)throw std::bad_alloc();return p;}
void* operator new[](std::size_t n,std::align_val_t a){return ::operator new(n,a);}
void operator delete(void* p,std::align_val_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::align_val_t)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t,std::align_val_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t,std::align_val_t)noexcept{::operator delete(p);}
int main(){RestoreFp restore;const auto models=modelHashes();
    for(const auto mode:{std::uint64_t(0),std::uint64_t(0x01000000)}){fpcr(mode);expect(fpcr()==mode,"tests install FPCR0/FZ1 explicitly");
        phase="lifecycle36cross";lifecycleCases(mode);phase="snapshots/master";snapshotsAndMaster(mode);
        phase="raw selector fidelity";rawSelectors(mode);phase="cache flag domains";cacheFlagsAndUnchanged(mode);
        phase="right guards";naturalRightFailures(mode);phase="finite right overflow";finiteRightOverflow(mode);
        phase="ascending IDs";ascendingOrder(mode);phase="preflight";preflightAndAliases(mode);}
    expect(news==0&&deletes==0,"no counted new/delete in pair, mono references or frozen process calls");expect(modelHashes()==models,"all six shared models remain immutable");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"failures\":%llu,\"pair_entries\":%llu,\"mono_lifecycle_references\":%llu,\"late_right_guards\":%llu,\"ascending_id_prefix_witnesses\":%llu,\"raw_selector_cases\":%llu,\"raw_route_pending_witnesses\":%llu,\"cache_flag_negative_cases\":%llu,\"finite_right_overflow_cases\":%llu,\"new\":%llu,\"delete\":%llu,\"State_pair_bytes\":%zu,\"Work_bytes\":%zu,\"Cache_bytes\":%zu,\"untouched_work_audio_bytes\":512,\"fpcr_modes\":[0,16777216],\"new_original_calls\":0,\"scope\":\"OWN_prepared_D30Star_pair_control_raw_cache_not_Source_or_Native\"}\n",
        failures?"false":"true",checks,failures,entries,monoReferences,lateRight,orderWitnesses,rawSelectorCases,rawRouteWitnesses,cacheFlagCases,finiteExtremeCases,news.load(),deletes.load(),sizeof(States),sizeof(Work),sizeof(Cache));
    return failures?1:0;
}
