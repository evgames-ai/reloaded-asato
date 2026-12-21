#include "RecoveredMacMonoGain.hpp"
#include "MacMonoGainOwnedA64.hpp"
#include "MacMonoGainTestCases.hpp"
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error These OWNED A64 comparisons require Apple ARM64.
#endif
namespace {
using reloaded::dsp::GainState;
namespace mac=reloaded::dsp::amps::mac;
std::atomic<bool> counting{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,blocks=0,failures=0;
std::uint32_t bits(float x){std::uint32_t w;std::memcpy(&w,&x,4);return w;}
std::uint64_t fpcr(){std::uint64_t value;asm volatile("mrs %0, fpcr":"=r"(value));return value;}
void setFpcr(std::uint64_t value){asm volatile("msr fpcr, %0"::"r"(value):"memory");}
struct RestoreFp{std::uint64_t value=fpcr();~RestoreFp(){setFpcr(value);}};
void expect(bool ok,const char* message){++checks;if(!ok){++failures;if(failures<12)std::fprintf(stderr,"FAIL %s\n",message);}}
struct StateBuffer {
    alignas(16) std::array<std::uint8_t,64+4+12+64> bytes;
    GainState* state;
    explicit StateBuffer(unsigned offset):state(nullptr){
        bytes.fill(0xa7);state=new(bytes.data()+64+offset*4)GainState{};
    }
    bool intact()const{
        const auto start=reinterpret_cast<const std::uint8_t*>(state)-bytes.data();
        for(std::size_t i=0;i<bytes.size();++i)if((i<std::size_t(start)||i>=std::size_t(start)+12)&&bytes[i]!=0xa7)return false;
        return true;
    }
};
struct AudioBuffer {
    alignas(16) std::array<std::uint8_t,64+12+128+64> bytes;
    float* samples;
    explicit AudioBuffer(unsigned offset):samples(nullptr){
        bytes.fill(0x5b);samples=reinterpret_cast<float*>(bytes.data()+64+offset*4);
        for(unsigned i=0;i<32;++i)new(samples+i)float(0.f);
    }
    bool intact()const{
        const auto start=reinterpret_cast<const std::uint8_t*>(samples)-bytes.data();
        for(std::size_t i=0;i<bytes.size();++i)if((i<std::size_t(start)||i>=std::size_t(start)+128)&&bytes[i]!=0x5b)return false;
        return true;
    }
};
void compare(StateBuffer& actual,StateBuffer& reference,AudioBuffer& a,AudioBuffer& b,std::uint64_t mode){
    const auto target=bits(actual.state->target);
    mac::processMonoGainBlock32(a.samples,*actual.state);
    ownedMacMonoGain::process(b.samples,&reference.state->current);++blocks;
    const bool sameState=std::memcmp(actual.state,reference.state,12)==0;
    const bool sameAudio=std::memcmp(a.samples,b.samples,128)==0;
    expect(sameState&&sameAudio,"owned A64 state/audio bit parity");
    if((!sameState||!sameAudio)&&failures<12)std::fprintf(stderr,"state current=%08x/%08x remaining=%08x/%08x target=%08x\n",bits(actual.state->current),bits(reference.state->current),bits(actual.state->remainingSamples),bits(reference.state->remainingSamples),target);
    expect(bits(actual.state->target)==target,"leaf preserves target exactly");
    expect(actual.intact()&&reference.intact()&&a.intact()&&b.intact(),"state/audio redzones including unaligned16 buffers");
    expect(fpcr()==mode,"leaf preserves caller FPCR");
    for(unsigned i=0;i<32;++i)expect(std::isfinite(a.samples[i]),"finite branch-domain output");
}
void fixed(std::uint64_t mode){
    const auto cases=ownedMacMonoGain::fixedCases();
    expect(cases.size()==64,"fixed corpus64 seeds");
    for(unsigned id=0;id<cases.size();++id){
        const auto& seed=cases[id];
        StateBuffer actual(seed.stateOffsetFloats),reference(seed.stateOffsetFloats);
        *actual.state=*reference.state={seed.current,seed.target,seed.remaining};
        AudioBuffer a(seed.audioOffsetFloats),b(seed.audioOffsetFloats);
        for(unsigned block=0;block<4;++block){
            ownedMacMonoGain::beforeBlock(id,block,*actual.state);
            ownedMacMonoGain::beforeBlock(id,block,*reference.state);
            const auto input=ownedMacMonoGain::input(id,block);
            std::memcpy(a.samples,input.data(),128);std::memcpy(b.samples,input.data(),128);
            compare(actual,reference,a,b,mode);
        }
    }
}
void endpointVectors(std::uint64_t mode){
    StateBuffer actual(1),reference(1);AudioBuffer a(3),b(3);
    *actual.state=*reference.state={0,1,32};
    for(unsigned i=0;i<32;++i)a.samples[i]=b.samples[i]=1.f;
    compare(actual,reference,a,b,mode);
    for(unsigned i=0;i<32;++i)expect(bits(a.samples[i])==bits(float(i)/32.f),"exact0to1 remaining32 vector");
    expect(actual.state->current==1.f&&bits(actual.state->remainingSamples)==0,"ramp32 analytic endpoint and complete countdown");
    *actual.state=*reference.state={0,1,1};
    for(unsigned i=0;i<32;++i)a.samples[i]=b.samples[i]=1.f;
    compare(actual,reference,a,b,mode);
    for(unsigned i=0;i<32;++i)expect(bits(a.samples[i])==bits(float(i)),"remaining1 synthetic branch extrapolates without clamp");
    expect(actual.state->current==32.f&&bits(actual.state->remainingSamples)==0,"remaining1 endpoint32");
    for(std::uint32_t threshold:{0x3727c5abu,0x3727c5acu,0x3727c5adu}){
        *actual.state=*reference.state={0,ownedMacMonoGain::value(threshold),64};
        for(unsigned i=0;i<32;++i)a.samples[i]=b.samples[i]=1.f;
        compare(actual,reference,a,b,mode);
        expect(bits(a.samples[0])==(threshold<=0x3727c5ac?threshold:0u),"epsilon endpoint selects source snap/ramp branch");
    }
}
void randomFinite(std::uint64_t mode){
    std::uint32_t random=0x7b315ca9u;
    auto next=[&](){return random=1664525u*random+1013904223u;};
    constexpr float remains[]{-64,-.5f,0,.5f,1,15.75f,31,32,32.5f,33,64,960,2400,4800};
    for(unsigned id=0;id<8192&&failures==0;++id){
        StateBuffer actual(id%2),reference(id%2);AudioBuffer a(id%4),b(id%4);
        auto signedUnit=[&](){return (float(next()>>8)*0x1p-24f-.5f)*4.f;};
        const GainState initial{signedUnit(),signedUnit(),remains[next()%14]};
        *actual.state=*reference.state=initial;
        for(unsigned i=0;i<32;++i)a.samples[i]=b.samples[i]=signedUnit()*.125f;
        compare(actual,reference,a,b,mode);
    }
}
}
void* operator new(std::size_t n){if(counting.load(std::memory_order_relaxed))++news;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(counting.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){
    static_assert(sizeof(GainState)==12&&offsetof(GainState,target)==4&&offsetof(GainState,remainingSamples)==8);
    RestoreFp restore;news=0;deletes=0;counting=true;
    for(const std::uint64_t mode:{std::uint64_t(0),std::uint64_t(0x1000000)}){
        setFpcr(mode);expect(fpcr()==mode,"set own caller FPCR0/FZ1");
        fixed(mode);endpointVectors(mode);randomFinite(mode);
    }
    counting=false;expect(news==0&&deletes==0,"zero new/delete after test setup");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"blocks\":%llu,\"failures\":%llu,\"new\":%llu,\"delete\":%llu,\"fpcr_modes\":[0,16777216],\"qualification\":\"source_static_and_owned_a64_candidate\",\"original_executed\":false}\n",failures?"false":"true",checks,blocks,failures,news.load(),deletes.load());
    return failures?1:0;
}
