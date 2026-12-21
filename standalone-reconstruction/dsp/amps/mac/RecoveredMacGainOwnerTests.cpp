#include "RecoveredMacGainOwner.hpp"
#include "RecoveredMacGainControls.hpp"
#include "RecoveredMacMonoGain.hpp"
#include "RecoveredMacStereoGain.hpp"
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#include <sanitizer/asan_interface.h>
#define GAIN_OWNER_ASAN 1
#endif
#endif
#ifndef GAIN_OWNER_ASAN
#define GAIN_OWNER_ASAN 0
#endif

#if !defined(__APPLE__) || !defined(__aarch64__)
#error This OWN qualification covers Apple ARM64 FPCR0/FZ1 only.
#endif
namespace {
namespace mac=reloaded::dsp::amps::mac;
using State=mac::MacGainOwnerState;
using Work=mac::MacGainOwnerWork;
using Parameter=mac::MacGainPhysicalParameter;
using Audio=std::array<float,32>;
using Mask=std::array<bool,sizeof(State)>;
std::atomic<bool> counting{false};
std::atomic<unsigned long long> allocations{0},deallocations{0};
unsigned long long checks=0,failures=0,entries=0,monoBlocks=0,stereoBlocks=0;
unsigned long long rejections=0,lateRejections=0,maskChecks=0,g112Fixtures=0;
const char* group="initial";
void expect(bool okay,const char* message){
    ++checks;if(!okay){++failures;if(failures<=24)std::fprintf(stderr,"FAIL [%s] %s\n",group,message);}
}
std::uint32_t bits(float v){std::uint32_t u;std::memcpy(&u,&v,4);return u;}
float value(std::uint32_t u){float v;std::memcpy(&v,&u,4);return v;}
void word(float& v,std::uint32_t u){std::memcpy(&v,&u,4);}
template<class T>bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof(T))==0;}
template<class T>T clone(const T& a){T b;std::memcpy(&b,&a,sizeof(b));return b;}
std::uint64_t fpcr(){std::uint64_t u;asm volatile("mrs %0,fpcr":"=r"(u));return u;}
std::uint64_t fpsr(){std::uint64_t u;asm volatile("mrs %0,fpsr":"=r"(u));return u;}
void fpcr(std::uint64_t u){asm volatile("msr fpcr,%0"::"r"(u):"memory");}
void fpsr(std::uint64_t u){asm volatile("msr fpsr,%0"::"r"(u):"memory");}
struct RestoreFp {std::uint64_t control=fpcr(),status=fpsr();~RestoreFp(){fpcr(control);fpsr(status);}};
struct Count {
    Count(){counting=true;++entries;}~Count(){counting=false;}
};
template<class F>bool call(F fn){Count count;return fn();}
template<class T>struct Guard {
    std::array<unsigned char,32> before;
    T object;
    std::array<unsigned char,32> after;
    Guard(){before.fill(0xa6);after.fill(0x69);std::memset(&object,0xcd,sizeof(object));}
    bool intact()const {for(auto c:before)if(c!=0xa6)return false;for(auto c:after)if(c!=0x69)return false;return true;}
};
void range(Mask& mask,unsigned begin,unsigned end){for(unsigned i=begin;i<end;++i)mask[i]=true;}
Mask seedMask(){Mask m{};for(unsigned b:{0u,64u}){range(m,b,b+4);range(m,b+40,b+45);range(m,b+48,b+64);}range(m,128,168);return m;}
Mask eventMask(unsigned i){Mask m{};range(m,i*64+40,i*64+45);range(m,i*64+56,i*64+60);return m;}
Mask snapMask(){Mask m{};for(unsigned b:{128u,148u}){range(m,b,b+4);range(m,b+8,b+20);}return m;}
Mask controlMask(){Mask m{};for(unsigned b:{0u,64u}){range(m,b+44,b+45);range(m,b+52,b+56);range(m,b+60,b+64);}range(m,140,148);range(m,160,168);return m;}
Mask audioMask(){auto m=controlMask();range(m,136,140);range(m,156,160);return m;}
Mask prepareMask(){auto m=snapMask(),other=controlMask();for(unsigned i=0;i<m.size();++i)m[i]=m[i]||other[i];return m;}
void mask(const State& before,const State& after,const Mask& allowed){
    const auto* a=reinterpret_cast<const unsigned char*>(&before);
    const auto* b=reinterpret_cast<const unsigned char*>(&after);
    bool okay=true;for(unsigned i=0;i<sizeof(State);++i)if(!allowed[i]&&a[i]!=b[i])okay=false;
    ++maskChecks;expect(okay,"all168 bytes satisfy the source effect mask");
}
State base(unsigned salt=0){
    State s;
    auto* bytes=reinterpret_cast<unsigned char*>(&s);
    for(unsigned i=0;i<sizeof(s);++i)bytes[i]=static_cast<unsigned char>(i*37+salt*11+13);
    for(unsigned i=0;i<2;++i){auto& n=s.nodes[i];
        n.mode=i?2u:0u;n.target=0;n.current=0;n.increment=0;n.steps=0;n.remaining=0;n.dirty=0;
        // Deliberately ignored metadata: initialized NaN/Inf/subnormal/-0.
        word(n.declaredDefault,0x7fc00000u+salt+i);word(n.minimum,0xff800000u);
        word(n.maximum,1u);word(n.skew,0x80000000u);
    }
    s.magnitude={{48000,20},{1,1,0}};
    s.polarity={{48000,100},{1,1,0}};
    return s;
}
Audio input(unsigned seed){
    Audio a{};std::uint32_t u=seed*101u+0x91573b2du;
    for(unsigned i=0;i<32;++i){u=u*1664525u+1013904223u;a[i]=(float(u>>8)*0x1p-24f-.5f)*.5f;}
    word(a[0],0x80000000u);a[1]=0;word(a[2],1u);word(a[3],0x807fffffu);
    return a;
}
void poisonRight(Work& w){
    constexpr std::uint32_t words[]{0x7fc02561u,0xff800000u,1u,0x80000000u};
    for(unsigned i=0;i<32;++i)word(w.right[i],words[i%4]);
}
bool explicitControl(State& s,bool force){
    for(unsigned i=0;i<2;++i){
        if(!force&&s.nodes[i].dirty==0)continue;
        float emitted;
        const bool delivered=force?mac::forceStarParameter64(s.nodes[i],emitted)
                                  :mac::advanceStarParameter64(s.nodes[i],emitted);
        if(!delivered)return false;
        const auto update=i?mac::setMacGainPolarity(s.polarity.gain,s.polarity.timing,emitted)
                           :mac::setMacGainDecibels(s.magnitude.gain,s.magnitude.timing,emitted);
        if(update==mac::GainControlUpdate::rejected)return false;
    }
    return true;
}
bool explicitMono(Audio& audio,State& s){
    if(!explicitControl(s,false))return false;
    mac::processMonoGainBlock32(audio.data(),s.magnitude.gain);
    mac::processMonoGainBlock32(audio.data(),s.polarity.gain);
    return true;
}
void seedTests(){
    group="seed";Guard<State> s;const auto before=clone(s.object);
    {Count count;mac::seedMacGainOwnerOperationalFields(s.object);}
    mask(before,s.object,seedMask());
    unsigned preserved=0;for(bool writable:seedMask())if(!writable)++preserved;
    expect(preserved==78,"seed preserves78 metadata/opaque/reserved bytes");
    for(unsigned i=0;i<2;++i){const auto& n=s.object.nodes[i];
        expect(n.mode==(i?2u:0u)&&n.dirty==1&&n.steps==0&&n.remaining==0,"cold operational modes/counts/dirty stores");
        expect(bits(n.target)==0&&bits(n.current)==0&&bits(n.increment)==0,"global node scalars and increments positive zero");
    }
    const std::array<std::uint32_t,10> source{{0x473b8000,0x41a00000,0,0,0,0x473b8000,0x42c80000,0,0,0}};
    expect(std::memcmp(reinterpret_cast<const unsigned char*>(&s.object)+128,source.data(),40)==0,"tuple stores match static numeric literals");
    expect(s.intact(),"seed canaries");
}
void setterTests(){
    group="physical-events";
    constexpr float dbs[]{-96,-12,-.1234567f,-0.f,0.f,.001234567f,6.1234567f,96};
    constexpr float pols[]{-0.f,0,.1234567f,.49999997f,.5f,.50000006f,.9123456f,1};
    for(unsigned i=0;i<2;++i)for(unsigned d=0;d<2;++d)for(unsigned k=0;k<8;++k){
        Guard<State> s;s.object=base(k);auto& n=s.object.nodes[i];
        const float v=i?pols[k]:dbs[k];n.target=k==3?v:0;n.current=.25f;n.increment=-0.f;n.dirty=std::uint8_t(d);n.remaining=23;
        State expected=clone(s.object),before=clone(s.object);
        expect(mac::setStarParameter64Target(expected.nodes[i],v),"independent frozen setter accepts physical fixture");
        expect(call([&]{return mac::setMacGainOwnerPhysicalTarget(s.object,static_cast<Parameter>(i),v);}),"explicit physical event accepted");
        expect(same(s.object,expected)&&bits(s.object.nodes[i].target)==bits(v),"full event state equals primitive with no quantization");
        expect(s.object.nodes[i].remaining==23,"steps0 event preserves stale remaining");
        mask(before,s.object,eventMask(i));expect(s.intact(),"event canaries");
    }
    for(unsigned i=0;i<2;++i){
        State s=base(),before;s.nodes[1-i].mode=117;s.nodes[1-i].steps=999;
        word(s.nodes[1-i].target,0x7fc01234);
        std::memset(&s.magnitude,0xff,sizeof(s.magnitude));
        std::memset(&s.polarity,0xff,sizeof(s.polarity));
        before=clone(s);
        expect(call([&]{return mac::setMacGainOwnerPhysicalTarget(s,static_cast<Parameter>(i),.25f);}),"event ignores unchosen node and all tuples");
        mask(before,s,eventMask(i));
    }
    for(unsigned test=0;test<12;++test){
        State s=base();Parameter p=Parameter::magnitudeDecibels;float v=1;
        if(test==0)p=static_cast<Parameter>(-1);
        if(test==1)p=static_cast<Parameter>(2);
        if(test==2)v=97;if(test==3)v=-97;
        if(test==4)v=value(0x7fc00000);if(test==5)v=value(0x7f800000);
        if(test==6){p=Parameter::polarityValue;v=-.0001f;}
        if(test==7){p=Parameter::polarityValue;v=1.0001f;}
        if(test==8)s.nodes[0].mode=1;if(test==9)s.nodes[0].steps=1;
        if(test==10)word(s.nodes[0].current,0x7fc00000);
        if(test==11)word(s.nodes[0].increment,0x7f800000);
        const auto before=clone(s);
        expect(!call([&]{return mac::setMacGainOwnerPhysicalTarget(s,p,v);}),"invalid physical/chosen profile rejected");
        expect(same(s,before),"event rejection preserves168B");++rejections;
    }
}
void snapTests(){
    group="narrow-snap";
    constexpr float epsilon=0x1.4f8b58p-17f;
    for(float old:{-epsilon,std::nextafter(-epsilon,-1.f),-0.f,0.f,
                   std::nextafter(epsilon,0.f),epsilon,std::nextafter(epsilon,1.f)}){
        State s=base();s.nodes[0].target=-1000;s.nodes[1].target=.5f;
        s.magnitude.gain.target=old;s.polarity.gain.target=-1;
        const auto before=clone(s);
        const auto selected=std::fabs(old)>epsilon?0u:bits(old);
        expect(call([&]{return mac::snapMacGainOwnerFromExistingTargets(s,48000);}),"epsilon/underflow snap accepted");
        expect(bits(s.magnitude.gain.current)==selected&&bits(s.magnitude.gain.target)==selected,"below/equal epsilon retains exact old target bits");
        expect(bits(s.magnitude.gain.remainingSamples)==0&&bits(s.polarity.gain.remainingSamples)==0,"snap clears both countdowns to positive zero");
        mask(before,s,snapMask());
    }
    for(float fs:{1.f,22050.f,48000.f,96000.f,std::numeric_limits<float>::max()}){
        Guard<State> s;std::memset(&s.object,0xff,sizeof(State));
        s.object.nodes[0].target=0;s.object.nodes[1].target=.49999997f;
        s.object.magnitude.gain.target=value(0x3f800001);s.object.polarity.gain.target=1;
        const auto before=clone(s.object);
        expect(call([&]{return mac::snapMacGainOwnerFromExistingTargets(s.object,fs);}),"snap accepts all initialized poison in unread fields");
        expect(bits(s.object.magnitude.gain.target)==0x3f800001&&bits(s.object.magnitude.gain.current)==0x3f800001,"near-unity inherited target retained bitwise");
        expect(bits(s.object.magnitude.timing.sampleRate)==bits(fs)&&bits(s.object.polarity.timing.sampleRate)==bits(fs),"only explicit Fs installed");
        mask(before,s.object,snapMask());expect(s.intact(),"snap poisoned fixture canaries");
        const auto after=clone(s.object);
        expect(!call([&]{return mac::prepareMacGainOwnerNumerical(s.object,fs);})&&same(s.object,after),"compound prepare rejects primitive/profile poison atomically although narrow snap accepts");++rejections;
    }
    for(unsigned test=0;test<12;++test){
        State s=base();float fs=48000;
        if(test==0)fs=0;if(test==1)fs=-0.f;if(test==2)fs=-1;
        if(test==3)fs=value(0x7fc00000);if(test==4)fs=value(0x7f800000);
        if(test==5)word(s.nodes[0].target,0x7fc00000);
        if(test==6)word(s.nodes[1].target,0xff800000);
        if(test==7)word(s.magnitude.gain.target,0x7fc00000);
        if(test==8)word(s.polarity.gain.target,0x7f800000);
        if(test==9)s.nodes[0].target=1000;
        if(test==10){s.nodes[0].target=770;s.magnitude.gain.target=-std::numeric_limits<float>::max();}
        if(test==11)s.nodes[0].target=std::numeric_limits<float>::max();
        const auto before=clone(s);
        expect(!call([&]{return mac::snapMacGainOwnerFromExistingTargets(s,fs);})&&same(s,before),"invalid narrow reads/derived values reject before any persistent store");++rejections;
    }
    for(float pol:{-.5f,-0.f,.49999997f,.5f,.50000006f,1.f,1.e20f}){
        State s=base();s.nodes[1].target=pol;
        expect(call([&]{return mac::snapMacGainOwnerFromExistingTargets(s,48000);}),"finite raw polarity snap accepted without descriptor clamp");
        expect(bits(s.polarity.gain.target)==bits(std::round(pol)>0?-1.f:1.f),"polarity FRINTA threshold matches source");
    }
}
void forceAndOrderTests(){
    group="force-and-source-order";
    State s=base();s.nodes[0].target=6;s.nodes[0].current=-2;s.nodes[0].increment=-0.f;
    s.nodes[0].remaining=93;s.nodes[1].target=.6f;s.nodes[1].current=.1f;
    s.nodes[1].increment=.0123f;s.nodes[1].remaining=17;
    State expected=clone(s),before=clone(s);
    expect(explicitControl(expected,true),"explicit force callbacks accept finite fixture");
    expect(call([&]{return mac::forceMacGainOwnerNodes2(s);})&&same(s,expected),"force delivers even dirty0 and equals explicit leaves");
    mask(before,s,controlMask());expect(bits(s.nodes[0].increment)==0x80000000,"force preserves stale negative-zero increment");
    expect(s.magnitude.gain.remainingSamples==960&&s.polarity.gain.remainingSamples==4800,"magnitude and polarity callbacks schedule their own timing");
    for(unsigned ignored=0;ignored<3;++ignored){
        State x=base();word(x.magnitude.timing.sampleRate,0x7fc00000);word(x.magnitude.timing.smoothingMilliseconds,0x7fc00000);
        word(x.magnitude.gain.current,0x7fc00000);word(x.magnitude.gain.remainingSamples,0x7fc00000);
        x.nodes[0].dirty=std::uint8_t(ignored);
        const auto old=clone(x);
        expect(call([&]{return mac::forceMacGainOwnerNodes2(x);}),"duplicate force callback does not inspect timing/current/countdown");
        mask(old,x,controlMask());
        expect(bits(x.magnitude.gain.current)==0x7fc00000&&bits(x.magnitude.gain.remainingSamples)==0x7fc00000,"force retains unread gain poison");
    }
    for(unsigned test=0;test<7;++test){
        State x=base();x.nodes[0].target=6;x.nodes[1].target=1;
        if(test==0)word(x.nodes[1].current,0x7fc00000);
        if(test==1)word(x.nodes[1].increment,0x7f800000);
        if(test==2)word(x.polarity.gain.target,0x7fc00000);
        if(test==3)word(x.polarity.timing.sampleRate,0x7fc00000);
        if(test==4)word(x.polarity.timing.smoothingMilliseconds,0x7fc00000);
        if(test==5)x.nodes[1].steps=1;
        if(test==6)x.nodes[1].mode=0;
        State partial=clone(x);float emitted=0;
        expect(mac::forceStarParameter64(partial.nodes[0],emitted)
            &&mac::setMacGainDecibels(partial.magnitude.gain,partial.magnitude.timing,emitted)==mac::GainControlUpdate::updated,
            "first force callback would mutate before late right/control rejection");
        const auto old=clone(x);
        expect(!call([&]{return mac::forceMacGainOwnerNodes2(x);})&&same(x,old),"second force failure rolls back full owner");++rejections;++lateRejections;
    }
    // Precision addendum: finite cases can have identical final byte states.
    State a=base();a.nodes[0].target=6;a.nodes[1].target=1;
    a.magnitude.gain={.25f,.25f,999};a.polarity.gain={.5f,1,777};
    State b=clone(a);const auto old=clone(a);
    expect(call([&]{return mac::prepareMacGainOwnerNumerical(a,48000);}),"source SNAP then FORCE composition accepted");
    expect(call([&]{return mac::forceMacGainOwnerNodes2(b);})
        &&call([&]{return mac::snapMacGainOwnerFromExistingTargets(b,48000);})&&same(a,b),"finite reverse-order contrast may finish byte-identical (no erased-ramp claim)");
    mask(old,a,prepareMask());
    for(unsigned poison=0;poison<2;++poison){
        State source=base();source.magnitude.gain={0,0,123};
        word(poison?source.magnitude.timing.smoothingMilliseconds:source.magnitude.timing.sampleRate,0x7fc00000);
        State reverse=clone(source);const auto original=clone(source);
        expect(call([&]{return mac::prepareMacGainOwnerNumerical(source,48000);}),"SNAP then duplicate FORCE accepts oldFs/ms poison without reading it");
        expect(!call([&]{return mac::forceMacGainOwnerNodes2(reverse);})&&same(reverse,original),"FORCE first needs scheduler timing and rejects atomically");++rejections;
        expect(source.magnitude.gain.current==1&&source.magnitude.gain.target==1&&bits(source.magnitude.gain.remainingSamples)==0,"source-order domain witness has expected selected gain");
        expect(poison?bits(source.magnitude.timing.smoothingMilliseconds)==0x7fc00000:source.magnitude.timing.sampleRate==48000,"only read-domain contrast claimed; unread ms poison preserved");
        mask(original,source,prepareMask());
    }
    for(float ms:{-100.f,-.5f,-0.f,0.f,20.f}){
        State x=base();x.nodes[0].target=3;x.magnitude.timing.smoothingMilliseconds=ms;
        State ref=clone(x);expect(explicitControl(ref,true),"negative/zero finite timing admitted by frozen scheduler");
        expect(call([&]{return mac::forceMacGainOwnerNodes2(x);})&&same(x,ref),"no timing clamp or countdown canonicalization introduced");
    }
}
void tickTests(){
    group="control-tick";
    for(unsigned dirty=0;dirty<4;++dirty){
        State s=base();s.nodes[0].target=6;s.nodes[0].current=-3;s.nodes[0].increment=.25f;s.nodes[0].remaining=2;
        s.nodes[1].target=1;s.nodes[1].current=0;s.nodes[1].increment=.2f;s.nodes[1].remaining=71;
        s.nodes[0].dirty=std::uint8_t(dirty&1);s.nodes[1].dirty=std::uint8_t((dirty>>1)&1);
        for(unsigned t=0;t<4;++t){
            State ref=clone(s),before=clone(s);expect(explicitControl(ref,false),"explicit dirty control tick accepted");
            expect(call([&]{return mac::advanceMacGainOwnerNodes32(s);})&&same(s,ref),"tick matches magnitude then polarity explicit primitives");
            mask(before,s,controlMask());
            if((dirty&1)&&t==1)expect(s.nodes[0].remaining==0&&s.nodes[0].dirty==1&&s.nodes[0].current==-2.5f,"steps0 stale remaining uses FADD until countdown0");
            if((dirty&1)&&t==2)expect(s.nodes[0].current==6&&s.nodes[0].dirty==0,"following tick snaps exact target and clears dirty");
        }
    }
    State duplicate=base();duplicate.nodes[0].dirty=1;duplicate.nodes[1].dirty=1;
    duplicate.magnitude.gain.current=.1f;duplicate.magnitude.gain.remainingSamples=777;
    word(duplicate.magnitude.timing.sampleRate,0x7fc00000);word(duplicate.magnitude.timing.smoothingMilliseconds,0x7fc00000);
    expect(call([&]{return mac::advanceMacGainOwnerNodes32(duplicate);}),"unchanged callback is success with unread poison timing");
    expect(duplicate.magnitude.gain.current==.1f&&duplicate.magnitude.gain.remainingSamples==777,"tick does not advance/restart duplicate linear ramp");
    State clean=base();word(clean.nodes[0].target,0x7fc00000);word(clean.nodes[0].current,0xff800000);word(clean.nodes[0].increment,0x7fc00001);
    word(clean.polarity.gain.target,0x7fc00000);const auto old=clone(clean);
    expect(call([&]{return mac::advanceMacGainOwnerNodes32(clean);})&&same(clean,old),"dirty0 skip does not require emission or validate unused callback fields");
    expect(!call([&]{return mac::forceMacGainOwnerNodes2(clean);})&&same(clean,old),"force differs from clean tick through explicit OWN primitive guard");++rejections;
    State late=base();late.nodes[0].dirty=late.nodes[1].dirty=1;late.nodes[0].target=6;late.nodes[1].target=1;
    word(late.polarity.timing.smoothingMilliseconds,0x7fc00000);const auto before=clone(late);
    expect(!call([&]{return mac::advanceMacGainOwnerNodes32(late);})&&same(late,before),"second tick callback rejection preserves all168B");++rejections;++lateRejections;
    State overflow=base();overflow.nodes[0].dirty=1;overflow.nodes[0].remaining=7;
    overflow.nodes[0].current=std::numeric_limits<float>::max();overflow.nodes[0].increment=std::numeric_limits<float>::max();
    const auto overflowBefore=clone(overflow);
    expect(!call([&]{return mac::advanceMacGainOwnerNodes32(overflow);})&&same(overflow,overflowBefore),"primitive finite FADD overflow rejects stale-remaining tick before mutation");++rejections;
}
void compareMono(State& s,Audio& audio,std::uint64_t mode){
    Guard<Work> w;poisonRight(w.object);const auto right=clone(w.object.right);
    State reference=clone(s),before=clone(s);Audio expected=clone(audio);
    expect(explicitMono(expected,reference),"explicit mono frozen-leaf composition admitted");
#if GAIN_OWNER_ASAN
    __asan_poison_memory_region(w.object.right.data(),sizeof(Audio));
#endif
    const bool accepted=call([&]{return mac::processMacGainOwnerMonoBlock32(audio.data(),s,w.object);});
#if GAIN_OWNER_ASAN
    __asan_unpoison_memory_region(w.object.right.data(),sizeof(Audio));
#endif
    expect(accepted,"OWN Mono composition accepts finite fixture (ASan right scratch inaccessible)");++monoBlocks;
    expect(same(s,reference)&&same(audio,expected),"Mono all168B state and128B output equal explicit composition");
    expect(same(w.object.right,right),"Mono Work.right never read/written (preserved NaN/Inf/subnormal/-0 bytes)");
    expect(w.intact()&&fpcr()==mode,"Mono Work canaries and caller FPCR preserved");mask(before,s,audioMask());
}
void compareStereo(State& s,Audio& left,Audio& right,std::uint64_t mode){
    Guard<Work> w;State a=clone(s),b=clone(s),before=clone(s);Audio l=clone(left),r=clone(right);
    expect(explicitMono(l,a)&&explicitMono(r,b),"two independent Mono reference states admitted");
    expect(call([&]{return mac::processMacGainOwnerStereoBlock32(left.data(),right.data(),s,w.object);}),"OWN Stereo composition accepts finite fixture");++stereoBlocks;
    expect(same(s,a)&&same(s,b)&&same(left,l)&&same(right,r),"Stereo shared advance equals two independent identical Mono states bytewise");
    expect(w.intact()&&fpcr()==mode,"Stereo Work canaries and caller FPCR preserved");mask(before,s,audioMask());
}
void audioTests(std::uint64_t mode){
    group="audio-positive";
    constexpr float remains[]{-64,-.5f,-0.f,0,.5f,1,15.75f,31,32,32.5f,33,64,960,2400};
    for(unsigned id=0;id<28;++id){
        Guard<State> mono,stereo;mono.object=base(id);
        mono.object.magnitude.gain={float(id%5)*.125f,float((id+2)%7)*.25f,remains[id%14]};
        mono.object.polarity.gain={1,-1,remains[(id+5)%14]};
        if(id==0)mono.object.magnitude.gain={0,0x1.4f8b58p-17f,32};
        if(id==1)mono.object.magnitude.gain={0,std::nextafter(0x1.4f8b58p-17f,1.f),32};
        if(id==2)mono.object.magnitude.gain={-0.f,-0.f,-0.f};
        if(id==3){word(mono.object.nodes[0].current,0x7fc00000);word(mono.object.magnitude.timing.smoothingMilliseconds,0x7fc00000);}
        stereo.object=clone(mono.object);
        for(unsigned block=0;block<5;++block){
            Guard<Audio> a,l,r;a.object=input(id*11+block);l.object=input(id*11+block);r.object=input(id*31+block+1);
            compareMono(mono.object,a.object,mode);compareStereo(stereo.object,l.object,r.object,mode);
            expect(mono.intact()&&stereo.intact()&&a.intact()&&l.intact()&&r.intact(),"positive State/audio canaries");
        }
    }
    // Deterministic block-boundary events, separate control owners, no snapshots.
    State s=base(19),ref=clone(s);Guard<Work> w;
    for(unsigned block=0;block<256;++block){
        if(block%17==0||block%29==0){
            const unsigned id=block%17==0?0u:1u;
            const float v=id?float((block/29)%2):float(int((block/17)%9)-4)*3.1234567f;
            expect(call([&]{return mac::setMacGainOwnerPhysicalTarget(s,static_cast<Parameter>(id),v);}),"explicit block-boundary event accepted");
            expect(mac::setStarParameter64Target(ref.nodes[id],v),"independent event primitive accepted");
        }
        Audio l=input(block+20),r=input(block+400),lref=clone(l),rref=clone(r);State rstate=clone(ref);
        expect(explicitMono(lref,ref)&&explicitMono(rref,rstate),"long sequence independent mono references accept");
        expect(call([&]{return mac::processMacGainOwnerStereoBlock32(l.data(),r.data(),s,w.object);}),"long Stereo event sequence accepted");++stereoBlocks;
        expect(same(s,ref)&&same(s,rstate)&&same(l,lref)&&same(r,rref),"long sequence complete bytes equal explicit composition");
        expect(w.intact()&&fpcr()==mode,"long sequence bounds and FPCR");
    }
    State common=base();common.magnitude.gain={0,1,960};common.polarity.gain={1,-1,4800};
    State wrong=clone(common);Audio l{},r{},wrongL{},wrongR{};l.fill(1);r.fill(1);wrongL=l;wrongR=r;
    expect(explicitMono(wrongL,wrong)&&explicitMono(wrongR,wrong),"deliberately wrong shared Mono double advance constructed");
    compareStereo(common,l,r,mode);
    expect(same(l,r)&&!same(r,wrongR)&&!same(common,wrong),"common Stereo is not sequential shared-state Mono twice");
}
void audioRejectTests(){
    group="audio-domain-negative";
    const float maximum=std::numeric_limits<float>::max();
    for(unsigned test=0;test<15;++test){
        Guard<State> s;s.object=base();Guard<Work> w;Guard<Audio> l,r;
        l.object.fill(0);r.object.fill(.25f);
        if(test==0)s.object.magnitude.gain={-maximum,maximum,0}; // difference overflows even no ramp
        if(test==1)s.object.magnitude.gain={0,maximum/16,maximum}; // scaled difference
        if(test==2)s.object.magnitude.gain={0,1,std::numeric_limits<float>::min()}; // delta
        if(test==3)s.object.magnitude.gain={0x1p127f,0x1.04p127f,.5f}; // endpoint
        if(test==4){s.object.magnitude.gain={2,2,0};r.object.fill(maximum);} // only right overflows
        if(test==5){s.object.magnitude.gain={1,2,32};s.object.polarity.gain={4,4,0};l.object.fill(maximum/4);r.object.fill(0);} // second leaf
        if(test>=6&&test<12){
            float* fields[]{&s.object.magnitude.gain.current,&s.object.magnitude.gain.target,
                &s.object.magnitude.gain.remainingSamples,&s.object.polarity.gain.current,
                &s.object.polarity.gain.target,&s.object.polarity.gain.remainingSamples};
            word(*fields[test-6],0x7fc01234);
        }
        if(test==12)word(r.object[31],0x7fc00000);
        if(test==13){s.object.nodes[0].dirty=1;s.object.nodes[0].target=1000;}
        if(test==14){s.object.nodes[0].dirty=s.object.nodes[1].dirty=1;s.object.nodes[0].target=6;s.object.nodes[1].target=1;word(s.object.polarity.timing.sampleRate,0x7fc00000);}
        const auto old=clone(s.object);const auto oldL=clone(l.object),oldR=clone(r.object);
        expect(!call([&]{return mac::processMacGainOwnerStereoBlock32(l.object.data(),r.object.data(),s.object,w.object);}),"defensive invalid-domain Stereo rejects (not expanded admitted arithmetic)");++rejections;
        expect(same(s.object,old)&&same(l.object,oldL)&&same(r.object,oldR),"late rejection preserves168B State and256B caller audio");
        if(test==5){
            expect(w.object.staged.magnitude.gain.current==2&&old.magnitude.gain.current==1,"magnitude advanced in disposable Work before second leaf failed");
            expect(std::isfinite(w.object.left[0])&&!std::isfinite(w.object.left[31]),"second leaf overflow is narrow rollback witness");++lateRejections;
        }
        if(test==4||test==14)++lateRejections;
        expect(s.intact()&&w.intact()&&l.intact()&&r.intact(),"negative finite/intermediate/nonfinite guards preserve all canaries");
    }
}
void spanTests(){
    group="span-negatives";
    for(unsigned test=0;test<12;++test){
        Guard<State> s;s.object=base();Guard<Work> w;Guard<std::array<float,64>> audio;audio.object.fill(.25f);
        alignas(8) std::array<unsigned char,136> bytes{};
        float* l=audio.object.data();float* r=audio.object.data()+32;
        State* state=&s.object;
        if(test==0)l=nullptr;if(test==1)r=nullptr;if(test==2)r=l;
        if(test==3)r=l+16;
        if(test==4)l=reinterpret_cast<float*>(bytes.data()+1); // no dereference
        if(test==5)r=reinterpret_cast<float*>((UINTPTR_MAX-63u)&~std::uintptr_t(3)); // overflowing raw span, no dereference
        if(test==6)l=w.object.left.data();if(test==7)r=w.object.right.data();
        if(test==8)l=&s.object.nodes[0].target; // contained raw span rejected before access
        if(test==9)state=&w.object.staged; // live typed subobject, no forged reference
        if(test==10)r=reinterpret_cast<float*>(bytes.data()+2);
        if(test==11)l=reinterpret_cast<float*>((UINTPTR_MAX-63u)&~std::uintptr_t(3));
        const auto oldS=clone(s.object);const auto oldW=clone(w.object);const auto oldA=clone(audio.object);
        expect(!call([&]{return mac::processMacGainOwnerStereoBlock32(l,r,*state,w.object);}),"null/alignment/overflow/overlap guard rejects before reads/copies");++rejections;
        expect(same(s.object,oldS)&&same(w.object,oldW)&&same(audio.object,oldA),"span preflight leaves all live storage bytewise unchanged");
        expect(s.intact()&&w.intact()&&audio.intact(),"span negative redzones");
    }
    State s=base();Work w{};Audio a=input(1);
    const auto oldS=clone(s);const auto oldW=clone(w);const auto oldA=clone(a);
    expect(!call([&]{return mac::processMacGainOwnerMonoBlock32(w.left.data(),s,w);})
        &&same(s,oldS)&&same(w,oldW)&&same(a,oldA),"Mono preflight also rejects Work/audio overlap without touching right");++rejections;
}
// Only56B/owner originate from the approved G112 table. The other112B are
// explicit OWN: base() metadata/opaque pattern, mode0/2, dirty0, steps0,
// remaining0, increment+0. No ctor/restore/tag/route causality is asserted.
void g112Tests(std::uint64_t mode){
    group="G112-explicit-initial-state";
    constexpr std::array<std::uint32_t,14> observed{{
        0x473b8000,0x41a00000,0x3f800001,0x3f800001,0,
        0x473b8000,0x42c80000,0x3f800000,0x3f800000,0,
        0x35c00000,0x35c00000,0,0}};
    for(unsigned role=0;role<2;++role){
        State s=base(71+role);
        std::memcpy(reinterpret_cast<unsigned char*>(&s)+128,observed.data(),40);
        word(s.nodes[0].target,observed[10]);word(s.nodes[0].current,observed[11]);
        word(s.nodes[1].target,observed[12]);word(s.nodes[1].current,observed[13]);
        std::array<std::uint32_t,14> captured{};std::memcpy(captured.data(),reinterpret_cast<const unsigned char*>(&s)+128,40);
        captured[10]=bits(s.nodes[0].target);captured[11]=bits(s.nodes[0].current);
        captured[12]=bits(s.nodes[1].target);captured[13]=bits(s.nodes[1].current);
        expect(captured==observed,"exact56B fixture, no hidden completion of remaining112B");++g112Fixtures;
        Audio a=input(55+role);const auto old=clone(s);
        compareMono(s,a,mode);
        expect(same(s,old),"explicit inherited near-unity state preserved by clean steady block");
        State prepared=clone(old);
        expect(call([&]{return mac::prepareMacGainOwnerNumerical(prepared,48000);}),"OWN prepare exercised from explicit observed starting bits only");
        expect(bits(prepared.magnitude.gain.target)==0x3f800001,"epsilon retains inherited near-unity target through snap and force");
    }
}
} // namespace

