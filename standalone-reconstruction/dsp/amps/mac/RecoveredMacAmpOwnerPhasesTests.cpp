#include "RecoveredMacD30Owner.hpp"
#include "RecoveredMacD30Model.hpp"
#include "RecoveredMacStarOwner.hpp"
#include "MacStarParameterOwnedA64.hpp"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#include <type_traits>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error Mac amp owner phase tests require Apple ARM64.
#endif
namespace {
namespace mac=reloaded::dsp::amps::mac;
using reloaded::dsp::amps::StarModelData;
#include "../StarModelData.inc"
std::atomic<bool> countHeap{false};
std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,publicEntries=0,downstreamEntries=0;
unsigned long long combinedEntries=0,publicReferences=0,comparisonPairs=0,rejections=0;
unsigned long long lateRejections=0,endpointWitnesses=0,unconditionalWitnesses=0;
const char* phase="startup";
std::uint64_t fpcr(){std::uint64_t v;asm volatile("mrs %0, fpcr":"=r"(v));return v;}
void fpcr(std::uint64_t v){asm volatile("msr fpcr, %0"::"r"(v):"memory");}
struct RestoreFp {std::uint64_t saved=fpcr();~RestoreFp(){fpcr(saved);}};
struct Observe {Observe(){countHeap=true;}~Observe(){countHeap=false;}};
void expect(bool ok,const char* message){
    ++checks;if(!ok){++failures;if(failures<16)std::fprintf(stderr,"FAIL [%s] %s\n",phase,message);}
}
template<class T>bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof(T))==0;}
template<class T>struct Guarded {
    std::array<unsigned char,64> prefix;T value{};std::array<unsigned char,64> suffix;
    Guarded(){prefix.fill(0x93);suffix.fill(0x6d);}
    bool intact()const{
        for(auto b:prefix)if(b!=0x93)return false;
        for(auto b:suffix)if(b!=0x6d)return false;
        return true;
    }
};
struct D30 {
    using Owner=mac::D30OwnerState;
    using Neural=reloaded::dsp::amps::D30State;using Model=reloaded::dsp::amps::D30ModelData;
    static constexpr unsigned publicCount=5,innerCount=4,nodeCount=16,masterPublic=3,masterMono=3;
    static auto& publics(Owner& s){return s.publicD30;}
    static const Model& model(){return mac::macD30ModelData();}
    static void initialize(Owner& s){
        s.publicD30[3].steps=256;
        s.nativeCurrent={{.4f,.6f,.3f,.5f}};
        s.levels={.17782794f,.45f,1.1220185f};
    }
    static constexpr std::array<float,5> physical{{.24f,.65f,.43f,.91f,-3.f}};
    static unsigned id(unsigned index){return index;}
};
struct Star {
    using Owner=mac::StarOwnerState;using Neural=mac::StarCoreState;using Model=StarModelData;
    static constexpr unsigned publicCount=8,innerCount=7,nodeCount=25,masterPublic=1,masterMono=1;
    static auto& publics(Owner& s){return s.publicStar;}
    static const Model& model(){return modelData;}
    static void initialize(Owner& s){
        s.publicStar[6].mode=s.mono[6].mode=1;
        s.publicStar[6].target=s.publicStar[6].current=s.mono[6].target=s.mono[6].current=0;
        s.mono[1].steps=96;
        s.nativeCurrent={{.5f,.4f,.6f,.2f,.7f,.3f,0}};
        s.compensationLinear=.45f;
    }
    static constexpr std::array<float,8> physical{{.24f,.91f,.43f,.56f,.2f,.72f,1.25f,-3.f}};
    static unsigned id(unsigned index){return index+5;}
};
template<class T>struct Fixture {Guarded<typename T::Owner> owner;Guarded<typename T::Neural> neural;};
template<class T>auto& node(typename T::Owner& s,unsigned index){
    if(index<T::publicCount)return T::publics(s)[index];index-=T::publicCount;
    if(index<T::publicCount)return s.mono[index];index-=T::publicCount;
    if(index<T::innerCount)return s.inner[index];return s.audio[index-T::innerCount];
}
template<class T>Fixture<T> fixture(unsigned seed=0){
    Fixture<T> f;auto& s=f.owner.value;
    std::memset(&s,0xa5,sizeof(s));
    for(unsigned i=0;i<T::nodeCount;++i){auto& n=node<T>(s,i);
        n.mode=0;n.steps=0;n.remaining=0;n.dirty=0;n.target=n.current=.5f;n.increment=0;
        // These descriptor fields are intentionally nonfinite and unobserved.
        n.declaredDefault=std::numeric_limits<float>::quiet_NaN();
        n.minimum=std::numeric_limits<float>::infinity();n.maximum=-n.minimum;n.skew=n.declaredDefault;
    }
    for(auto& n:s.audio)n.target=n.current=0;
    T::initialize(s);s.audio[1].mode=2;
    s.outputTiming={48000,20};s.polarityTiming={48000,100};
    s.outputGain={.2f,.3f,288};s.polarityGain={.6f,1,512};
    std::uint32_t random=0x6a37d5a1u+seed*7919u;
    auto fill=[&](auto& values,float scale){
        for(auto& v:values){random=random*1664525u+1013904223u;v=(float(random>>8)*0x1p-23f-1.f)*scale;}
    };
    auto& n=f.neural.value;
    fill(n.condition.targetScale,.5f);fill(n.condition.targetOffset,.3f);
    fill(n.condition.currentScale,.4f);fill(n.condition.currentOffset,.2f);
    fill(n.recurrent.hidden,.15f);fill(n.recurrent.scratch,.2f);
    fill(n.features,.2f);fill(n.hyperScratch,.25f);
    return f;
}
template<class T>bool publicTick(Fixture<T>& f){
    Observe observe;++publicEntries;return mac::advanceOwnerPublic32(f.owner.value);
}
template<class T>bool downstreamTick(Fixture<T>& f){
    Observe observe;++downstreamEntries;
    return mac::advanceOwnerDownstream32(f.owner.value,T::model(),f.neural.value);
}
template<class T>bool combinedTick(Fixture<T>& f){
    Observe observe;++combinedEntries;return mac::advanceOwner32(f.owner.value,T::model(),f.neural.value);
}
template<class T>bool event(Fixture<T>& f,unsigned index,float value){
    Observe observe;return mac::setPublicNativePhysicalTarget(f.owner.value,T::id(index),value);
}
template<class T>void independentPublic(typename T::Owner& s){
    Observe observe;++publicReferences;
    for(unsigned i=0;i<T::publicCount;++i){float emitted;
        if(ownedStarReference::tick(&T::publics(s)[i],emitted,true))
            ownedStarReference::target(&s.mono[i],emitted);
    }
}
template<class T>bool currentsPreserved(const typename T::Neural& n,const typename T::Neural& before){
    return same(n.condition.currentScale,before.condition.currentScale)
        &&same(n.condition.currentOffset,before.condition.currentOffset)&&same(n.recurrent,before.recurrent);
}
template<class T>void stream(std::uint64_t mode){
    for(unsigned seed=0;seed<2;++seed){
        auto split=fixture<T>(seed),combined=split;
        for(unsigned i=0;i<T::publicCount;++i)
            expect(event(split,i,T::physical[i])&&event(combined,i,T::physical[i]),"finite prepared events accepted");
        // A steps0 countdown is valid warm state; it must not become a force.
        split.owner.value.mono[2].remaining=combined.owner.value.mono[2].remaining=3;
        split.owner.value.mono[2].increment=combined.owner.value.mono[2].increment=.001f;
        for(unsigned tick=0;tick<544;++tick){
            if(tick==17||tick==97){
                const unsigned i=T::masterPublic;
                expect(event(split,i,T::physical[i])&&event(combined,i,T::physical[i]),"dirty Master duplicate is one explicit event on both paths");
            }
            if(tick==193){
                expect(event(split,0,.42f)&&event(combined,0,.42f),"warm finite Gain event");
                expect(event(split,T::publicCount-1,-6)&&event(combined,T::publicCount-1,-6),"warm Output event");
            }
            auto publicExpected=split.owner.value;const auto beforeNeural=split.neural.value;
            independentPublic<T>(publicExpected);
            expect(publicTick(split),"public phase accepted");
            expect(same(split.owner.value,publicExpected)&&same(split.neural.value,beforeNeural),"public phase full bytes match independent OWN A64 tick+Mono setter, neural untouched");
            const auto publicAfter=T::publics(split.owner.value);
            expect(downstreamTick(split)&&combinedTick(combined),"downstream and combined phase accepted");
            ++comparisonPairs;
            expect(same(split.owner.value,combined.owner.value)&&same(split.neural.value,combined.neural.value),"split and single-transaction success match every owner/neural byte");
            expect(same(T::publics(split.owner.value),publicAfter),"downstream preserves every public byte");
            expect(currentsPreserved<T>(split.neural.value,beforeNeural),"control-only phases preserve conditioning currents and all recurrence/scratch");
            expect(split.owner.intact()&&split.neural.intact()&&combined.owner.intact()&&combined.neural.intact()&&fpcr()==mode,"canaries and inherited FPCR preserved");
        }
    }
}
void endpoints(std::uint64_t mode){
    {
        auto f=fixture<D30>();auto& p=f.owner.value.publicD30[3];
        p.current=.25f;p.target=.5f;p.increment=.125f;p.remaining=2;p.dirty=1;
        expect(publicTick(f)&&p.remaining==1&&p.current==.375f&&p.dirty,"D30 public Master consumes one of two ticks");
        const auto publicAfter=f.owner.value.publicD30;
        expect(downstreamTick(f)&&same(f.owner.value.publicD30,publicAfter),"D30 downstream does not consume public Master a second time");
        expect(publicTick(f)&&p.remaining==0&&p.dirty,"last D30 ramp addition leaves dirty");
        expect(publicTick(f)&&p.current==p.target&&!p.dirty&&!p.remaining,"D30 next public tick emits exact target");
        ++endpointWitnesses;
    }
    {
        auto f=fixture<Star>();auto& m=f.owner.value.mono[1];
        expect(event(f,1,.91f)&&publicTick(f)&&m.remaining==96&&m.current==.5f,"Star public only arms Mono Master96");
        for(unsigned i=0;i<96;++i)expect(downstreamTick(f),"Star Master downstream addition accepted");
        expect(m.remaining==0&&m.dirty,"Star96th downstream addition leaves dirty");
        expect(downstreamTick(f)&&m.current==m.target&&!m.dirty&&!m.remaining,"Star97th downstream emits exact target without another public tick");
        ++endpointWitnesses;
    }
    expect(fpcr()==mode,"endpoint tests preserve FPCR");
}
template<class T>void unconditional(std::uint64_t mode){
    auto f=fixture<T>();const auto before=f;
    expect(publicTick(f)&&same(f,before),"clean public phase does not force a callback or conditioner");
    expect(downstreamTick(f),"clean downstream accepted");
    expect(!same(f.neural.value.condition.targetScale,before.neural.value.condition.targetScale)
        &&same(f.owner.value,before.owner.value)&&currentsPreserved<T>(f.neural.value,before.neural.value),"clean downstream always conditions while preserving owner/current/recurrent bytes");
    expect(f.owner.intact()&&f.neural.intact()&&fpcr()==mode,"unconditional tail canaries/FPCR");
    ++unconditionalWitnesses;
}
template<class T>void rejectedBoth(const Fixture<T>& invalid,std::uint64_t mode){
    auto p=invalid,d=invalid;
    expect(!publicTick(p)&&same(p,invalid),"public complete prepared guard rejects without any byte mutation");
    expect(!downstreamTick(d)&&same(d,invalid),"downstream complete prepared guard rejects without any byte mutation");
    rejections+=2;expect(p.owner.intact()&&p.neural.intact()&&d.owner.intact()&&d.neural.intact()&&fpcr()==mode,"rejected prepared entries preserve canaries and FPCR");
}
template<class T>void guards(std::uint64_t mode){
    for(unsigned i=0;i<T::nodeCount;++i)for(unsigned field=0;field<5;++field){
        auto f=fixture<T>();auto& n=node<T>(f.owner.value,i);
        switch(field){
            case 0:n.mode^=7u;break;case 1:n.steps^=1u;break;
            case 2:n.target=std::numeric_limits<float>::quiet_NaN();break;
            case 3:n.current=std::numeric_limits<float>::infinity();break;
            case 4:n.increment=-std::numeric_limits<float>::infinity();break;
        }
        rejectedBoth(f,mode);
    }
    for(unsigned i=0;i<T::publicCount-1;++i){
        auto f=fixture<T>();f.owner.value.nativeCurrent[i]=std::numeric_limits<float>::quiet_NaN();
        rejectedBoth(f,mode);
    }
    for(unsigned i=0;i<10;++i){
        auto f=fixture<T>();auto& s=f.owner.value;
        float* fields[]{&s.outputTiming.sampleRate,&s.outputTiming.smoothingMilliseconds,
            &s.polarityTiming.sampleRate,&s.polarityTiming.smoothingMilliseconds,
            &s.outputGain.current,&s.outputGain.target,&s.outputGain.remainingSamples,
            &s.polarityGain.current,&s.polarityGain.target,&s.polarityGain.remainingSamples};
        *fields[i]=std::numeric_limits<float>::quiet_NaN();rejectedBoth(f,mode);
    }
    if constexpr(std::is_same_v<T,D30>){
        for(unsigned i=0;i<3;++i){auto f=fixture<T>();auto& levels=f.owner.value.levels;
            float* fields[]{&levels.inputLinear,&levels.compensationLinear,&levels.outputLinear};
            *fields[i]=std::numeric_limits<float>::quiet_NaN();rejectedBoth(f,mode);
        }
    }else{
        auto f=fixture<T>();f.owner.value.compensationLinear=std::numeric_limits<float>::quiet_NaN();rejectedBoth(f,mode);
    }
    // Pairwise-live, disjoint typed objects are the public numerical contract.
    // Do not bind incompatible Model/Neural references onto an Owner to test
    // its defensive address guard: that would invalidate the C++ test itself.
    // The guard ordering is reviewed statically, not claimed as runtime proof.
    {
        auto f=fixture<T>();auto& s=f.owner.value;
        T::publics(s)[0].dirty=1;T::publics(s)[0].target=.75f;
        T::publics(s)[1].dirty=1;T::publics(s)[1].remaining=0;
        T::publics(s)[1].target=std::numeric_limits<float>::max();
        s.mono[1].current=-std::numeric_limits<float>::max();s.mono[1].increment=0;
        const auto before=f;
        expect(!publicTick(f)&&same(f,before),"late Mono setter overflow rolls back earlier public nodes");++rejections;
    }
    {
        auto f=fixture<T>();auto& n=f.owner.value.mono[0];
        n.dirty=1;n.remaining=1;n.current=n.increment=std::numeric_limits<float>::max();
        const auto before=f;
        expect(!downstreamTick(f)&&same(f,before),"downstream FADD overflow rejects before conditioner or real owner writes");++rejections;
    }
    expect(fpcr()==mode,"all extra guard paths preserve FPCR");
}
template<class T>void lateAudio(std::uint64_t mode){
    auto split=fixture<T>();
    expect(event(split,0,.8f)&&event(split,T::masterPublic,.9f)
        &&event(split,T::publicCount-1,-6),"late rejection fixture events accepted");
    split.owner.value.outputTiming={std::numeric_limits<float>::max(),std::numeric_limits<float>::max()};
    auto combined=split;const auto before=split;
    expect(publicTick(split)&&!same(split.owner.value,before.owner.value),"public phase commits despite finite timing whose future product overflows");
    const auto postPublic=split;
    expect(!downstreamTick(split)&&same(split,postPublic),"late gain scheduling overflow preserves downstream entry, including neural targets");
    expect(!combinedTick(combined)&&same(combined,before),"combined API retains its single transaction including the public phase");
    expect(!same(split.owner.value,combined.owner.value),"accepted public changes survive downstream rejection; outer transaction is caller responsibility");
    expect(split.owner.intact()&&split.neural.intact()&&combined.owner.intact()&&combined.neural.intact()&&fpcr()==mode,"late rejection canaries and FPCR");
    rejections+=2;++lateRejections;
}
} // namespace
void* operator new(std::size_t n){if(countHeap)++news;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(p&&countHeap)++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){
    RestoreFp restore;const auto d30Before=D30::model();const auto starBefore=Star::model();
    for(std::uint64_t mode:{0ull,0x1000000ull}){
        fpcr(mode);phase="D30 split stream";stream<D30>(mode);
        phase="Star split stream";stream<Star>(mode);
        phase="ramp endpoints";endpoints(mode);
        phase="clean unconditional tail";unconditional<D30>(mode);unconditional<Star>(mode);
        phase="D30 guards";guards<D30>(mode);phase="Star guards";guards<Star>(mode);
        phase="per-entry and combined atomicity";lateAudio<D30>(mode);lateAudio<Star>(mode);
    }
    phase="final";
    expect(same(D30::model(),d30Before)&&same(Star::model(),starBefore),"entire model data preserved");
    expect(news==0&&deletes==0,"zero ordinary C++ new/delete during observed phase/reference/combined/setter entries");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"failures\":%llu,\"public_entries\":%llu,\"downstream_entries\":%llu,\"combined_entries\":%llu,\"independent_public_comparisons\":%llu,\"split_combined_comparison_pairs\":%llu,\"rejection_entries\":%llu,\"late_audio_rejection_cases\":%llu,\"endpoint_witnesses\":%llu,\"unconditional_witnesses\":%llu,\"new\":%llu,\"delete\":%llu,\"fpcr_modes\":[0,16777216],\"qualification\":\"owned_d30_star_control_phases_not_global_driver_or_native\",\"new_original_calls\":0}\n",
        failures?"false":"true",checks,failures,publicEntries,downstreamEntries,combinedEntries,publicReferences,comparisonPairs,rejections,lateRejections,endpointWitnesses,unconditionalWitnesses,news.load(),deletes.load());
    return failures?1:0;
}
