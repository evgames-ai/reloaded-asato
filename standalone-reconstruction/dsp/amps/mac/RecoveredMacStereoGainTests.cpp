#include "RecoveredMacStereoGain.hpp"
#include "MacMonoGainOwnedA64.hpp"
#include "MacMonoGainTestCases.hpp"
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error OWN Stereo Gain comparisons require Apple ARM64.
#endif
namespace {
using reloaded::dsp::GainState;
namespace mac=reloaded::dsp::amps::mac;
using Audio=std::array<float,32>;
std::atomic<bool> countHeap{false};
std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,blocks=0;
std::uint32_t bits(float value){std::uint32_t result;std::memcpy(&result,&value,4);return result;}
std::uint64_t fpcr(){std::uint64_t value;asm volatile("mrs %0,fpcr":"=r"(value));return value;}
void fpcr(std::uint64_t value){asm volatile("msr fpcr,%0"::"r"(value):"memory");}
struct RestoreFp {std::uint64_t saved=fpcr();~RestoreFp(){fpcr(saved);}};
void expect(bool okay,const char* message){++checks;if(!okay){++failures;if(failures<12)std::fprintf(stderr,"FAIL %s\n",message);}}
template<class T>struct Guard {
    alignas(16) std::array<unsigned char,64+12+sizeof(T)+64> bytes;
    T* value=nullptr;
    explicit Guard(unsigned offset){bytes.fill(0xa7);value=::new(static_cast<void*>(bytes.data()+64+offset*4))T{};}
    bool intact()const {
        const auto start=reinterpret_cast<const unsigned char*>(value)-bytes.data();
        for(std::size_t i=0;i<bytes.size();++i)
            if((i<std::size_t(start)||i>=std::size_t(start)+sizeof(T))&&bytes[i]!=0xa7)return false;
        return true;
    }
};
void compare(Guard<GainState>& state,Guard<Audio>& left,Guard<Audio>& right,
             std::uint64_t mode){
    Guard<GainState> expectedL(1),expectedR(0);
    *expectedL.value=*expectedR.value=*state.value;
    Guard<Audio> audioL(3),audioR(1);*audioL.value=*left.value;*audioR.value=*right.value;
    const auto target=bits(state.value->target);
    countHeap=true;
    ownedMacMonoGain::process(audioL.value->data(),&expectedL.value->current);
    ownedMacMonoGain::process(audioR.value->data(),&expectedR.value->current);
    mac::processStereoGainBlock32(left.value->data(),right.value->data(),*state.value);
    countHeap=false;++blocks;
    expect(std::memcmp(state.value,expectedL.value,sizeof(GainState))==0
        &&std::memcmp(state.value,expectedR.value,sizeof(GainState))==0,
        "one common endpoint equals two independently initialized OWN A64 Mono states");
    expect(std::memcmp(left.value,audioL.value,sizeof(Audio))==0
        &&std::memcmp(right.value,audioR.value,sizeof(Audio))==0,
        "both different input channels match OWN A64 bitwise");
    expect(bits(state.value->target)==target,"target bits preserved");
    expect(state.intact()&&left.intact()&&right.intact()&&expectedL.intact()
        &&expectedR.intact()&&audioL.intact()&&audioR.intact(),"all audio/state canaries preserved");
    expect(fpcr()==mode,"caller FPCR unchanged");
    for(unsigned i=0;i<32;++i)expect(std::isfinite((*left.value)[i])&&std::isfinite((*right.value)[i]),"finite admitted output");
}
void fixed(std::uint64_t mode){
    const auto cases=ownedMacMonoGain::fixedCases();
    for(unsigned id=0;id<cases.size();++id){const auto& seed=cases[id];
        Guard<GainState> s(seed.stateOffsetFloats);
        *s.value={seed.current,seed.target,seed.remaining};
        Guard<Audio> left(seed.audioOffsetFloats),right((seed.audioOffsetFloats+1)%4);
        for(unsigned block=0;block<4;++block){
            ownedMacMonoGain::beforeBlock(id,block,*s.value);
            *left.value=ownedMacMonoGain::input(id,block);
            *right.value=ownedMacMonoGain::input(id+17,block+2);
            compare(s,left,right,mode);
        }
    }
}
void randomFinite(std::uint64_t mode){
    std::uint32_t random=0x7263d14bu;
    auto next=[&](){return random=1664525u*random+1013904223u;};
    auto signedUnit=[&](){return (float(next()>>8)*0x1p-24f-.5f)*4.f;};
    constexpr float remains[]{-64,-.5f,0,.5f,1,15.75f,31,32,32.5f,33,64,960,2400,4800};
    for(unsigned id=0;id<8192&&failures==0;++id){
        Guard<GainState> s(id%2);Guard<Audio> left(id%4),right((id+3)%4);
        *s.value={signedUnit(),signedUnit(),remains[next()%14]};
        for(unsigned i=0;i<32;++i){(*left.value)[i]=signedUnit()*.125f;(*right.value)[i]=signedUnit()*.25f;}
        compare(s,left,right,mode);
    }
}
void witnesses(std::uint64_t mode){
    Guard<GainState> s(1);Guard<Audio> left(1),right(3);
    *s.value={0,1,32};left.value->fill(1);right.value->fill(2);
    compare(s,left,right,mode);
    for(unsigned i=0;i<32;++i)
        expect(bits((*left.value)[i])==bits(float(i)/32.f)
            &&bits((*right.value)[i])==bits(float(i)/16.f),"analytic common ramp32 vector");
    expect(s.value->current==1&&bits(s.value->remainingSamples)==0,"analytic endpoint advances once");
    *s.value={0,1,960};left.value->fill(1);right.value->fill(1);
    GainState wrong=*s.value;Audio wrongL=*left.value,wrongR=*right.value;
    ownedMacMonoGain::process(wrongL.data(),&wrong.current);
    ownedMacMonoGain::process(wrongR.data(),&wrong.current);
    compare(s,left,right,mode);
    expect(std::memcmp(left.value,right.value,sizeof(Audio))==0,"equal inputs get the same common coefficients");
    expect(bits(wrong.current)!=bits(s.value->current)
        &&std::memcmp(right.value,wrongR.data(),sizeof(Audio))!=0,
        "wrong shared-state sequential Mono calls demonstrably advance twice");
    for(std::uint32_t current:{0x3f800001u,0x80000000u,1u,0x007fffffu}){
        *s.value={ownedMacMonoGain::value(current),ownedMacMonoGain::value(current),0};
        left.value->fill(1);right.value->fill(-.25f);compare(s,left,right,mode);
    }
}
} // namespace
void* operator new(std::size_t n){if(countHeap.load(std::memory_order_relaxed))++news;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(countHeap.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){
    static_assert(sizeof(GainState)==12&&offsetof(GainState,target)==4&&offsetof(GainState,remainingSamples)==8);
    RestoreFp restore;
    for(const std::uint64_t mode:{std::uint64_t(0),std::uint64_t(0x01000000)}){
        fpcr(mode);expect(fpcr()==mode,"own fixture installs FPCR0/FZ1");
        fixed(mode);randomFinite(mode);witnesses(mode);
    }
    expect(news==0&&deletes==0,"zero new/delete across counted DSP and OWN comparisons");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"blocks\":%llu,\"failures\":%llu,\"new\":%llu,\"delete\":%llu,\"fpcr_modes\":[0,16777216],\"qualification\":\"Stereo_source_static_and_independent_OWN_A64_Mono_comparison\",\"original_Stereo_executed\":false,\"runtime_selected\":false}\n",
        failures?"false":"true",checks,blocks,failures,news.load(),deletes.load());
    return failures?1:0;
}