void* operator new(std::size_t n){if(counting.load(std::memory_order_relaxed))++allocations;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(counting.load(std::memory_order_relaxed))++deallocations;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
void* operator new(std::size_t n,std::align_val_t a){if(counting.load(std::memory_order_relaxed))++allocations;void* p=nullptr;if(posix_memalign(&p,static_cast<std::size_t>(a),n?n:1)==0)return p;throw std::bad_alloc();}
void* operator new[](std::size_t n,std::align_val_t a){return ::operator new(n,a);}
void operator delete(void* p,std::align_val_t)noexcept{if(counting.load(std::memory_order_relaxed))++deallocations;std::free(p);}
void operator delete[](void* p,std::align_val_t a)noexcept{::operator delete(p,a);}
void operator delete(void* p,std::size_t,std::align_val_t a)noexcept{::operator delete(p,a);}
void operator delete[](void* p,std::size_t,std::align_val_t a)noexcept{::operator delete(p,a);}

int main(){
    RestoreFp restore;
    for(std::uint64_t mode:{std::uint64_t(0),std::uint64_t(0x01000000)}){
        fpcr(mode);fpsr(0);group="FP environment";expect(fpcr()==mode,"OWN fixture installs FPCR0/FZ1");
        seedTests();setterTests();snapTests();forceAndOrderTests();tickTests();
        audioTests(mode);audioRejectTests();spanTests();g112Tests(mode);
        expect(fpcr()==mode,"every effect preserves caller FPCR");
    }
    group="summary";expect(allocations==0&&deallocations==0,"zero new/delete across all measured eight APIs");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"failures\":%llu,\"API_entries\":%llu,\"mono_blocks\":%llu,\"stereo_blocks\":%llu,\"rejections\":%llu,\"late_rejections\":%llu,\"mask_checks\":%llu,\"G112_explicit_fixtures\":%llu,\"new\":%llu,\"delete\":%llu,\"State_bytes\":%zu,\"Work_bytes\":%zu,\"ASan_Mono_right_unread_poison\":%s,\"fpcr_modes\":[0,16777216],\"scope\":\"SOURCE_STATIC_AND_OWN_FROZEN_LEAF_COMPOSITION_ONLY\",\"original_owner_executed\":false,\"Native_profile_selected\":false}\n",
        failures?"false":"true",checks,failures,entries,monoBlocks,stereoBlocks,rejections,lateRejections,maskChecks,g112Fixtures,allocations.load(),deallocations.load(),sizeof(State),sizeof(Work),GAIN_OWNER_ASAN?"true":"false");
    return failures?1:0;
}
