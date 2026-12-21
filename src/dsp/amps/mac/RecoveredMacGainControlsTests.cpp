#include "RecoveredMacGainControls.hpp"
#include "RecoveredMacMonoGain.hpp"
#include "MacMonoGainOwnedA64.hpp"
#include "MacStarParameterOwnedA64.hpp"
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error The OWNED A64 comparisons require Apple ARM64 and normal libSystem math.
#endif

extern "C" int ownedMacGainLinearTarget(void*,float) noexcept;
extern "C" int ownedMacGainDecibels(void*,float) noexcept;
extern "C" int ownedMacGainPolarity(void*,float) noexcept;
extern "C" float ownedMacGainExp10(float) noexcept;

namespace {
namespace mac=reloaded::dsp::amps::mac;
using reloaded::dsp::GainState;
using reloaded::dsp::GainTiming;
using Update=mac::GainControlUpdate;
enum class Operation { linear,decibels,polarity };
std::atomic<bool> countHeap{false};
std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,callbacks=0,comparedWords=0;
unsigned long long mathCases=0,masterCases=0,audioBlocks=0,orderDifferences=0;
unsigned long long unchangedCases=0,updatedCases=0;
std::uint32_t bits(float v){std::uint32_t w;std::memcpy(&w,&v,4);return w;}
float fromBits(std::uint32_t w){float v;std::memcpy(&v,&w,4);return v;}
std::uint64_t fpcr(){std::uint64_t v;asm volatile("mrs %0, fpcr":"=r"(v));return v;}
void setFpcr(std::uint64_t v){asm volatile("msr fpcr, %0"::"r"(v):"memory");}
struct RestoreFp {std::uint64_t v=fpcr();~RestoreFp(){setFpcr(v);}};
void expect(bool ok,const char* message){
    ++checks;if(!ok){++failures;if(failures<12)std::fprintf(stderr,"FAIL %s\n",message);}
}
template<class T> struct Guarded {
    std::array<std::uint8_t,64> before;
    T value{};
    std::array<std::uint8_t,64> after;
    Guarded(){before.fill(0xc7);after.fill(0x5d);}
    bool intact()const{
        for(auto b:before)if(b!=0xc7)return false;
        for(auto b:after)if(b!=0x5d)return false;
        return true;
    }
};
struct alignas(16) Raw {
    std::array<std::uint8_t,64> before;
    std::array<std::uint8_t,168> value;
    std::array<std::uint8_t,64> after;
    Raw(){before.fill(0x61);after.fill(0x93);for(unsigned i=0;i<168;++i)value[i]=std::uint8_t(7+13*i);}
    bool intact()const{
        for(auto b:before)if(b!=0x61)return false;
        for(auto b:after)if(b!=0x93)return false;
        return true;
    }
};
static_assert(offsetof(Raw,value)==64&&offsetof(Raw,after)==64+168);
void put(Raw& raw,unsigned offset,float value){std::memcpy(raw.value.data()+offset,&value,4);}
float get(const Raw& raw,unsigned offset){float value;std::memcpy(&value,raw.value.data()+offset,4);return value;}
void putTuple(Raw& raw,unsigned offset,const GainTiming& t,const GainState& s){
    put(raw,offset,t.sampleRate);put(raw,offset+4,t.smoothingMilliseconds);
    put(raw,offset+8,s.current);put(raw,offset+12,s.target);put(raw,offset+16,s.remainingSamples);
}
bool tupleMatches(const Raw& raw,unsigned offset,const GainState& state){
    return bits(state.current)==bits(get(raw,offset+8))
        &&bits(state.target)==bits(get(raw,offset+12))
        &&bits(state.remainingSamples)==bits(get(raw,offset+16));
}
Update apply(GainState& state,const GainTiming& timing,float input,Operation op){
    if(op==Operation::linear)return mac::setMacGainLinearTarget(state,timing,input);
    if(op==Operation::decibels)return mac::setMacGainDecibels(state,timing,input);
    return mac::setMacGainPolarity(state,timing,input);
}
int ownApply(Raw& raw,float input,Operation op){
    if(op==Operation::linear)return ownedMacGainLinearTarget(raw.value.data(),input);
    if(op==Operation::decibels)return ownedMacGainDecibels(raw.value.data(),input);
    return ownedMacGainPolarity(raw.value.data(),input);
}
void compareCallback(const GainState& initial,const GainTiming& timing,float input,
                     Operation op,std::uint64_t expectedFpcr){
    Guarded<GainState> actual;actual.value=initial;
    Guarded<GainTiming> actualTiming;actualTiming.value=timing;
    Raw ref;
    putTuple(ref,0x80,GainTiming{12345.f,27.f},GainState{-.125f,.875f,736.f});
    putTuple(ref,0x94,GainTiming{96000.f,53.f},GainState{.375f,-1.f,128.f});
    const unsigned base=op==Operation::polarity?0x94:0x80;
    putTuple(ref,base,timing,initial);const auto oldRaw=ref.value;
    const int changed=ownApply(ref,input,op);
    const Update result=apply(actual.value,actualTiming.value,input,op);
    ++callbacks;comparedWords+=3;
    const bool match=result==(changed?Update::updated:Update::unchanged)
        &&tupleMatches(ref,base,actual.value);
    expect(match,"target callback matches independent OWNED A64 tuple");
    if(!match&&failures<12)std::fprintf(stderr,"op=%u input=%08x Fs=%08x ms=%08x target=%08x/%08x rem=%08x/%08x\n",
        unsigned(op),bits(input),bits(timing.sampleRate),bits(timing.smoothingMilliseconds),
        bits(actual.value.target),bits(get(ref,base+12)),bits(actual.value.remainingSamples),bits(get(ref,base+16)));
    if(changed)++updatedCases;else ++unchangedCases;
    bool untouched=true;
    for(unsigned i=0;i<168;++i)
        if(!(changed&&i>=base+12&&i<base+20)&&ref.value[i]!=oldRaw[i])untouched=false;
    expect(untouched,"OWN carrier only target/remaining written on changed path");
    expect(bits(initial.current)==bits(actual.value.current),"current preserved bitwise");
    expect(std::memcmp(&actualTiming.value,&timing,sizeof timing)==0,"timing preserved bitwise");
    if(!changed)expect(std::memcmp(&actual.value,&initial,sizeof initial)==0,"duplicate retains old target bits and countdown");
    expect(actual.intact()&&actualTiming.intact()&&ref.intact(),"semantic/raw red zones");
    expect(fpcr()==expectedFpcr,"callback preserves caller FPCR");
}

float peOrderRemaining(const GainTiming& timing){
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    // Informational SELF-AUTHORED baseline of the different PE arithmetic order.
    // No old PE source/fixture changes and no original execution are involved.
    const float a=timing.smoothingMilliseconds*timing.sampleRate;
    const float w=std::floor(a*.001f),r=std::fmod(w,32.f);
    return std::round((r<16.f?w:w+32.f)-r);
}
void timingAndBoundaries(std::uint64_t mode){
    constexpr float rates[]{22050.f,32000.f,44100.f,48000.f,88200.f,96000.f,192000.f};
    constexpr float ms[]{-100.f,-20.f,-1.f,-0.f,0.f,.001f,.01f,.33333334f,1.f,5.f,20.f,50.f,100.f,1000.f};
    for(float rate:rates)for(float duration:ms){
        const GainTiming t{rate,duration};
        for(Operation op:{Operation::linear,Operation::decibels,Operation::polarity}){
            compareCallback(GainState{.25f,.75f,352.f},t,op==Operation::decibels?-6.f:1.f,op,mode);
            compareCallback(GainState{-.0f,1.f,384.f},t,op==Operation::decibels?0.f:0.f,op,mode);
        }
    }
    // Exact floor/modulo half-block boundaries, including the asymmetric
    // negative finite source behavior. No symmetric rounding is invented.
    for(int block=-3;block<=64;++block)for(int phase:{0,1,15,16,17,31}){
        const float point=float(block*32+phase);
        for(float duration:{std::nextafter(point,-INFINITY),point,std::nextafter(point,INFINITY)})
            compareCallback(GainState{.125f,0.f,99.f},GainTiming{1000.f,duration},1.f,Operation::linear,mode);
    }
    // Timing selected from rate arithmetic, not measured audio. The two
    // product orders can cross the floor/16 threshold near these points.
    for(float rate:rates)for(unsigned block=0;block<256;++block){
        const float boundary=float(block*32+16)*1000.f/rate;
        for(float duration:{std::nextafter(boundary,-INFINITY),boundary,std::nextafter(boundary,INFINITY)}){
            const GainTiming timing{rate,duration};GainState state{.25f,0.f,99.f};
            compareCallback(state,timing,1.f,Operation::linear,mode);
            expect(mac::setMacGainLinearTarget(state,timing,1.f)==Update::updated,"finite timing boundary accepted");
            if(bits(state.remainingSamples)!=bits(peOrderRemaining(timing)))++orderDifferences;
        }
    }
    const float eps=fromBits(0x3727c5ac);
    for(float sign:{-1.f,1.f})for(float value:{std::nextafter(eps,0.f),eps,std::nextafter(eps,INFINITY)}){
        compareCallback(GainState{.25f,0.f,672.f},GainTiming{48000.f,20.f},sign*value,Operation::linear,mode);
        GainState state{.25f,0.f,672.f};const auto result=mac::setMacGainLinearTarget(state,GainTiming{},sign*value);
        expect(result==(value>eps?Update::updated:Update::unchanged),"strict epsilon boundary");
    }
    for(float value:{-1000.f,-1.5f,-.5f,std::nextafter(.5f,0.f),.5f,std::nextafter(.5f,INFINITY),1.5f,1000.f,-0.f,0.f}){
        compareCallback(GainState{.375f,0.f,211.f},GainTiming{48000.f,100.f},value,Operation::polarity,mode);
        GainState state{0.f,0.f,0.f};mac::setMacGainPolarity(state,GainTiming{48000.f,100.f},value);
        expect(state.target==(value>=.5f?-1.f:1.f),"polarity positive half boundary");
    }
    for(auto item:std::array<std::array<float,3>,7>{{
        {48000.f,20.f,960.f},{48000.f,100.f,4800.f},{48000.f,50.f,2400.f},
        {1000.f,16.f,32.f},{1000.f,15.f,0.f},{1000.f,-16.f,0.f},{1000.f,-48.f,-32.f}}}){
        GainState state{.25f,0.f,99.f};mac::setMacGainLinearTarget(state,{item[0],item[1]},1.f);
        expect(bits(state.remainingSamples)==bits(item[2]),"fixed source-arithmetic countdown vector");
    }
}

std::uint32_t randomState=0x7619ad35;
std::uint32_t next(){randomState=randomState*1664525u+1013904223u;return randomState;}
float randomUnit(){return float(next()>>8)/16777216.f;}
void randomCases(std::uint64_t mode){
    for(unsigned i=0;i<4096;++i){
        const GainTiming timing{22050.f+randomUnit()*169950.f,-50.f+randomUnit()*1050.f};
        const GainState state{-1.f+randomUnit()*2.f,-1.5f+randomUnit()*3.f,randomUnit()*8000.f};
        const Operation op=Operation(i%3);
        const float input=op==Operation::decibels?-120.f+randomUnit()*144.f:-2.f+randomUnit()*4.f;
        compareCallback(state,timing,input,op,mode);
    }
}

constexpr std::uint32_t masterX[]{0,0x3dcccccd,0x3e4ccccd,0x3e99999a,0x3ecccccd,0x3f000000,
    0x3f19999a,0x3f333333,0x3f4ccccd,0x3f666666,0x3f800000};
constexpr std::uint32_t masterY[]{0xc2895c29,0xc1e8e148,0xc15051ec,0xc0e4cccd,0xc08d1eb8,0xc04a3d71,
    0xc01ccccd,0xbfa51eb8,0xbf0a3d71,0xbd23d70a,0};
void mathCompositions(std::uint64_t mode){
    // Same explicit normal system math dependency in both arms. This proves
    // the surrounding instruction composition, not libSystem internals.
    for(unsigned i=0;i<=2048;++i){
        const float db=-160.f+float(i)*.09375f;
        Guarded<float> actual;actual.value=-17.f;
        const float reference=ownedMacGainExp10(db);
        const bool ok=mac::macLinearGainFromDecibels(db,actual.value);
        ++mathCases;++comparedWords;
        expect(ok&&bits(actual.value)==bits(reference),"dB multiply + real System exp10f composition");
        expect(actual.intact()&&fpcr()==mode,"linear math guard/FPCR");
    }
    std::array<float,22> points{};
    for(unsigned i=0;i<11;++i){points[2*i]=fromBits(masterX[i]);points[2*i+1]=fromBits(masterY[i]);}
    const auto checkMaster=[&](float current){
        Guarded<mac::StarMasterLinear> actual;actual.value={-17.f,-19.f,-23.f};
        const float db=ownedStarReference::master(current,points.data());
        const float gain=ownedMacGainExp10(db);
        const bool ok=mac::macStarMasterLinearFromCurrent(current,actual.value);
        ++masterCases;comparedWords+=3;
        expect(ok&&bits(actual.value.nativeCurrent)==bits(current)
            &&bits(actual.value.compensationDecibels)==bits(db)&&bits(actual.value.linearGain)==bits(gain),
            "Master current/curve/linear matches OWNED A64 + normal exp10f");
        expect(actual.intact()&&fpcr()==mode,"Master output guard/FPCR");
    };
    for(float current:{-.01f,-0.f,0.f,.3f,.5f,1.f,1.01f})checkMaster(current);
    for(auto word:masterX){const float x=fromBits(word);checkMaster(std::nextafter(x,-INFINITY));checkMaster(x);checkMaster(std::nextafter(x,INFINITY));}
    for(unsigned i=0;i<2048;++i)checkMaster(-.01f+randomUnit()*1.02f);
}

void guards(){
    const float bad[]{fromBits(0x7fc14321),fromBits(0x7f800001),INFINITY,-INFINITY};
    for(float value:bad){
        for(Operation op:{Operation::linear,Operation::decibels,Operation::polarity}){
            Guarded<GainState> actual;actual.value={.25f,.5f,32.f};const GainState before=actual.value;
            expect(apply(actual.value,GainTiming{},value,op)==Update::rejected
                   &&std::memcmp(&actual.value,&before,sizeof before)==0,"nonfinite input rejected before mutation");
            actual.value.target=value;const auto beforeTarget=actual.value;
            expect(apply(actual.value,GainTiming{},.75f,op)==Update::rejected
                   &&std::memcmp(&actual.value,&beforeTarget,sizeof beforeTarget)==0,"nonfinite old target rejected");
            expect(actual.intact(),"invalid semantic canaries");
        }
        float output=-17.f;
        expect(!mac::macLinearGainFromDecibels(value,output)&&bits(output)==bits(-17.f),"invalid dB leaves scalar output");
        mac::StarMasterLinear master{-17.f,-19.f,-23.f};const auto beforeMaster=master;
        expect(!mac::macStarMasterLinearFromCurrent(value,master)
            &&std::memcmp(&master,&beforeMaster,sizeof master)==0,"invalid Master leaves whole output");
        for(bool invalidRate:{false,true}){
            const GainTiming t{invalidRate?value:48000.f,invalidRate?20.f:value};
            GainState state{.25f,.5f,736.f};const auto before=state;
            expect(mac::setMacGainLinearTarget(state,t,.75f)==Update::rejected
                &&std::memcmp(&state,&before,sizeof state)==0,"nonfinite changed-path timing rejected");
            expect(mac::setMacGainLinearTarget(state,t,.5f)==Update::unchanged
                &&std::memcmp(&state,&before,sizeof state)==0,"duplicate does not inspect unused timing");
        }
    }
    GainState state{.25f,0.f,736.f};const auto before=state;
    expect(mac::setMacGainLinearTarget(state,{std::numeric_limits<float>::max(),std::numeric_limits<float>::max()},1.f)==Update::rejected
        &&std::memcmp(&state,&before,sizeof state)==0,"timing product overflow rejected atomically");
    state={.25f,std::numeric_limits<float>::max(),736.f};const auto hugeBefore=state;
    expect(mac::setMacGainLinearTarget(state,GainTiming{},-std::numeric_limits<float>::max())==Update::rejected
        &&std::memcmp(&state,&hugeBefore,sizeof state)==0,"finite target subtraction overflow outside domain");
    float output=-17.f;
    expect(!mac::macLinearGainFromDecibels(2000.f,output)&&bits(output)==bits(-17.f),"exp10f overflow rejected without replacement");
    mac::StarMasterLinear master{-17.f,-19.f,-23.f};const auto masterBefore=master;
    expect(!mac::macStarMasterLinearFromCurrent(-std::numeric_limits<float>::max(),master)
        &&std::memcmp(&master,&masterBefore,sizeof master)==0,"Master extreme negative overflow rejected");
}

void composedSequences(std::uint64_t mode){
    const GainTiming outputTiming{48000.f,20.f},polarityTiming{48000.f,100.f};
    for(unsigned scenario=0;scenario<4;++scenario){
        GainState output{scenario&1?1.f:0.f,1.f,0.f},polarity{scenario&2?-1.f:1.f,1.f,0.f};
        Raw ref;putTuple(ref,0x80,outputTiming,output);putTuple(ref,0x94,polarityTiming,polarity);
        for(unsigned block=0;block<256;++block){
            if(block==0||block==1||block==11||block==16||block==31||block==32||block==120){
                const float db=block<11?-12.f:block<31?6.f:block<120?-60.f:0.f;
                const auto actual=mac::setMacGainDecibels(output,outputTiming,db);
                const auto changed=ownedMacGainDecibels(ref.value.data(),db);
                expect(actual==(changed?Update::updated:Update::unchanged),"sequence output callback result");
            }
            if(block==7||block==8||block==16||block==80||block==81){
                const float value=block<16?1.f:block<80?0.f:.5f;
                const auto actual=mac::setMacGainPolarity(polarity,polarityTiming,value);
                const auto changed=ownedMacGainPolarity(ref.value.data(),value);
                expect(actual==(changed?Update::updated:Update::unchanged),"sequence polarity callback result");
            }
            Guarded<std::array<float,32>> actualAudio,ownAudio;
            for(unsigned i=0;i<32;++i)actualAudio.value[i]=ownAudio.value[i]=float(int((block*37+i*13)%97)-48)/128.f;
            float refOutput[]{get(ref,0x88),get(ref,0x8c),get(ref,0x90)};
            float refPolarity[]{get(ref,0x9c),get(ref,0xa0),get(ref,0xa4)};
            mac::processMonoGainBlock32(actualAudio.value.data(),output);
            mac::processMonoGainBlock32(actualAudio.value.data(),polarity);
            ownedMacMonoGain::process(ownAudio.value.data(),refOutput);
            ownedMacMonoGain::process(ownAudio.value.data(),refPolarity);
            for(unsigned i=0;i<3;++i){put(ref,0x88+4*i,refOutput[i]);put(ref,0x9c+4*i,refPolarity[i]);}
            ++audioBlocks;comparedWords+=38;
            expect(std::memcmp(actualAudio.value.data(),ownAudio.value.data(),128)==0,"two scheduled Gain32 audio blocks match OWNED A64");
            expect(tupleMatches(ref,0x80,output)&&tupleMatches(ref,0x94,polarity),"all six gain state words after processing");
            expect(actualAudio.intact()&&ownAudio.intact()&&ref.intact(),"sequence audio/state red zones");
            expect(fpcr()==mode,"sequence caller FPCR preserved");
        }
    }
}
} // namespace

