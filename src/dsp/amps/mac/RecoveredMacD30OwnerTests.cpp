#include "RecoveredMacD30Owner.hpp"
#include "MacD30ConditionerCorpus.hpp"
#include "MacStarParameterOwnedA64.hpp"
#include "MacMonoGainOwnedA64.hpp"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error Prepared Mac D30 owner tests require Apple ARM64.
#endif
extern "C" int ownedMacGainDecibels(void*,float) noexcept;
extern "C" int ownedMacGainPolarity(void*,float) noexcept;
extern "C" float ownedMacGainExp10(float) noexcept;

namespace {
namespace mac=reloaded::dsp::amps::mac;
namespace data=reloaded::tests::macD30Corpus;
using Owner=mac::D30OwnerState;using Model=data::Model;using State=data::State;
using Node=mac::StarParameter64;using reloaded::dsp::GainState;
std::atomic<bool> countHeap{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,ownerTicks=0,referenceTicks=0,forceCalls=0;
unsigned long long setters=0,rejections=0,activeBlocks=0,inactiveBlocks=0,rampResiduals=0;
const char* phase="startup";
std::uint32_t bits(float value){std::uint32_t word;std::memcpy(&word,&value,4);return word;}
float f32(std::uint32_t word){float value;std::memcpy(&value,&word,4);return value;}
std::uint64_t fpcr(){std::uint64_t value;asm volatile("mrs %0, fpcr":"=r"(value));return value;}
void fpcr(std::uint64_t value){asm volatile("msr fpcr, %0"::"r"(value):"memory");}
struct RestoreFp {std::uint64_t saved=fpcr();~RestoreFp(){fpcr(saved);}};
struct Observe {Observe(){countHeap=true;}~Observe(){countHeap=false;}};
void expect(bool ok,const char* message){++checks;if(!ok){++failures;if(failures<16)std::fprintf(stderr,"FAIL [%s] %s\n",phase,message);}}
template<class T>bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof(T))==0;}
template<class T>struct Guarded {
    std::array<std::uint8_t,64> prefix;T value{};std::array<std::uint8_t,64> suffix;
    Guarded(){prefix.fill(0x93);suffix.fill(0x6d);}
    bool intact()const{for(auto b:prefix)if(b!=0x93)return false;for(auto b:suffix)if(b!=0x6d)return false;return true;}
};
struct Fixture {Guarded<Owner> owner;Guarded<State> neural;};
Node& node(Owner& s,unsigned index){
    if(index<5)return s.publicD30[index];index-=5;
    if(index<5)return s.mono[index];index-=5;
    if(index<4)return s.inner[index];return s.audio[index-4];
}
bool opaqueUnchanged(const Owner& s,const Owner& before){
    for(unsigned i=0;i<16;++i){const auto& a=node(const_cast<Owner&>(s),i);const auto& b=node(const_cast<Owner&>(before),i);
        if(std::memcmp(&a,&b,0x28)!=0||a.reserved2d!=b.reserved2d||a.steps!=b.steps)return false;
    }return true;
}
bool neuralCurrentsUnchanged(const State& a,const State& b){
    return same(a.condition.currentScale,b.condition.currentScale)
        &&same(a.condition.currentOffset,b.condition.currentOffset)&&same(a.recurrent,b.recurrent);
}
std::uint64_t fingerprint(const void* address,std::size_t bytes){
    const auto* p=static_cast<const std::uint8_t*>(address);std::uint64_t hash=1469598103934665603ull;
    for(std::size_t i=0;i<bytes;++i){hash^=p[i];hash*=1099511628211ull;}return hash;
}
// Explicit OWN preparation, not recovered Source defaults/prepare/model binding.
Fixture fixture(unsigned seed=0){
    Fixture f;auto& s=f.owner.value;std::memset(&s,0x5b,sizeof(s));
    for(unsigned i=0;i<16;++i){auto& n=node(s,i);
        n.mode=0;n.steps=0;n.remaining=0;n.dirty=0;n.target=n.current=.25f;
        n.increment=(float(i)+1.f)*.0001f;
        n.declaredDefault=-.77f+float(i)*.01f;n.minimum=-float(i+1);n.maximum=float(i+3);n.skew=.7f;
        for(unsigned j=0;j<n.reserved14.size();++j)n.reserved14[j]=std::byte(17+i+j);
        for(unsigned j=0;j<n.ownerBytes.size();++j)n.ownerBytes[j]=std::byte(91+i+j);
        for(unsigned j=0;j<n.reserved2d.size();++j)n.reserved2d[j]=std::byte(201+i+j);
    }
    s.publicD30[3].steps=256;s.audio[1].mode=2;
    constexpr float physical[]{.22f,.63f,.47f,.31f,-4.f};
    for(unsigned i=0;i<5;++i)s.publicD30[i].target=s.publicD30[i].current=s.mono[i].target=s.mono[i].current=physical[i];
    constexpr unsigned destination[]{0,3,1,2};
    for(unsigned i=0;i<4;++i)s.inner[destination[i]].target=s.inner[destination[i]].current=physical[i];
    s.audio[0].target=s.audio[0].current=-4;s.audio[1].target=s.audio[1].current=0;
    s.nativeCurrent={{.43f,.57f,.61f,.28f}};
    s.levels={f32(0x3e361887),.456f,f32(0x3f8f9e4d)};
    s.outputTiming={48000,20};s.polarityTiming={48000,100};
    s.outputGain={.2f,.3f,96};s.polarityGain={.8f,1,128};
    f.neural.value=data::makeInitialState(seed%2);return f;
}
// Independent interleaved source-static table, not read from production arrays.
constexpr std::uint32_t curveWords[]{0,0xc22e70a4,0x3dcccccd,0xc207999a,
    0x3e4ccccd,0xc12c28f6,0x3e99999a,0xc09570a4,0x3ecccccd,0xc02eb852,
    0x3f000000,0xbfe8f5c3,0x3f19999a,0xbf6b851f,0x3f333333,0xbea8f5c3,
    0x3f4ccccd,0xbcf5c28f,0x3f666666,0xbe0f5c29,0x3f800000,0};
