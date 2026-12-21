#include "RecoveredMacModChorusAudio.hpp"
#include "MacChorusAudioVectors.hpp"
#include "MacChorusIntensityVectors.hpp"
#include "mod/RecoveredModClock.hpp"
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>

namespace mc=reloaded::dsp::mod::mac;
namespace mg=mac_chorus_audio_golden;
namespace ig=mac_chorus_intensity_golden;
using Ramp=reloaded::dsp::mod::ModBlockRamp;
using Gain=reloaded::dsp::mod::ModPairGain;
using Buffer=std::array<float,32>;
static unsigned checks=0,failures=0,allocations=0,deallocations=0;
static bool track=false;
void* operator new(std::size_t n){if(track)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(track&&p)++deallocations;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
static void check(bool ok,const char* why){++checks;if(!ok){++failures;std::fprintf(stderr,"FAIL %s\n",why);}}
template<class To,class From>static To bits(From x){static_assert(sizeof(To)==sizeof(From));To y;std::memcpy(&y,&x,sizeof(y));return y;}
template<class T>static T copy(const T& x){T y;std::memcpy(&y,&x,sizeof(y));return y;}
template<class T>static bool same(const T& x,const T& y){return std::memcmp(&x,&y,sizeof(T))==0;}
template<std::size_t N>static void assign(std::array<float,N>& out,const std::array<std::uint32_t,N>& in){for(std::size_t i=0;i<N;++i)out[i]=bits<float>(in[i]);}
template<std::size_t N>static bool exact(const std::array<float,N>& out,const std::array<std::uint32_t,N>& in){for(std::size_t i=0;i<N;++i)if(bits<std::uint32_t>(out[i])!=in[i])return false;return true;}
static void assign(Ramp& s,const mg::RampState& v){s.current=bits<float>(v.current);s.target=bits<float>(v.target);s.factor=bits<float>(v.factor);s.epsilon=bits<float>(v.epsilon);s.active=v.active;}
static void assign(mc::MacChorusFilterState& s,const mg::FilterState& v){
    s.postScale=bits<float>(v.postScale);s.b0=bits<float>(v.b0);s.b1=bits<float>(v.b1);s.b2=bits<float>(v.b2);
    s.a1=bits<float>(v.a1);s.a2=bits<float>(v.a2);assign(s.history,v.history);
}
static void assign(mc::MacChorusDelayState& s,const mg::DelayState& v){
    assign(s.coefficients,v.coefficients);s.feedback=bits<float>(v.feedback);assign(s.history,v.history);
    s.capacities=v.capacities;s.cursors=v.cursors;
    for(unsigned i=0;i<16;++i)s.ring[i]=bits<float>(v.ring[i]);
}
static void assign(Gain& s,const mg::Gain& v){
    s.current=bits<float>(v.current);s.increment=bits<float>(v.increment);s.target=bits<float>(v.target);
    s.positiveStep=bits<float>(v.positiveStep);s.negativeStep=bits<float>(v.negativeStep);
    s.factor=bits<float>(v.factor);s.previous=bits<float>(v.previous);
}
static void primitiveVectors(){
    for(const auto& row:mg::ramps){
        Ramp s;std::memset(&s,0xa5,sizeof(s));assign(s,row.before);
        s.configuration=s.coefficient=bits<float>(0x7fc12345u);
        auto expected=copy(s);assign(expected,row.after);Buffer out{};
        check(mc::renderMacModChorusRamp32(out.data(),s),"independent ramp admitted");
        check(exact(out,row.output)&&same(s,expected),"all32 ramp words and retained endpoint/flags/opaque fields exact");
    }
    for(const auto& row:mg::filters){
        mc::MacChorusFilterState s;std::memset(&s,0xa5,sizeof(s));assign(s,row.before);
        auto expected=copy(s);assign(expected,row.after);Buffer out{};assign(out,row.input);
        check(mc::processMacModChorusFilter32(out.data(),s),"independent filter admitted");
        check(exact(out,row.output)&&same(s,expected),"all32 fused filter outputs and unscaled histories exact");
    }
    for(const auto& row:mg::delays){
        mc::MacChorusDelayState s;std::memset(&s,0xa5,sizeof(s));assign(s,row.before);
        auto expected=copy(s);assign(expected,row.after);Buffer out{},control{};assign(out,row.input);assign(control,row.control);
        check(mc::processMacModChorusDelay32(out.data(),control.data(),s),"independent signed-control delay admitted");
        check(exact(out,row.output)&&exact(control,row.afterControl)&&same(s,expected),
              "delay audio/control/ring/history/all4 cursors exact; unused tail and payloads preserved");
    }
    for(const auto& row:mg::mixes){
        Gain wet,dry;std::memset(&wet,0xa5,sizeof(wet));std::memset(&dry,0x5a,sizeof(dry));
        assign(wet,row.wetBefore);assign(dry,row.dryBefore);
        auto expectedWet=copy(wet),expectedDry=copy(dry);assign(expectedWet,row.wetAfter);assign(expectedDry,row.dryAfter);
        Buffer out{},dryInput{};assign(out,row.wetInput);assign(dryInput,row.dryInput);const auto original=copy(dryInput);
        check(mc::mixMacModChorus32(out.data(),dryInput.data(),wet,dry),"independent pair-gain mix admitted");
        check(exact(out,row.output)&&same(wet,expectedWet)&&same(dry,expectedDry)&&same(dryInput,original),
              "all32 fused mix words and retained gains exact; dry input untouched");
    }
}
static void assign(Ramp& s,const ig::Ramp& v){s.current=bits<float>(v.current);s.target=bits<float>(v.target);s.active=v.active;}
static void assign(mc::MacChorusIntensityState& s,const ig::State& v){
    s.delaySampleRate=bits<float>(v.fs);s.baseDelayMilliseconds=bits<float>(v.baseMs);s.depthDelayMilliseconds=bits<float>(v.depthMs);
    s.negativeDelay=v.negative;s.centeredDelay=v.centered;assign(s.baseRamp,v.base);assign(s.depthRamp,v.depth);assign(s.thirdRamp,v.third);
}
static void intensityVectors(){
    for(const auto& row:ig::cases){
        mc::MacChorusIntensityState s;std::memset(&s,0xa5,sizeof(s));assign(s,row.before);
        auto expected=copy(s);assign(expected,row.after);
        check(mc::updateMacModChorusIntensity(s,row.algorithm,bits<float>(row.input)),"independent intensity update admitted");
        check(same(s,expected),"both multiply orders, dirty targets, current/signedzero and opaque fields exact");
    }
}
static void prepared(mc::MacModChorusAudioState& s,mc::MacModClockState& c,mc::MacModClockTimeline& t,bool history){
    // An OWN test fixture, not recovered cold/default state.
    std::memset(&s,0,sizeof(s));std::memset(&c,0xa5,sizeof(c));std::memset(&t,0x5a,sizeof(t));
    mc::seedMacModClockColdNumericalState(c,t);c.phase=.25f;c.freeHertz=1.f;
    s.intensity.delaySampleRate=48000;s.intensity.baseRamp={1,2,.03125f,100,100,0,1};
    s.intensity.depthRamp={3,4,.03125f,20,20,0,1};s.intensity.thirdRamp={5,6,.03125f,0,0,0,0};
    s.inputLowpass=s.outputLowpass=s.highShelf=s.highpass={1,1,0,0,0,0,{0,0}};
    s.delay.coefficients={1,0,0,1,0,0};s.delay.feedback=.125f;
    s.delay.capacities={16,0,7,8};s.delay.cursors={3,0xffffffffu,29,7};
    if(history)for(unsigned i=0;i<16;++i)s.delay.ring[i]=float(i+1)/32.f;
    s.wet.current=s.wet.target=1;s.dry.current=s.dry.target=.25f;
    s.wet.positiveStep=s.dry.positiveStep=.125f;s.wet.negativeStep=s.dry.negativeStep=-.125f;
    s.shapeScale=1.f;float offset=bits<float>(0x3f05a1cbu);s.saturationBaseline=std::tanh(offset);
}
static mc::MacModChorusShape triangle(){return {2,2,.5f,1,1,0};}
static void endToEnd(){
    mc::MacModChorusAudioState s;mc::MacModClockState c;mc::MacModClockTimeline t;prepared(s,c,t,false);
    const auto form=triangle();Buffer out{};bool ok=true,zero=true;
    for(unsigned block=0;block<64;++block){
        ok=mc::processMacModChorusPreparedBlock32(out.data(),s,c,t,nullptr,.5f,0,.5f,form)&&ok;
        for(float value:out)zero=zero&&bits<std::uint32_t>(value)==0;
    }
    check(ok&&zero,"full context/LFO/ramp/tanh/filter/delay/mix graph preserves exact silent PCM across64 blocks");
    check(t.offsetFrames==2048&&c.freeHertz==3.88f,"full audio bridge advances shared timeline exactly once per block");
    check(bits<std::uint32_t>(s.intensity.baseRamp.target)==0x43840001u
          &&bits<std::uint32_t>(s.intensity.depthRamp.target)==0x42840001u,
          "C Fs-before-ms final target order is audible-graph input, not PE target arithmetic");
    mc::MacModChorusAudioState fast;mc::MacModClockState fastClock;mc::MacModClockTimeline fastTime;
    prepared(s,c,t,true);std::memcpy(&fast,&s,sizeof(s));std::memcpy(&fastClock,&c,sizeof(c));std::memcpy(&fastTime,&t,sizeof(t));
    Buffer slowPCM{},fastPCM{};
    check(mc::processMacModChorusPreparedBlock32(slowPCM.data(),s,c,t,nullptr,0,0,.5f,form)
          &&mc::processMacModChorusPreparedBlock32(fastPCM.data(),fast,fastClock,fastTime,nullptr,1,0,.5f,form),
          "both rates run through the complete prepared audio core");
    check(!same(slowPCM,fastPCM)&&t.offsetFrames==32&&fastTime.offsetFrames==32,
          "new current-rate clock changes actual delayed PCM while each timeline advances once");
}
static void rejectedAndOpaque(){
    mc::MacModChorusAudioState s;mc::MacModClockState c;mc::MacModClockTimeline t;prepared(s,c,t,true);auto form=triangle();
    auto reject=[&](float rate,unsigned algorithm,float intensity){
        const auto sb=copy(s);const auto cb=copy(c);const auto tb=copy(t);Buffer out;out.fill(.125f);const auto original=copy(out);
        check(!mc::processMacModChorusPreparedBlock32(out.data(),s,c,t,nullptr,rate,algorithm,intensity,form)
              &&same(s,sb)&&same(c,cb)&&same(t,tb)&&same(out,original),
              "whole-core early/late rejection preserves PCM, clock, timeline, full ring and padding");
    };
    reject(std::numeric_limits<float>::quiet_NaN(),0,.5f);
    reject(.5f,0,std::numeric_limits<float>::quiet_NaN());
    s.highpass.b0=std::numeric_limits<float>::infinity();reject(.5f,0,.5f);prepared(s,c,t,true);
    s.delay.capacities[0]=3;reject(.5f,0,.5f);prepared(s,c,t,true);
    s.delay.history[0]=std::numeric_limits<float>::quiet_NaN();reject(.5f,0,.5f);prepared(s,c,t,true);
    s.wet.target=std::numeric_limits<float>::infinity();reject(.5f,0,.5f);prepared(s,c,t,true);
    form.split=0;reject(.5f,0,.5f);form=triangle();
    const auto sb=copy(s);const auto cb=copy(c);const auto tb=copy(t);
    check(!mc::processMacModChorusPreparedBlock32(nullptr,s,c,t,nullptr,.5f,0,.5f,form)
          &&same(s,sb)&&same(c,cb)&&same(t,tb),"null core output leaves every object untouched");

    mc::MacChorusDelayState delay;std::memset(&delay,0xa5,sizeof(delay));assign(delay,mg::delays[0].before);
    Buffer audio{},control{};assign(audio,mg::delays[0].input);assign(control,mg::delays[0].control);
    control[31]=0x1p31f;const auto ab=copy(audio);const auto pb=copy(control);const auto db=copy(delay);
    check(!mc::processMacModChorusDelay32(audio.data(),control.data(),delay)&&same(audio,ab)&&same(control,pb)&&same(delay,db),
          "late unsafe signed-control cast rejects without partial delay/ring/output commit");
    mc::MacChorusFilterState filter;std::memset(&filter,0xa5,sizeof(filter));assign(filter,mg::filters[0].before);
    assign(audio,mg::filters[0].input);audio[31]=std::numeric_limits<float>::quiet_NaN();const auto input=copy(audio);const auto fb=copy(filter);
    check(!mc::processMacModChorusFilter32(audio.data(),filter)&&same(audio,input)&&same(filter,fb),
          "late invalid filter sample preserves earlier output and histories");
    Ramp ramp;std::memset(&ramp,0xa5,sizeof(ramp));assign(ramp,mg::ramps[0].before);ramp.active=2;
    const auto rb=copy(ramp);audio.fill(.125f);const auto output=copy(audio);
    check(!mc::renderMacModChorusRamp32(audio.data(),ramp)&&same(ramp,rb)&&same(audio,output),"invalid used active flag preserves ramp/output");
    mc::MacChorusIntensityState poison;std::memset(&poison,0xff,sizeof(poison));const auto poisonBefore=copy(poison);
    check(mc::updateMacModChorusIntensity(poison,2,std::numeric_limits<float>::quiet_NaN())&&same(poison,poisonBefore),
          "unselected algorithm skips all intensity state and input interpretation");
}
static void steadyState(){
    mc::MacModChorusAudioState s;mc::MacModClockState c;mc::MacModClockTimeline t;prepared(s,c,t,false);
    const auto shape=triangle();Buffer out{};
    check(mc::processMacModChorusPreparedBlock32(out.data(),s,c,t,nullptr,.5f,0,.5f,shape),"complete system-math/core path warmed");
    bool ok=true;track=true;
    for(unsigned i=0;i<100000;++i)ok=mc::processMacModChorusPreparedBlock32(out.data(),s,c,t,nullptr,.5f,0,.5f,shape)&&ok;
    track=false;
    check(ok&&allocations==0&&deallocations==0&&t.offsetFrames==3200032,
          "100000 warmed full audio blocks: no ordinary C++ new/delete and one timeline advance each");
}
int main(){
    primitiveVectors();intensityVectors();endToEnd();rejectedAndOpaque();steadyState();
    std::printf("%u checks, %u failures;896 independent helper PCM words;100000 warmed full blocks;new=%u delete=%u\n",checks,failures,allocations,deallocations);
    return failures?1:0;
}