void* operator new(std::size_t size){
    if(countHeap.load(std::memory_order_relaxed))++news;
    if(void* p=std::malloc(size?size:1))return p;throw std::bad_alloc();
}
void* operator new[](std::size_t size){return ::operator new(size);}
void operator delete(void* p)noexcept{if(p&&countHeap.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}

int main(){
    RestoreFp restore;
    // Resolve ordinary math calls before measuring the steady-state own path.
    volatile float warm=ownedMacGainExp10(-.3f)+std::fmod(960.f,32.f);(void)warm;
    countHeap=true;
    for(std::uint64_t mode:{std::uint64_t(0),std::uint64_t(0x01000000)}){
        setFpcr(mode);
        timingAndBoundaries(mode);randomCases(mode);mathCompositions(mode);guards();composedSequences(mode);
    }
    countHeap=false;
    expect(news==0&&deletes==0,"steady-state tested C++ new/delete counts zero");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"failures\":%llu,\"callback_cases\":%llu,\"unchanged\":%llu,\"updated\":%llu,\"math_cases\":%llu,\"master_cases\":%llu,\"audio_blocks\":%llu,\"compared_words\":%llu,\"different_PE_order_countdowns\":%llu,\"cpp_new\":%llu,\"cpp_delete\":%llu,\"fpcr_modes\":[0,16777216],\"original_calls\":0,\"copied_calls\":0,\"qualification\":\"SOURCE_STATIC_AND_OWNED_A64_ONLY\"}\n",
        failures?"false":"true",checks,failures,callbacks,unchangedCases,updatedCases,mathCases,masterCases,audioBlocks,comparedWords,orderDifferences,news.load(),deletes.load());
    return failures?1:0;
}