std::array<float,22> curve(){std::array<float,22> result{};std::memcpy(result.data(),curveWords,sizeof(curveWords));return result;}
bool refTick(Node& n,float& value,bool force){return ownedStarReference::tick(&n,value,true,force?1u:0u);}
void refPublic(Owner& s,bool force){
    for(unsigned i=0;i<5;++i){float value;if(refTick(s.publicD30[i],value,force))ownedStarReference::target(&s.mono[i],value);}
}
void refMono(Owner& s,bool force){
    constexpr unsigned destination[]{0,3,1,2};
    for(unsigned i=0;i<5;++i){float value;if(!refTick(s.mono[i],value,force))continue;
        if(i==4)ownedStarReference::target(&s.audio[0],value);
        else ownedStarReference::target(&s.inner[destination[i]],value);
    }
}
void refInner(Owner& s,bool force){
    const auto points=curve();
    for(unsigned i=0;i<4;++i){float value;if(!refTick(s.inner[i],value,force))continue;
        s.nativeCurrent[i]=value;
        if(i==2)s.levels.compensationLinear=ownedMacGainExp10(ownedStarReference::master(value,points.data()));
    }
}
void refGain(Owner& s,unsigned index,float value){
    // OWN A64 gain routines use a separate168B carrier with raw20B tuples.
    std::array<std::uint8_t,168> carrier{};auto& gain=index?s.polarityGain:s.outputGain;
    const auto& timing=index?s.polarityTiming:s.outputTiming;const unsigned offset=index?0x94:0x80;
    const float tuple[]{timing.sampleRate,timing.smoothingMilliseconds,gain.current,gain.target,gain.remainingSamples};
    std::memcpy(carrier.data()+offset,tuple,sizeof(tuple));
    if(index)ownedMacGainPolarity(carrier.data(),value);else ownedMacGainDecibels(carrier.data(),value);
    std::memcpy(&gain,carrier.data()+offset+8,sizeof(gain));
}
void refAudio(Owner& s,bool force){
    for(unsigned i=0;i<2;++i){float value;if(refTick(s.audio[i],value,force))refGain(s,i,value);}
}
enum class Stage { all,public5,mono5,inner4,audio2 };
bool reference(Fixture& f,const Model& model,Stage stage){auto& s=f.owner.value;
    if(stage==Stage::all||stage==Stage::public5)refPublic(s,stage!=Stage::all);
    if(stage==Stage::all||stage==Stage::mono5)refMono(s,stage!=Stage::all);
    if(stage==Stage::all||stage==Stage::inner4){
        refInner(s,stage!=Stage::all);++referenceTicks;
        if(!mac::updateD30Condition(s.nativeCurrent,model,f.neural.value))return false;
    }
    if(stage==Stage::all||stage==Stage::audio2)refAudio(s,stage!=Stage::all);
    return true;
}
bool apply(Fixture& f,const Model& model,Stage stage){auto& s=f.owner.value;
    switch(stage){
        case Stage::all:++ownerTicks;return mac::advanceOwner32(s,model,f.neural.value);
        case Stage::public5:++forceCalls;return mac::forceOwnerPublic5(s);
        case Stage::mono5:++forceCalls;return mac::forceOwnerMono5(s);
        case Stage::inner4:++forceCalls;return mac::forceOwnerInner4(s,model,f.neural.value);
        case Stage::audio2:++forceCalls;return mac::forceOwnerOutputPolarity2(s);
    }return false;
}
void compare(Fixture& actual,Fixture& expected,const Model& model,Stage stage,std::uint64_t mode){
    bool refAccepted,accepted;{Observe observe;refAccepted=reference(expected,model,stage);accepted=apply(actual,model,stage);}
    expect(refAccepted&&accepted,"prepared entry and independent source-order routing accepted");
    expect(same(actual.owner.value,expected.owner.value),"every owner byte matches independent A64 node/curve/gain composition");
    expect(same(actual.neural.value,expected.neural.value),"all5504 neural bytes match explicit conditioner composition");
    expect(actual.owner.intact()&&actual.neural.intact()&&expected.owner.intact()&&expected.neural.intact(),"owner/neural redzones");
    expect(fpcr()==mode,"entry inherits and preserves FPCR");
}
void set(Fixture& actual,Fixture& expected,unsigned id,float value){
    bool accepted;{Observe observe;++setters;accepted=mac::setPublicNativePhysicalTarget(actual.owner.value,id,value);
        ownedStarReference::target(&expected.owner.value.publicD30[id],value);}
    expect(accepted&&same(actual.owner.value,expected.owner.value),"physical event matches independent A64 target bytes");
}
void forceStages(const Model& model,std::uint64_t mode){
    Fixture actual=fixture(1);auto& s=actual.owner.value;
    for(unsigned i=0;i<5;++i)s.publicD30[i].target=i==4?-3.f:(float(i)+1.f)*.17f;
    s.audio[1].target=1;const auto initial=s;const auto initialNeural=actual.neural.value;Fixture expected=actual;
    compare(actual,expected,model,Stage::public5,mode);
    expect(same(s.nativeCurrent,initial.nativeCurrent)&&same(s.levels,initial.levels)&&same(actual.neural.value,initialNeural),"public force stops at Mono targets");
    expect(s.publicD30[3].steps==256&&s.publicD30[3].remaining==0&&s.publicD30[3].increment==initial.publicD30[3].increment,"force snaps public Master and preserves steps256/increment");
    const auto beforeMono=s;compare(actual,expected,model,Stage::mono5,mode);
    expect(same(s.nativeCurrent,beforeMono.nativeCurrent)&&same(actual.neural.value,initialNeural),"Mono force stops before Raw4/conditioner");
    expect(bits(s.inner[0].target)==bits(s.publicD30[0].target)&&bits(s.inner[3].target)==bits(s.publicD30[1].target)
        &&bits(s.inner[1].target)==bits(s.publicD30[2].target)&&bits(s.inner[2].target)==bits(s.publicD30[3].target),"Mono physical targets route directly[0,3,1,2]");
    const auto beforeInner=s;compare(actual,expected,model,Stage::inner4,mode);
    expect(same(s.outputGain,beforeInner.outputGain)&&same(s.polarityGain,beforeInner.polarityGain),"inner force does not dispatch audio callbacks");
    expect(bits(s.levels.inputLinear)==bits(initial.levels.inputLinear)&&bits(s.levels.outputLinear)==bits(initial.levels.outputLinear),"Master delivery preserves explicit outer linear fields");
    expect(neuralCurrentsUnchanged(actual.neural.value,initialNeural),"conditioner preserves currents/hidden/recurrent scratch");
    const auto beforeAudio=s;compare(actual,expected,model,Stage::audio2,mode);
    expect(s.outputGain.current==beforeAudio.outputGain.current&&s.polarityGain.current==beforeAudio.polarityGain.current,"audio force schedules without consuming gain currents");
    expect(s.outputGain.remainingSamples==960&&s.polarityGain.remainingSamples==4800,"separate gain countdowns use explicit timings");
    expect(opaqueUnchanged(s,initial),"all16 nodes preserve descriptor/reserved/owner bytes and steps");
    const auto settled=s;compare(actual,expected,model,Stage::audio2,mode);
    expect(same(s.outputGain,settled.outputGain)&&same(s.polarityGain,settled.polarityGain),"forced gain duplicates do not restart countdowns");
}
void master256(const Model& model,std::uint64_t mode){
    for(unsigned which=0;which<3;++which){Fixture actual=fixture(which+10);auto& s=actual.owner.value;
        const float start=which==0?.001f:which==1?.003f:0.f,target=which==1?0.f:1.f;
        s.publicD30[3].target=s.publicD30[3].current=s.mono[3].target=s.mono[3].current=start;
        s.inner[2].target=s.inner[2].current=s.nativeCurrent[2]=start;
        Fixture expected=actual;const auto neuralBefore=actual.neural.value;const auto gainsBefore=s;
        set(actual,expected,3,target);
        for(unsigned tick=1;tick<=256;++tick){compare(actual,expected,model,Stage::all,mode);
            expect(s.publicD30[3].remaining==256-tick&&s.publicD30[3].dirty!=0,"only public Master has256 countdown and remains dirty after last FADD");
            expect(s.mono[3].steps==0&&s.mono[3].remaining==0&&s.inner[2].steps==0&&s.inner[2].remaining==0,"no second Master ramp in Mono/inner");
            expect(bits(s.nativeCurrent[2])==bits(s.publicD30[3].current),"every ramp current is delivered verbatim without clamp");
        }
        const auto beforeFinal=s;
        if(which<2){++rampResiduals;expect(bits(s.nativeCurrent[2])!=bits(target),"non-binary step fixture witnesses FADD residue before exact target");}
        else expect(bits(s.nativeCurrent[2])==bits(target),"binary-exact ramp already equals target at increment256");
        compare(actual,expected,model,Stage::all,mode);
        expect(bits(s.nativeCurrent[2])==bits(target)&&s.publicD30[3].dirty==0&&s.publicD30[3].remaining==0,"tick257 emits exact public target and clears dirty");
        if(which==2)expect(s.mono[3].dirty==0&&bits(s.mono[3].current)==bits(target)
            &&bits(s.mono[3].target)==bits(target)&&s.mono[3].increment==0
            &&same(s.inner,beforeFinal.inner)&&same(s.levels,beforeFinal.levels),"extra exact public emission recomputes clean Mono increment without an inner callback");
        expect(neuralCurrentsUnchanged(actual.neural.value,neuralBefore),"inactive257 ticks preserve all recurrence/current conditioning");
        expect(same(s.outputGain,gainsBefore.outputGain)&&same(s.polarityGain,gainsBefore.polarityGain),"inactive ticks never consume float gain countdowns");
    }
}
void duplicatesAndZeros(const Model& model,std::uint64_t mode){
    Fixture actual=fixture(30);Fixture expected=actual;set(actual,expected,3,1);
    for(unsigned tick=0;tick<32;++tick)compare(actual,expected,model,Stage::all,mode);
    const auto current=actual.owner.value.publicD30[3].current;
    expect(actual.owner.value.publicD30[3].remaining==224,"Master public is still dirty at tick32");
    set(actual,expected,3,1);
    expect(actual.owner.value.publicD30[3].remaining==256&&bits(actual.owner.value.publicD30[3].current)==bits(current),"dirty duplicate restarts256 from current, not a snapshot no-op");
    for(unsigned tick=0;tick<257;++tick)compare(actual,expected,model,Stage::all,mode);
    set(actual,expected,3,1);expect(actual.owner.value.publicD30[3].dirty==0,"clean duplicate leaves public dirty0");
    compare(actual,expected,model,Stage::all,mode);
    set(actual,expected,3,.7f);set(actual,expected,3,1);
    expect(actual.owner.value.publicD30[3].dirty!=0&&actual.owner.value.publicD30[3].remaining==256,"changed then restored target retains dirty event");
    compare(actual,expected,model,Stage::all,mode);
    // Compare-equal signedzero targets update raw target bits without inventing
    // an event; an existing dirty byte still propagates the signedzero current.
    for(auto* f:{&actual,&expected}){
        f->owner.value.publicD30[0].target=f->owner.value.publicD30[0].current=0;
        f->owner.value.publicD30[0].dirty=0;
    }
    set(actual,expected,0,-0.f);expect(actual.owner.value.publicD30[0].dirty==0&&bits(actual.owner.value.publicD30[0].target)==0x80000000u,"clean signedzero duplicate stores bits without creating dirty");
    const auto rawBefore=actual.owner.value.nativeCurrent;compare(actual,expected,model,Stage::all,mode);
    expect(same(rawBefore,actual.owner.value.nativeCurrent),"clean signedzero change does not emit callback");
    actual.owner.value.publicD30[0].dirty=expected.owner.value.publicD30[0].dirty=0x80;
    set(actual,expected,0,-0.f);compare(actual,expected,model,Stage::all,mode);
    expect(bits(actual.owner.value.nativeCurrent[0])==0x80000000u,"dirty signedzero is delivered through both direct stages");
}
void warmAndClean(const Model& model,std::uint64_t mode){
    for(unsigned stream=0;stream<6;++stream){Fixture actual=fixture(100+stream);auto& s=actual.owner.value;
        s.publicD30[0].current=.3f;s.publicD30[0].target=.6f;s.publicD30[0].increment=.03f;s.publicD30[0].remaining=3;s.publicD30[0].dirty=0x80;
        s.mono[1].remaining=2;s.mono[1].increment=.02f;s.mono[1].dirty=1;
        s.inner[1].remaining=3;s.inner[1].increment=.01f;s.inner[1].dirty=2;
        s.audio[1].target=1;s.audio[1].remaining=7;s.audio[1].dirty=4;
        const auto initial=s;const auto initialNeural=actual.neural.value;Fixture expected=actual;
        for(unsigned block=0;block<40;++block){
            if(block>=4){const unsigned id=(block+stream)%5;
                const float value=id==4?float(int(block%13)-6):float((block*7+stream)%101)*.01f;
                set(actual,expected,id,value);
            }
            compare(actual,expected,model,Stage::all,mode);
            if(block==0)expect(s.publicD30[0].remaining==2&&s.mono[1].remaining==1&&s.inner[1].remaining==2,"warm remaining>0 advances even at steps0");
            expect(opaqueUnchanged(s,initial)&&neuralCurrentsUnchanged(actual.neural.value,initialNeural),"warm inactive stream preserves opaque bytes and entire recurrence");
        }
        expect(!same(actual.neural.value.condition.targetScale,initialNeural.condition.targetScale),"inactive control ticks update target conditioning");
    }
    Fixture clean=fixture(401);const auto before=clean;Fixture expected=clean;
    compare(clean,expected,model,Stage::all,mode);
    expect(same(clean.owner.value,before.owner.value),"all clean nodes preserve deliberately different Raw4/comp, no invented emission");
    expect(!same(clean.neural.value.features,before.neural.value.features)&&neuralCurrentsUnchanged(clean.neural.value,before.neural.value),"conditioner runs unconditionally with all nodes clean");
    Fixture right=fixture(402);const auto rightBefore=right;set(clean,expected,1,.9f);compare(clean,expected,model,Stage::all,mode);
    expect(same(right,rightBefore),"independent prepared owners share no mutable state");
}
void rejectAll(const Fixture& bad,const Model& model){
    for(unsigned operation=0;operation<6;++operation){Fixture f=bad;const auto before=f;bool accepted;
        {Observe observe;if(operation==0){++setters;accepted=mac::setPublicNativePhysicalTarget(f.owner.value,0,.5f);}
            else accepted=apply(f,model,Stage(operation-1));}++rejections;
        expect(!accepted&&same(f,before),"every entry rejects invalid prepared profile/operational field atomically");
    }
}
void rejectTick(Fixture& f,const Model& model,const char* message,Stage stage=Stage::all){
    const auto before=f;bool accepted;{Observe observe;accepted=apply(f,model,stage);}++rejections;
    expect(!accepted&&same(f,before)&&f.owner.intact()&&f.neural.intact(),message);
}
void guards(const Model& model,std::uint64_t mode){
    const Fixture valid=fixture(500);const float maximum=std::numeric_limits<float>::max();
    for(unsigned id:{5u,24u,0xffffffffu}){Fixture f=valid;const auto before=f;bool accepted;
        {Observe observe;++setters;accepted=mac::setPublicNativePhysicalTarget(f.owner.value,id,.5f);}++rejections;
        expect(!accepted&&same(f,before),"invalid public ID rejects before reassignment");}
    for(unsigned i=0;i<16;++i){Fixture bad=valid;node(bad.owner.value,i).mode^=4u;rejectAll(bad,model);
        bad=valid;node(bad.owner.value,i).steps+=1;rejectAll(bad,model);}
    for(float invalid:{f32(0x7fc12345),INFINITY,-INFINITY}){
        for(unsigned i=0;i<16;++i)for(unsigned field=0;field<3;++field){Fixture bad=valid;auto& n=node(bad.owner.value,i);
            (field==0?n.target:field==1?n.current:n.increment)=invalid;rejectAll(bad,model);}
        for(unsigned i=0;i<17;++i){Fixture bad=valid;auto& s=bad.owner.value;
            if(i<4)s.nativeCurrent[i]=invalid;
            else if(i==4)s.levels.inputLinear=invalid;else if(i==5)s.levels.compensationLinear=invalid;else if(i==6)s.levels.outputLinear=invalid;
            else if(i==7)s.outputTiming.sampleRate=invalid;else if(i==8)s.outputTiming.smoothingMilliseconds=invalid;
            else if(i==9)s.polarityTiming.sampleRate=invalid;else if(i==10)s.polarityTiming.smoothingMilliseconds=invalid;
            else if(i==11)s.outputGain.current=invalid;else if(i==12)s.outputGain.target=invalid;else if(i==13)s.outputGain.remainingSamples=invalid;
            else if(i==14)s.polarityGain.current=invalid;else if(i==15)s.polarityGain.target=invalid;else s.polarityGain.remainingSamples=invalid;
            rejectAll(bad,model);
        }
        for(unsigned id=0;id<5;++id){Fixture f=valid;const auto before=f;bool accepted;
            {Observe observe;++setters;accepted=mac::setPublicNativePhysicalTarget(f.owner.value,id,invalid);}++rejections;
            expect(!accepted&&same(f,before),"nonfinite event rejected without mutation");}
    }
    {
        Fixture f=valid;f.owner.value.publicD30[0].current=-maximum;const auto before=f;bool accepted;
        {Observe observe;++setters;accepted=mac::setPublicNativePhysicalTarget(f.owner.value,0,maximum);}++rejections;
        expect(!accepted&&same(f,before),"finite setter subtraction overflow rejects before any byte write");
    }
    {Fixture f=valid;auto& n=f.owner.value.publicD30[0];n.current=n.increment=maximum;n.remaining=1;n.dirty=1;
        rejectTick(f,model,"FADD overflow rejects before any real owner/neural mutation");}
    {Fixture f=valid;auto& n=f.owner.value.publicD30[2];n.target=n.current=maximum;n.dirty=1;f.owner.value.mono[2].current=-maximum;
        rejectTick(f,model,"downstream increment overflow rejects earlier staged public callbacks too");}
    {Fixture f=valid,expected=f;set(f,expected,0,.9f);set(f,expected,4,maximum);
        rejectTick(f,model,"late exp10f failure rolls back public/Mono/inner and never mutates neural");}
    {Fixture f=valid;auto& s=f.owner.value;s.audio[0].target=6;s.audio[0].dirty=1;s.audio[1].target=1;s.audio[1].dirty=1;
        s.polarityTiming={maximum,maximum};rejectTick(f,model,"Audio1 timing overflow rolls back earlier successful output scheduling and all neural state");
        rejectTick(f,model,"forced Audio1 rejection rolls back entire audio force",Stage::audio2);}
    {Fixture f=valid;auto& s=f.owner.value;s.publicD30[0].declaredDefault=f32(0x7fc12345);s.inner[3].skew=INFINITY;
        const auto before=s;Fixture expected=f;compare(f,expected,model,Stage::all,mode);
        expect(opaqueUnchanged(s,before),"unused nonfinite descriptor metadata is opaque and remains bitwise unchanged");}
    {Fixture f=valid,expected=f;set(f,expected,4,-maximum);compare(f,expected,model,Stage::all,mode);
        expect(f.owner.value.outputGain.target==0,"finite output underflow to zero is accepted without clamp");}
    expect(fpcr()==mode,"all guard paths preserve FPCR");
}
float multiply(float a,float b){float result;asm volatile("fmul %s[r],%s[a],%s[b]":[r]"=w"(result):[a]"w"(a),[b]"w"(b));return result;}
void independentGain(float* samples,GainState& gain){
    std::array<float,3> raw{{gain.current,gain.target,gain.remainingSamples}};
    ownedMacMonoGain::process(samples,raw.data());gain={raw[0],raw[1],raw[2]};
}
void referenceActive(const float* input,float* output,Fixture& f,const Model& model){auto& s=f.owner.value;
    for(unsigned i=0;i<32;++i)output[i]=multiply(input[i],s.levels.inputLinear);
    expect(mac::updateD30Condition(s.nativeCurrent,model,f.neural.value),"explicit active conditioner accepts");
    mac::processD30CoreBlock32(output,output,model,f.neural.value);
    for(unsigned i=0;i<32;++i)output[i]=multiply(output[i],s.levels.compensationLinear);
    for(unsigned i=0;i<32;++i)output[i]=multiply(output[i],s.levels.outputLinear);
    independentGain(output,s.outputGain);independentGain(output,s.polarityGain);
}
void controlToActive(const Model& model,std::uint64_t mode){
    for(unsigned stream=0;stream<4;++stream){Fixture actual=fixture(600+stream),expected=actual;
        Guarded<std::array<float,48>> input,output,refOutput;
        for(unsigned block=0;block<32;++block){
            const unsigned id=(block+stream)%5;
            set(actual,expected,id,id==4?float(int(block%9)-4):float((block*13+stream)%101)*.01f);
            if(block%7==0){actual.owner.value.audio[1].target=expected.owner.value.audio[1].target=float((block/7)%2);
                actual.owner.value.audio[1].dirty=expected.owner.value.audio[1].dirty=1;}
            const auto before=actual;compare(actual,expected,model,Stage::all,mode);
            if(block%5<2){++inactiveBlocks;expect(neuralCurrentsUnchanged(actual.neural.value,before.neural.value),"inactive control/audio transitions preserve recurrence");continue;}
            input.value.fill(-123.f);output.value.fill(321.f);refOutput.value=output.value;
            const unsigned offset=stream;for(unsigned i=0;i<32;++i)input.value[offset+i]=float(int((i*17+block*3)%97)-48)*.0003f;
            const auto beforeInput=input.value;const bool inPlace=(block%2)!=0;
            if(inPlace)output.value=refOutput.value=input.value;
            const auto beforeOutput=output.value;const float* source=inPlace?output.value.data()+offset:input.value.data()+offset;
            bool accepted;{Observe observe;
                referenceActive(beforeInput.data()+offset,refOutput.value.data()+offset,expected,model);
                auto& s=actual.owner.value;
                accepted=mac::processD30ActiveBlock32(source,output.value.data()+offset,s.nativeCurrent,s.levels,model,
                    actual.neural.value,s.outputGain,s.polarityGain);
            }++activeBlocks;
            expect(accepted&&same(output.value,refOutput.value),"control-to-active32 audio matches independent multiplies/MonoGain plus qualified neural leaves");
            expect(same(actual.owner.value,expected.owner.value)&&same(actual.neural.value,expected.neural.value),"all owner/neural/gain bytes match after active block");
            bool tail=true;for(unsigned i=0;i<48;++i)if(i<offset||i>=offset+32)tail&=bits(output.value[i])==bits(beforeOutput[i]);
            expect(tail&&same(input.value,beforeInput)&&input.intact()&&output.intact()&&refOutput.intact(),"four audio alignments, in-place/disjoint buffers and tails preserved");
            expect(actual.owner.intact()&&actual.neural.intact()&&expected.owner.intact()&&expected.neural.intact()&&fpcr()==mode,"active composition object redzones and FPCR");
        }
    }
}
} // namespace
void* operator new(std::size_t n){if(countHeap.load(std::memory_order_relaxed))++news;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(countHeap.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){
    RestoreFp restore;Guarded<Model> model;data::makeModel(0,model.value);const auto modelBefore=fingerprint(&model.value,sizeof(model.value));
    for(const std::uint64_t mode:{std::uint64_t(0),std::uint64_t(0x01000000)}){
        fpcr(mode);expect(fpcr()==mode,"caller configures FPCR0/FZ1");
        phase="force stages";forceStages(model.value,mode);
        phase="Master256";master256(model.value,mode);
        phase="duplicate events and zeros";duplicatesAndZeros(model.value,mode);
        phase="warm and clean";warmAndClean(model.value,mode);
        phase="guards";guards(model.value,mode);
        phase="control to active";controlToActive(model.value,mode);
    }
    expect(model.intact()&&fingerprint(&model.value,sizeof(model.value))==modelBefore,"entire model immutable and guarded");
    expect(news==0&&deletes==0,"zero observed ordinary C++ new/delete in owner/reference/active entries");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"owner_tick_entries\":%llu,\"reference_conditioner_ticks\":%llu,\"force_entries\":%llu,\"public_setter_entries\":%llu,\"rejection_entries\":%llu,\"active_blocks\":%llu,\"inactive_transition_blocks\":%llu,\"ramp_residue_witnesses\":%llu,\"failures\":%llu,\"new\":%llu,\"delete\":%llu,\"owner_bytes\":%zu,\"neural_bytes\":%zu,\"fpcr_modes\":[0,16777216],\"qualification\":\"owned_prepared_d30_control_and_active_compositions\",\"new_original_calls\":0}\n",
        failures?"false":"true",checks,ownerTicks,referenceTicks,forceCalls,setters,rejections,activeBlocks,inactiveBlocks,rampResiduals,failures,news.load(),deletes.load(),sizeof(Owner),sizeof(State));
    return failures?1:0;
}
