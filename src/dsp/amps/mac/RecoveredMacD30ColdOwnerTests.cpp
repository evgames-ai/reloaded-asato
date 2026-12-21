#include "RecoveredMacD30ColdOwner.hpp"
#include "RecoveredMacD30Lifecycle.hpp"
#include "RecoveredMacD30Model.hpp"
#include "MacD30ConditionerCorpus.hpp"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error Cold Mac D30 seed qualification requires Apple ARM64.
#endif
namespace {
namespace mac=reloaded::dsp::amps::mac;
namespace data=reloaded::tests::macD30Corpus;
using Owner=mac::D30OwnerState;using State=data::State;
std::atomic<bool> observeHeap{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,seeds=0,preparedPaths=0,activeBlocks=0;
struct Observe {bool old=observeHeap.exchange(true);~Observe(){observeHeap=old;}};
std::uint32_t bits(float value){std::uint32_t word;std::memcpy(&word,&value,4);return word;}
std::uint64_t fpcr(){std::uint64_t value;asm volatile("mrs %0, fpcr":"=r"(value));return value;}
void fpcr(std::uint64_t value){asm volatile("msr fpcr, %0"::"r"(value):"memory");}
struct RestoreFp {std::uint64_t saved=fpcr();~RestoreFp(){fpcr(saved);}};
void expect(bool ok,const char* why){++checks;if(!ok){++failures;if(failures<16)std::fprintf(stderr,"FAIL %s\n",why);}}
template<class T>bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof(T))==0;}
template<class T>struct Guarded {
    std::array<std::uint8_t,64> before;T value{};std::array<std::uint8_t,64> after;
    Guarded(){before.fill(0xc7);after.fill(0x5d);}
    bool intact()const{for(auto b:before)if(b!=0xc7)return false;for(auto b:after)if(b!=0x5d)return false;return true;}
};
struct World {Guarded<Owner> owner;Guarded<State> neural;std::array<std::uint32_t,384> other{};};
mac::StarParameter64& node(Owner& s,unsigned index){
    if(index<5)return s.publicD30[index];index-=5;
    if(index<5)return s.mono[index];index-=5;
    if(index<4)return s.inner[index];return s.audio[index-4];
}
// Independent expected WRITE MASK over the OWN semantic layout, from the
// reviewed cold-store table. No production seed or source ABI/pointers used.
void put(Owner& owner,std::size_t offset,std::uint32_t word){
    std::memcpy(reinterpret_cast<unsigned char*>(&owner)+offset,&word,4);
}
void expectedSeed(Owner& owner){
    for(unsigned id=0;id<16;++id){
        const std::size_t base=id<5?offsetof(Owner,publicD30)+64*id:
            id<10?offsetof(Owner,mono)+64*(id-5):id<14?offsetof(Owner,inner)+64*(id-10):offsetof(Owner,audio)+64*(id-14);
        const auto target=(id==4||id==9||id>=14)?0u:0x3f000000u;
        put(owner,base+0,id==15?2u:0u);put(owner,base+0x28,target);
        reinterpret_cast<unsigned char*>(&owner)[base+0x2c]=1;
        put(owner,base+0x30,id==3?256u:0u);put(owner,base+0x34,0);
        put(owner,base+0x38,id>=14?0x80000000u:0u);put(owner,base+0x3c,target);
    }
    for(unsigned i=0;i<4;++i)put(owner,offsetof(Owner,nativeCurrent)+4*i,0x3f000000u);
    put(owner,offsetof(Owner,levels)+0,0x3e361887u);put(owner,offsetof(Owner,levels)+4,0);
    put(owner,offsetof(Owner,levels)+8,0x3f8f9e4du);
    put(owner,offsetof(Owner,outputTiming),0x473b8000u);put(owner,offsetof(Owner,outputTiming)+4,0x41a00000u);
    put(owner,offsetof(Owner,polarityTiming),0x473b8000u);put(owner,offsetof(Owner,polarityTiming)+4,0x42c80000u);
    for(unsigned i=0;i<3;++i){put(owner,offsetof(Owner,outputGain)+4*i,0);put(owner,offsetof(Owner,polarityGain)+4*i,0);}
}
World poisoned(unsigned seed){
    World w;std::uint32_t state=0x6c12a5d3u+seed*7919;
    auto fill=[&](void* address,std::size_t bytes){auto* p=static_cast<unsigned char*>(address);
        for(std::size_t i=0;i<bytes;++i){state=state*1664525u+1013904223u;p[i]=std::uint8_t(state>>24);}};
    fill(&w.owner.value,sizeof(w.owner.value));fill(&w.neural.value,sizeof(w.neural.value));fill(w.other.data(),sizeof(w.other));
    // Each overwritten field gets initialized nonfinite values; all opaque
    // bytes/padding remain the independent seeded byte pattern above.
    for(unsigned i=0;i<16;++i){auto& n=node(w.owner.value,i);
        const auto base=reinterpret_cast<const unsigned char*>(&n)-reinterpret_cast<const unsigned char*>(&w.owner.value);
        put(w.owner.value,base+0x28,0x7fc12345u);put(w.owner.value,base+0x38,0x7f800000u);put(w.owner.value,base+0x3c,0xff800000u);
    }
    return w;
}
void seedCases(std::uint64_t mode){
    for(unsigned id=0;id<32;++id){World actual=poisoned(id);const auto before=actual;auto expected=actual.owner.value;
        expectedSeed(expected);{Observe observe;mac::seedD30OwnerOperationalDefaults(actual.owner.value);++seeds;}
        expect(same(actual.owner.value,expected),"all1096 bytes equal independent expected cold mask, including preserved metadata/reserved/padding");
        expect(same(actual.neural,before.neural)&&same(actual.other,before.other),"seed does not clear neural/model-adjacent histories");
        bool dirty=true;for(unsigned i=0;i<16;++i){const auto& n=node(actual.owner.value,i);dirty&=n.dirty==1&&n.remaining==0;}
        expect(dirty,"all16 remain dirty1 even though current equals target");
        expect(bits(actual.owner.value.levels.compensationLinear)==0&&bits(actual.owner.value.outputGain.current)==0,
               "cold compensation/gain zero remain seeds without implicit preparation or snap");
        expect(actual.owner.intact()&&actual.neural.intact()&&fpcr()==mode,"cold seed canaries and FPCR");
    }
    World actual=poisoned(99);{Observe observe;mac::seedD30OwnerOperationalDefaults(actual.owner.value);++seeds;}
    auto& s=actual.owner.value;bool accepted;{Observe observe;accepted=mac::setPublicNativePhysicalTarget(s,3,.5f);}
    expect(accepted&&s.publicD30[3].remaining==256&&s.publicD30[3].dirty==1&&bits(s.publicD30[3].increment)==0,
           "dirty cold Master duplicate is still a real event that rearms256");
}
bool prepareExplicit(World& w,float rate){auto& s=w.owner.value;const auto& model=mac::macD30ModelData();
    return mac::applyD30NeuralPrepareEffect(s.nativeCurrent.data(),model,w.neural.value)
        &&mac::snapD30GainsFromExistingNodeTargets(s,rate)&&mac::forceOwnerPublic5(s)
        &&mac::forceOwnerMono5(s)&&mac::forceOwnerInner4(s,model,w.neural.value)
        &&mac::forceOwnerOutputPolarity2(s);
}
void pipeline(std::uint64_t mode){
    const auto& model=mac::macD30ModelData();const auto modelBefore=model;
    for(float rate:{44100.f,48000.f,96000.f,192000.f}){
        World actual=poisoned(100),expected=actual;
        actual.neural.value=data::makeInitialState(1);expected.neural=actual.neural;
        {Observe observe;mac::seedD30OwnerOperationalDefaults(actual.owner.value);++seeds;}
        expectedSeed(expected.owner.value);const auto scratch=actual.neural.value.recurrent.scratch;
        bool a,e;{Observe observe;a=prepareExplicit(actual,rate);e=prepareExplicit(expected,rate);}++preparedPaths;
        expect(a&&e&&same(actual,expected),"new cold seed joins explicit model/neural/presnap/force stages with identical entire state");
        expect(same(actual.neural.value.recurrent.scratch,scratch),"explicit subsequent prepare preserves warm scratch rather than treating seed as warm reset");
        expect(actual.owner.value.publicD30[3].steps==256&&actual.owner.value.publicD30[3].remaining==0
            &&actual.owner.value.publicD30[3].dirty==0,"public force settles Master without a second ramp");
        expect(actual.owner.value.levels.compensationLinear>0&&actual.owner.value.outputGain.current==1
            &&actual.owner.value.polarityGain.current==1,"only explicit downstream stages produce prepared compensation and unity gains");
        Guarded<std::array<float,32>> input,audio,reference;
        for(unsigned block=0;block<4;++block){
            for(unsigned i=0;i<32;++i)input.value[i]=float(int((i*17+block*3)%97)-48)*.0003f;
            const auto beforeInput=input;bool ok,ref;
            {Observe observe;auto& as=actual.owner.value;auto& es=expected.owner.value;
                ok=mac::processD30ActiveBlock32(input.value.data(),audio.value.data(),as.nativeCurrent,as.levels,model,
                    actual.neural.value,as.outputGain,as.polarityGain);
                ref=mac::processD30ActiveBlock32(input.value.data(),reference.value.data(),es.nativeCurrent,es.levels,model,
                    expected.neural.value,es.outputGain,es.polarityGain);
            }++activeBlocks;
            expect(ok&&ref&&same(audio.value,reference.value)&&same(actual,expected),"prepared seeded state matches independently byte-seeded state through qualified active leaf");
            bool finite=true;for(float value:audio.value)finite&=std::isfinite(value);
            expect(finite&&same(input,beforeInput)&&input.intact()&&audio.intact()&&reference.intact()&&fpcr()==mode,"active continuation finite audio/input/canaries/FPCR");
        }
    }
    expect(same(model,modelBefore),"entire new immutable model unaffected by cold seed/prepared compositions");
}
} // namespace
void* operator new(std::size_t n){if(observeHeap.load(std::memory_order_relaxed))++news;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(observeHeap.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){RestoreFp restore;
    for(const std::uint64_t mode:{std::uint64_t(0),std::uint64_t(0x01000000)}){
        fpcr(mode);expect(fpcr()==mode,"caller configures FPCR0/FZ1");seedCases(mode);pipeline(mode);
    }
    expect(news==0&&deletes==0,"zero ordinary C++ new/delete in observed seed/qualified prepared/active compositions");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"failures\":%llu,\"seed_entries\":%llu,\"poisoned_mask_cases\":64,\"prepared_paths\":%llu,\"active_blocks\":%llu,\"new\":%llu,\"delete\":%llu,\"fpcr_modes\":[0,16777216],\"qualification\":\"owned_cold_d30_numerical_seed_and_qualified_prepared_composition\",\"new_original_calls\":0}\n",
        failures?"false":"true",checks,failures,seeds,preparedPaths,activeBlocks,news.load(),deletes.load());return failures?1:0;
}
