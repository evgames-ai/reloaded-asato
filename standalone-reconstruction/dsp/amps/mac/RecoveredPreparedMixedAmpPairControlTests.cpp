#include "RecoveredPreparedMixedAmpPairControl.hpp"
#include "PreparedMixedAmpTestSupport.hpp"
#include <atomic>
#include <limits>
#include <memory>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error OWN prepared pair-control tests require Apple ARM64.
#endif
namespace {
using namespace preparedMixedTest;
using States=mac::PreparedMixedAmpStatePair;
using Cache=mac::PreparedMixedAmpPairControlCache;
using PePair=mac::PreparedMixedAmpPePair;
using Values=mac::PreparedMixedAmpPhysical24;
using Work=mac::PreparedMixedAmpStereoWork;
std::atomic<bool> countHeap{false};
std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,entries=0,monoReferences=0,lateRight=0,orderWitnesses=0;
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
    PePair pe,peSaved;
    Values values,valuesSaved;
    std::array<mac::PreparedMixedAmpWork,2> referenceWork;
    std::array<unsigned char,512> audioBefore;
    std::array<std::array<float,32>,2> audio{};
    bool intact()const{return state.intact()&&work.intact()&&cache.intact();}
};
enum class Operation {fresh,keep,batch,snapshot};
void physical(const mac::PreparedMixedAmpState& s,Values& v){
    for(unsigned id=0;id<24;++id)v[id]=id>=5&&id<=12?s.starOwner.publicStar[id-5].target:s.otherPublic[id<5?id:id-8].target;
}
float target(const mac::PreparedMixedAmpState& s,unsigned id){
    return id>=5&&id<=12?s.starOwner.publicStar[id-5].target:s.otherPublic[id<5?id:id-8].target;
}
void slice(const mac::PreparedMixedAmpState& s,mac::PreparedMixedAmpPeSlice& p){
    std::memcpy(&p.clean,&s.clean,sizeof(p.clean));std::memcpy(&p.lead,&s.lead,sizeof(p.lead));
    std::memcpy(&p.otherPublic,&s.otherPublic,sizeof(p.otherPublic));std::memcpy(&p.leadMaster,&s.leadMaster,sizeof(p.leadMaster));
    std::memcpy(&p.cleanControls,&s.cleanControls,sizeof(p.cleanControls));std::memcpy(&p.leadControls,&s.leadControls,sizeof(p.leadControls));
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
    auto source=std::make_unique<preparedMixedTest::Fixture>();
    std::memset(&f.pe,0,sizeof(f.pe));std::memset(&f.referenceWork,0,sizeof(f.referenceWork));
    prepare(*source,lm,lp,seed);std::memcpy(&f.state.value[0],&source->state.value,sizeof(source->state.value));slice(source->state.value,f.pe[0]);
    prepare(*source,rm,rp,seed+37);std::memcpy(&f.state.value[1],&source->state.value,sizeof(source->state.value));slice(source->state.value,f.pe[1]);
    physical(f.state.value[0],f.values);
    // Invalid cache is deliberately unread by lifecycle, never a physical default.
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
    if(op==Operation::fresh)return mac::applyFreshPreparedMixedAmpLifecycle(f.pe[ch],f.values,modelData,f.expected[ch],f.referenceWork[ch]);
    if(op==Operation::batch)return mac::applyWarmPreparedMixedAmpLifecycle(f.values,modelData,f.expected[ch],f.referenceWork[ch]);
    return mac::applyWarmPreparedMixedAmpLifecycle(modelData,f.expected[ch],f.referenceWork[ch]);
}
bool reference(Operation op,PairFixture& f){
    if(op==Operation::snapshot){
        if(!f.expectedCache.valid)return false;
        for(unsigned ch=0;ch<2;++ch)for(unsigned id=0;id<24;++id)
            if(f.values[id]!=f.expectedCache.physical[id]
               &&!mac::setPreparedMixedAmpTarget(f.expected[ch],static_cast<pe::AmpParameterId>(id),f.values[id]))return false;
    }else if(!monoLifecycle(op,0,f)||!monoLifecycle(op,1,f))return false;
    if(op!=Operation::keep)accept(f.values,f.expectedCache);
    return true;
}
bool call(Operation op,PairFixture& f){countHeap=true;bool ok;
    if(op==Operation::fresh)ok=mac::applyFreshPreparedMixedAmpPairLifecycle(f.pe,f.values,modelData,f.state.value,f.cache.value,f.work.value);
    else if(op==Operation::keep)ok=mac::applyWarmPreparedMixedAmpPairLifecycle(modelData,f.state.value,f.cache.value,f.work.value);
    else if(op==Operation::batch)ok=mac::applyWarmPreparedMixedAmpPairLifecycle(f.values,modelData,f.state.value,f.cache.value,f.work.value);
    else ok=mac::setPreparedMixedAmpPairSnapshot(f.values,modelData,f.state.value,f.cache.value,f.work.value);
    countHeap=false;++entries;return ok;
}
void positive(Operation op,PairFixture& f,std::uint64_t mode){
    save(f);countHeap=true;const bool ref=reference(op,f);countHeap=false;
    const bool ok=call(op,f);expect(ref&&ok,"real pair and two explicit mono references accept");
    if(ref&&ok){bytes(&f.state.value,&f.expected,sizeof(f.expected),"all66704 State bytes match independent mono sequence");
        bytes(&f.cache.value,&f.expectedCache,sizeof(f.expectedCache),"accepted cache and its padding match explicit policy");}
    expect(audioUnchanged(f)&&f.intact(),"control/lifecycle never touches512 Work audio bytes or canaries");
    expect(same(f.pe,f.peSaved)&&same(f.values,f.valuesSaved),"const slices and physical input remain bytewise unchanged");
    expect(fpcr()==mode,"pair/mono references preserve caller FPCR");
}
void admit(PairFixture& f,std::uint64_t mode){positive(Operation::batch,f,mode);require(f.cache.value.valid);}
void newValues(Values& v){
    v.fill(.83f);v[4]=-4.25f;v[12]=-6.25f;v[22]=-3.75f;v[11]=2.f;v[15]=0.f;v[16]=1.f;v[23]=2.f;
}
void lifecycleCases(std::uint64_t mode){unsigned serial=0;
    for(unsigned lm=0;lm<3;++lm)for(unsigned rm=0;rm<3;++rm)for(unsigned lp=0;lp<2;++lp)for(unsigned rp=0;rp<2;++rp){
        auto f=std::make_unique<PairFixture>();initialize(*f,lm,lp,rm,rp,200+serial++);
        f->values[5]=.71f;f->values[6]=.29f;f->values[11]=2.f;f->values[12]=-4.25f;f->values[23]=float((lm+rm)%3);
        positive(Operation::fresh,*f,mode);expect(f->cache.value.valid,"fresh explicit physical establishes cache");
        initialize(*f,lm,lp,rm,rp,400+serial);
        positive(Operation::keep,*f,mode);
        expect(!f->cache.value.valid&&same(f->cache.value,f->savedCache),"warm keep preserves invalid cache including unread NaNs");
        save(*f);auto workBefore=std::make_unique<Work>();std::memcpy(workBefore.get(),&f->work.value,sizeof(Work));
        expect(!call(Operation::snapshot,*f)&&same(f->state.value,f->saved)&&same(f->cache.value,f->savedCache)
            &&same(f->work.value,*workBefore),"ordinary snapshot requires valid cache before writes");
        f->values[0]=.63f;f->values[6]=.67f;f->values[13]=.61f;f->values[23]=float((lm+rm+1)%3);
        positive(Operation::batch,*f,mode);expect(f->cache.value.valid,"warm batch establishes common accepted physical cache");
        positive(Operation::keep,*f,mode);expect(same(f->cache.value,f->savedCache),"warm keep preserves valid cache bytewise");
    }
}
void snapshotsAndMaster(std::uint64_t mode){
    for(unsigned id=0;id<24;++id){auto f=std::make_unique<PairFixture>();initialize(*f,0,0,2,1,600+id);admit(*f,mode);
        Values changed;newValues(changed);require(changed[id]!=f->cache.value.physical[id]);f->values[id]=changed[id];
        positive(Operation::snapshot,*f,mode);
        positive(Operation::snapshot,*f,mode);expect(same(f->state.value,f->saved),"identical accepted snapshot does not force/tick/condition owners");
    }
    auto f=std::make_unique<PairFixture>();initialize(*f,0,0,2,1,650);admit(*f,mode);
    f->values[3]=.88f;f->values[6]=.77f;f->values[13]=.66f;positive(Operation::snapshot,*f,mode);
    for(unsigned tick=1;tick<=12;++tick){
        markAudio(*f);positive(Operation::snapshot,*f,mode);expect(same(f->state.value,f->saved),"repeated snapshot cannot restart pending Master ramps");
        std::uint32_t word=7919u+tick;for(auto& c:f->audio)for(auto& x:c)x=random(word,.01f);
        countHeap=true;const bool ok=mac::processPreparedMixedAmpStereoBlock32(f->audio[0].data(),f->audio[1].data(),modelData,f->state.value,f->work.value);countHeap=false;
        expect(ok,"frozen real stereo body advances prepared ramp fixture");if(!ok)return;
        for(const auto& s:f->state.value)expect(s.otherPublic[3].remaining==256-tick
            &&s.starOwner.mono[1].remaining==96-tick&&s.leadMaster.remaining==96-tick,
            "one shared snapshot event leaves each independent256/96/96 owner progressing once per block");
    }
    f->values[16]=0.f;markAudio(*f);positive(Operation::snapshot,*f,mode);
    f->values[16]=f32(0x80000000u);positive(Operation::snapshot,*f,mode);
    expect(same(f->state.value,f->saved)&&bits(f->cache.value.physical[16])==0x80000000u,
        "+0/-0 emit no setters while accepted cache adopts the new request bits");
}
void naturalRightFailures(std::uint64_t mode){
    for(Operation op:{Operation::fresh,Operation::keep,Operation::batch,Operation::snapshot}){
        auto f=std::make_unique<PairFixture>();initialize(*f,0,0,2,1,700+unsigned(op));admit(*f,mode);
        f->state.value[0].starNeural.recurrent.hidden[0]=.125f;
        f->state.value[0].router.alignment[0].samples[0]=.0625f;
        if(op==Operation::fresh)f->pe[1].clean.outputTiming.sampleRate=44100.f;
        else if(op==Operation::keep)f->state.value[1].starOwner.audio[0].target=std::numeric_limits<float>::max();
        else if(op==Operation::batch)f->state.value[1].lead.fadeTiming.sampleRate=44100.f;
        else {f->state.value[1].otherPublic[0].mode=7;newValues(f->values);}
        // Defensive negatives outside prepared/range/finite-derived positive
        // preconditions. Real frozen guards supply false; no stand-in/math fit.
        save(*f);countHeap=true;bool left;
        if(op==Operation::snapshot){left=true;for(unsigned id=0;id<24&&left;++id)
            if(f->values[id]!=f->savedCache.physical[id])left=mac::setPreparedMixedAmpTarget(f->expected[0],static_cast<pe::AmpParameterId>(id),f->values[id]);}
        else left=monoLifecycle(op,0,*f);countHeap=false;
        expect(left,"independent real left accepts before right rejection");if(!left)continue;
        expect(!call(op,*f),"right natural guard propagates false");++lateRight;
        expect(same(f->state.value,f->saved)&&same(f->cache.value,f->savedCache),"right false preserves both caller States and all cache bytes");
        bytes(&f->work.value.candidate[0],&f->expected[0],sizeof(f->expected[0]),"left candidate reached complete successful mono result");
        expect(!same(f->work.value.candidate[0],f->saved[0]),"left success was not an early preflight return");
        expect(audioUnchanged(*f)&&same(f->pe,f->peSaved)&&same(f->values,f->valuesSaved)&&f->intact()&&fpcr()==mode,
            "right rollback preserves const inputs/audio/canaries/FPCR");
    }
}
void ascendingOrder(std::uint64_t mode){
    for(unsigned fail=0;fail<24;++fail){auto f=std::make_unique<PairFixture>();initialize(*f,0,0,2,1,800+fail);admit(*f,mode);newValues(f->values);
        if(fail<5||fail>12)f->state.value[0].otherPublic[fail<5?fail:fail-8].mode=7;
        else if(fail<12)f->values[fail]=fail==11?2.25f:1.25f;
        else {f->state.value[0].starOwner.publicStar[7].current=-std::numeric_limits<float>::max();f->values[12]=std::numeric_limits<float>::max();}
        // Each defensive negative is first encountered at its own ID. For12,
        // finite target-current overflow is rejected by the unmodified leaf.
        save(*f);expect(!call(Operation::snapshot,*f),"ascending-ID boundary rejects at selected natural guard");++orderWitnesses;
        expect(same(f->state.value,f->saved)&&same(f->cache.value,f->savedCache),"rejected ordered snapshot is not cached or partially committed");
        for(unsigned id=0;id<24;++id)expect(bits(target(f->work.value.candidate[0],id))==bits(id<fail?f->values[id]:target(f->saved[0],id)),
            "left Work prefix contains exactly IDs before the failing ID");
        expect(same(f->work.value.candidate[1],f->saved[1]),"right receives no setters until complete successful left sequence");
        expect(audioUnchanged(*f)&&f->intact()&&fpcr()==mode,"ordered failure retains Work audio/canaries/FPCR");
    }
}
void preflightAndAliases(std::uint64_t mode){auto f=std::make_unique<PairFixture>();initialize(*f,1,0,2,1,900);admit(*f,mode);
    auto workBefore=std::make_unique<Work>();
    for(Operation op:{Operation::fresh,Operation::batch,Operation::snapshot})for(unsigned kind=0;kind<4;++kind){
        physical(f->state.value[0],f->values);f->values[kind==0?5:23]=kind==0?std::numeric_limits<float>::quiet_NaN():kind==1?-1.f:kind==2?3.f:std::numeric_limits<float>::infinity();
        save(*f);std::memcpy(workBefore.get(),&f->work.value,sizeof(Work));expect(!call(op,*f),"NaN/nonfinite/invalid selector preflight rejects");
        expect(same(f->state.value,f->saved)&&same(f->cache.value,f->savedCache)&&same(f->work.value,*workBefore),"input preflight performs no State/cache/Work write");
    }
    physical(f->state.value[0],f->values);
    // Both aliases are actual C++ subobjects, never forged typed references.
    for(Operation op:{Operation::fresh,Operation::batch,Operation::snapshot}){
        save(*f);std::memcpy(workBefore.get(),&f->work.value,sizeof(Work));countHeap=true;bool ok;
        if(op==Operation::fresh)ok=mac::applyFreshPreparedMixedAmpPairLifecycle(f->pe,f->cache.value.physical,modelData,f->state.value,f->cache.value,f->work.value);
        else if(op==Operation::batch)ok=mac::applyWarmPreparedMixedAmpPairLifecycle(f->cache.value.physical,modelData,f->state.value,f->cache.value,f->work.value);
        else ok=mac::setPreparedMixedAmpPairSnapshot(f->cache.value.physical,modelData,f->state.value,f->cache.value,f->work.value);
        countHeap=false;++entries;expect(!ok&&same(f->state.value,f->saved)&&same(f->cache.value,f->savedCache)&&same(f->work.value,*workBefore),"physical=cache.physical legal containment alias rejects without writes");
    }
    for(Operation op:{Operation::fresh,Operation::keep,Operation::batch,Operation::snapshot}){
        std::memcpy(&f->work.value.candidate,&f->state.value,sizeof(States));save(*f);std::memcpy(workBefore.get(),&f->work.value,sizeof(Work));countHeap=true;bool ok;
        if(op==Operation::fresh)ok=mac::applyFreshPreparedMixedAmpPairLifecycle(f->pe,f->values,modelData,f->work.value.candidate,f->cache.value,f->work.value);
        else if(op==Operation::keep)ok=mac::applyWarmPreparedMixedAmpPairLifecycle(modelData,f->work.value.candidate,f->cache.value,f->work.value);
        else if(op==Operation::batch)ok=mac::applyWarmPreparedMixedAmpPairLifecycle(f->values,modelData,f->work.value.candidate,f->cache.value,f->work.value);
        else ok=mac::setPreparedMixedAmpPairSnapshot(f->values,modelData,f->work.value.candidate,f->cache.value,f->work.value);
        countHeap=false;++entries;expect(!ok&&same(f->state.value,f->saved)&&same(f->cache.value,f->savedCache)&&same(f->work.value,*workBefore),"live states=Work.candidate alias rejects before mutation");
    }
    expect(f->intact()&&fpcr()==mode,"all preflight negatives preserve canaries and FPCR");
}
std::array<std::uint64_t,6> modelHashes(){return {{hash(&modelData,sizeof(modelData)),hash(&pe::d30ModelData(),sizeof(pe::D30ModelData)),
    hash(&pe::leadFrontModelData(),sizeof(pe::LeadFrontModelData)),hash(&pe::leadBackModelData(),sizeof(pe::LeadBackModelData)),
    hash(&pe::leadAlternateFrontModelData(),sizeof(pe::LeadAlternateFrontModelData)),hash(&pe::leadAlternateBackModelData(),sizeof(pe::LeadAlternateBackModelData))}};}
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
        phase="right guards";naturalRightFailures(mode);phase="ascending IDs";ascendingOrder(mode);phase="preflight";preflightAndAliases(mode);}
    expect(news==0&&deletes==0,"no counted new/delete in pair, mono references or frozen process calls");expect(modelHashes()==models,"all six shared models remain immutable");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"failures\":%llu,\"pair_entries\":%llu,\"mono_lifecycle_references\":%llu,\"late_right_guards\":%llu,\"ascending_id_prefix_witnesses\":%llu,\"new\":%llu,\"delete\":%llu,\"State_pair_bytes\":%zu,\"Work_bytes\":%zu,\"Cache_bytes\":%zu,\"untouched_work_audio_bytes\":512,\"fpcr_modes\":[0,16777216],\"new_original_calls\":0,\"scope\":\"OWN_prepared_pair_control_only\"}\n",
        failures?"false":"true",checks,failures,entries,monoReferences,lateRight,orderWitnesses,news.load(),deletes.load(),sizeof(States),sizeof(Work),sizeof(Cache));
    return failures?1:0;
}
