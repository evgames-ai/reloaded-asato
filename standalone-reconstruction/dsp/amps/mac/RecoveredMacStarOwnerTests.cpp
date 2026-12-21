#include "RecoveredMacStarOwner.hpp"
#include "RecoveredMacStarControlMapping.hpp"
#include "MacStarParameterOwnedA64.hpp"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error Prepared Mac Star owner tests require Apple ARM64.
#endif
namespace {
namespace mac=reloaded::dsp::amps::mac;
using reloaded::dsp::amps::StarModelData;
using mac::StarOwnerState;using mac::StarCoreState;using mac::StarParameter64;
#include "../StarModelData.inc"
std::atomic<bool> countHeap{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,ownerTicks=0,referenceTicks=0,forceCalls=0,rejections=0;
const char* phase="startup";
float f32(std::uint32_t word){float value;std::memcpy(&value,&word,4);return value;}
std::uint32_t bits(float value){std::uint32_t word;std::memcpy(&word,&value,4);return word;}
std::uint64_t fpcr(){std::uint64_t x;asm volatile("mrs %0, fpcr":"=r"(x));return x;}
void fpcr(std::uint64_t x){asm volatile("msr fpcr, %0"::"r"(x):"memory");}
struct RestoreFp {std::uint64_t saved=fpcr();~RestoreFp(){fpcr(saved);}};
void expect(bool ok,const char* message){++checks;if(!ok){++failures;if(failures<16)std::fprintf(stderr,"FAIL [%s] %s\n",phase,message);}}
template<class T>bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof(T))==0;}
template<class T>struct Guarded {
    std::array<std::uint8_t,64> prefix;T value{};std::array<std::uint8_t,64> suffix;
    Guarded(){prefix.fill(0x93);suffix.fill(0x6d);}
    bool intact()const{for(auto b:prefix)if(b!=0x93)return false;for(auto b:suffix)if(b!=0x6d)return false;return true;}
};
struct Fixture {Guarded<StarOwnerState> owner;Guarded<StarCoreState> neural;};
StarParameter64& node(StarOwnerState& s,unsigned index){
    if(index<8)return s.publicStar[index];index-=8;
    if(index<8)return s.mono[index];index-=8;
    if(index<7)return s.inner[index];return s.audio[index-7];
}
const StarParameter64& node(const StarOwnerState& s,unsigned index){
    return node(const_cast<StarOwnerState&>(s),index);
}
bool opaqueUnchanged(const StarOwnerState& s,const StarOwnerState& before){
    for(unsigned i=0;i<25;++i){const auto& a=node(s,i);const auto& b=node(before,i);
        if(std::memcmp(&a,&b,0x28)!=0||a.reserved2d!=b.reserved2d||a.steps!=b.steps)return false;
    }return true;
}
std::uint64_t fingerprint(const void* address,std::size_t bytes){
    auto* p=static_cast<const std::uint8_t*>(address);std::uint64_t h=1469598103934665603ull;
    for(std::size_t i=0;i<bytes;++i){h^=p[i];h*=1099511628211ull;}return h;
}
// OWN explicit fixture, not a constructor, source prepare or recovered defaults.
Fixture fixture(unsigned seed=0){
    Fixture f;auto& s=f.owner.value;
    for(unsigned i=0;i<25;++i){auto& n=node(s,i);
        n.mode=0;n.steps=0;n.remaining=0;n.dirty=0;n.target=n.current=.25f;
        n.increment=(float(i)+1.f)*.0001f;
        n.declaredDefault=-.77f+float(i)*.01f;n.minimum=-float(i+1);n.maximum=float(i+3);n.skew=.7f;
        for(unsigned j=0;j<n.reserved14.size();++j)n.reserved14[j]=std::byte(17+i+j);
        for(unsigned j=0;j<n.ownerBytes.size();++j)n.ownerBytes[j]=std::byte(91+i+j);
        for(unsigned j=0;j<n.reserved2d.size();++j)n.reserved2d[j]=std::byte(201+i+j);
    }
    s.publicStar[6].mode=s.mono[6].mode=1;s.mono[1].steps=96;s.audio[1].mode=2;
    constexpr float physical[]{.5f,.3f,.4f,.6f,.2f,.7f,0,0};
    for(unsigned i=0;i<8;++i){s.publicStar[i].target=s.publicStar[i].current=physical[i];
        s.mono[i].target=s.mono[i].current=physical[i];}
    float gain;expect(mac::starGainTargetFromPhysical(.5f,gain),"fixture gain mapper finite");
    const float native[]{gain,.4f,.6f,.2f,.7f,.3f,0};
    for(unsigned i=0;i<7;++i)s.inner[i].target=s.inner[i].current=native[i];
    for(auto& n:s.audio)n.target=n.current=0;
    s.nativeCurrent={{.61f,.21f,.62f,.31f,.28f,.41f,.75f}};s.compensationLinear=.456f;
    s.outputTiming={48000,20};s.polarityTiming={48000,100};
    s.outputGain={.2f,.3f,288};s.polarityGain={.6f,1,512};
    std::uint32_t random=0x3726d5a1u+seed*7919u;
    auto fill=[&](auto& values,float scale){for(auto& x:values){random=random*1664525u+1013904223u;x=(float(random>>8)*0x1p-23f-1.f)*scale;}};
    auto& n=f.neural.value;
    fill(n.condition.targetScale,.5f);fill(n.condition.targetOffset,.3f);
    fill(n.condition.currentScale,.5f);fill(n.condition.currentOffset,.2f);
    fill(n.recurrent.hidden,.15f);fill(n.recurrent.scratch,.2f);fill(n.features,.2f);fill(n.hyperScratch,.25f);
    return f;
}
enum class Stage { all,public8,mono8,inner7,audio2 };
// Independent OWN A64 node operations plus a deliberately source-order manual
// routing reference. Qualified math leaves are dependencies, not new originals.
bool refTick(StarParameter64& n,float& value,bool force){return ownedStarReference::tick(&n,value,true,force?1u:0u);}
void refPublic(StarOwnerState& s,bool force){
    for(unsigned i=0;i<8;++i){float value;if(refTick(s.publicStar[i],value,force))ownedStarReference::target(&s.mono[i],value);}
}
bool refMono(StarOwnerState& s,bool force){
    constexpr unsigned destination[]{0,5,1,2,3,4,6};
    for(unsigned i=0;i<8;++i){float value;if(!refTick(s.mono[i],value,force))continue;
        if(i==7){ownedStarReference::target(&s.audio[0],value);continue;}
        if(i==0){float mapped;if(!mac::starGainTargetFromPhysical(value,mapped))return false;value=mapped;}
        ownedStarReference::target(&s.inner[destination[i]],value);
    }return true;
}
bool refInner(StarOwnerState& s,bool force){
    for(unsigned i=0;i<7;++i){float value;if(!refTick(s.inner[i],value,force))continue;
        s.nativeCurrent[i]=value;
        if(i==5){mac::StarMasterLinear master;if(!mac::macStarMasterLinearFromCurrent(value,master))return false;s.compensationLinear=master.linearGain;}
    }return true;
}
bool refAudio(StarOwnerState& s,bool force){
    float value;
    if(refTick(s.audio[0],value,force)&&mac::setMacGainDecibels(s.outputGain,s.outputTiming,value)==mac::GainControlUpdate::rejected)return false;
    if(refTick(s.audio[1],value,force)&&mac::setMacGainPolarity(s.polarityGain,s.polarityTiming,value)==mac::GainControlUpdate::rejected)return false;
    return true;
}
bool reference(StarOwnerState& s,StarCoreState& n,Stage stage){
    if(stage==Stage::all||stage==Stage::public8)refPublic(s,stage!=Stage::all);
    if((stage==Stage::all||stage==Stage::mono8)&&!refMono(s,stage!=Stage::all))return false;
    if(stage==Stage::all||stage==Stage::inner7){
        if(!refInner(s,stage!=Stage::all)||!mac::updateStarCondition(s.nativeCurrent,modelData,n))return false;
        ++referenceTicks;
    }
    if((stage==Stage::all||stage==Stage::audio2)&&!refAudio(s,stage!=Stage::all))return false;
    return true;
}
bool apply(Fixture& f,Stage stage){auto& s=f.owner.value;
    switch(stage){
        case Stage::all:++ownerTicks;return mac::advanceOwner32(s,modelData,f.neural.value);
        case Stage::public8:++forceCalls;return mac::forceOwnerPublic8(s);
        case Stage::mono8:++forceCalls;return mac::forceOwnerMono8(s);
        case Stage::inner7:++forceCalls;return mac::forceOwnerInner7(s,modelData,f.neural.value);
        case Stage::audio2:++forceCalls;return mac::forceOwnerOutputPolarity2(s);
    }return false;
}
void compare(Fixture& actual,Fixture& expected,Stage stage,std::uint64_t mode){
    countHeap=true;const bool referenceAccepted=reference(expected.owner.value,expected.neural.value,stage);
    if(!referenceAccepted){countHeap=false;expect(false,"admitted reference stops on any rejected leaf, without using a fallback result");return;}
    const bool accepted=apply(actual,stage);countHeap=false;
    expect(referenceAccepted,"admitted source-order reference accepted every leaf");
    expect(accepted,"prepared stage accepted");
    expect(same(actual.owner.value,expected.owner.value),"all1672 owner bytes match independent A64/routing composition");
    expect(same(actual.neural.value,expected.neural.value),"all1424 neural words match explicit source-order conditioner composition");
    expect(actual.owner.intact()&&actual.neural.intact()&&expected.owner.intact()&&expected.neural.intact(),"owner/neural canaries");
    expect(fpcr()==mode,"owner inherits and preserves FPCR");
}
void set(Fixture& actual,Fixture& expected,unsigned id,float value){
    countHeap=true;const bool accepted=mac::setPublicNativePhysicalTarget(actual.owner.value,id,value);ownedStarReference::target(&expected.owner.value.publicStar[id-5],value);countHeap=false;
    expect(accepted,"finite physical event accepted without new quantization");
    expect(same(actual.owner.value,expected.owner.value),"public event matches independent A64 setter bytes");
}
bool neuralCurrentsUnchanged(const StarCoreState& a,const StarCoreState& b){
    return same(a.condition.currentScale,b.condition.currentScale)&&same(a.condition.currentOffset,b.condition.currentOffset)&&same(a.recurrent,b.recurrent);
}
void forceStages(std::uint64_t mode){
    Fixture actual=fixture(1);auto& s=actual.owner.value;
    for(unsigned i=0;i<8;++i)s.publicStar[i].target=i==6?1.25f:(i==7?-3.f:(float(i)+1.f)*.1f);
    s.audio[1].target=1;
    const auto initial=s;const auto initialNeural=actual.neural.value;Fixture expected=actual;
    compare(actual,expected,Stage::public8,mode);
    expect(s.nativeCurrent==initial.nativeCurrent&&s.compensationLinear==initial.compensationLinear&&same(actual.neural.value,initialNeural),"public force dirty0 emits only to mono, no implicit downstream force");
    for(unsigned i=0;i<8;++i)expect(s.publicStar[i].increment==initial.publicStar[i].increment,"public force preserves stale increments");
    const auto beforeMono=s;compare(actual,expected,Stage::mono8,mode);
    expect(s.nativeCurrent==beforeMono.nativeCurrent&&same(actual.neural.value,initialNeural),"mono force dirty0 feeds inner/output targets only");
    expect(s.mono[1].current==s.publicStar[1].target&&s.mono[1].remaining==0&&s.mono[1].steps==96,"mono force snaps Master without resetting steps96");
    expect(s.mono[1].increment==beforeMono.mono[1].increment,"mono force preserves stale Master increment");
    const auto gainsBefore=s;compare(actual,expected,Stage::inner7,mode);
    expect(s.nativeCurrent[6]==1.25f,"raw Eq float preserved without enum rounding or division");
    expect(same(s.outputGain,gainsBefore.outputGain)&&same(s.polarityGain,gainsBefore.polarityGain),"inner force does not implicitly dispatch audio stage");
    expect(neuralCurrentsUnchanged(actual.neural.value,initialNeural),"inner conditioner preserves current condition/hidden/recurrent scratch");
    const auto beforeAudio=s;compare(actual,expected,Stage::audio2,mode);
    expect(s.outputGain.current==beforeAudio.outputGain.current&&s.polarityGain.current==beforeAudio.polarityGain.current,"audio force schedules without advancing audio currents");
    expect(s.outputGain.remainingSamples==960&&s.polarityGain.remainingSamples==4800,"output and polarity timers use explicit20/100ms");
    expect(opaqueUnchanged(s,initial),"all25 metadata/ownerBytes/reserves/steps preserved by all stage forces");
    const auto settled=s;compare(actual,expected,Stage::audio2,mode);
    expect(same(s.outputGain,settled.outputGain)&&same(s.polarityGain,settled.polarityGain),"forced duplicate callbacks do not restart unchanged gain targets");
}
void master96(std::uint64_t mode){
    for(unsigned which=0;which<2;++which){
        Fixture actual=fixture(which+10);auto& s=actual.owner.value;
        const float start=which?.003f:.001f,target=which?0.f:1.f;
        s.publicStar[1].target=s.publicStar[1].current=start;s.mono[1].target=s.mono[1].current=start;
        s.inner[5].target=s.inner[5].current=start;s.nativeCurrent[5]=start;
        Fixture expected=actual;const auto neuralBefore=actual.neural.value;const auto gainBefore=s;
        set(actual,expected,6,target);
        for(unsigned tick=1;tick<=97;++tick){
            compare(actual,expected,Stage::all,mode);
            if(tick<=96)expect(s.mono[1].remaining==96-tick&&s.mono[1].dirty!=0,"Master96 remaining and dirty persist through increment96");
            if(tick==96){
                expect(bits(s.mono[1].current)==(which?0xb01e0000u:0x3f800004u),"tick96 matches source-static exact negative/positive overshoot bits");
                expect(bits(s.nativeCurrent[5])==bits(s.mono[1].current),"nativeCurrent5 is emitted Master current without clamp");
            }
            if(tick==97)expect(bits(s.nativeCurrent[5])==bits(target)&&s.mono[1].remaining==0&&s.mono[1].dirty==0,"tick97 emits exact target and clears dirty");
        }
        expect(neuralCurrentsUnchanged(actual.neural.value,neuralBefore),"inactive97 ticks never advance neural currents/hidden");
        expect(same(s.outputGain,gainBefore.outputGain)&&same(s.polarityGain,gainBefore.polarityGain),"inactive97 ticks never consume gain countdown");
    }
}
void duplicateEvents(std::uint64_t mode){
    Fixture actual=fixture(30);Fixture expected=actual;
    set(actual,expected,6,1);
    for(unsigned i=0;i<32;++i)compare(actual,expected,Stage::all,mode);
    const auto remaining=actual.owner.value.mono[1].remaining;
    set(actual,expected,6,1); // public clean duplicate: no event is invented.
    compare(actual,expected,Stage::all,mode);
    expect(actual.owner.value.mono[1].remaining==remaining-1,"clean duplicate public setter does not restart mono Master96");
    // Two real changed targets before a tick restore the previous target but
    // retain dirty. The next public emission really does restart mono96.
    set(actual,expected,6,.7f);set(actual,expected,6,1);
    expect(actual.owner.value.publicStar[1].dirty!=0,"dirty OR preserves changed-then-restored event");
    compare(actual,expected,Stage::all,mode);
    expect(actual.owner.value.mono[1].remaining==95,"real dirty duplicate forwarded once restarts96 then advances once");
    const auto before=actual.owner.value.publicStar;
    for(unsigned i=0;i<5;++i)compare(actual,expected,Stage::all,mode);
    expect(same(actual.owner.value.publicStar,before),"control ticks do not poll/reapply clean public setters");
}
void warmStreams(std::uint64_t mode){
    const auto modelBefore=fingerprint(&modelData,sizeof(modelData));
    for(unsigned channel=0;channel<8;++channel){
        Fixture actual=fixture(100+channel);auto& s=actual.owner.value;
        // Warm histories with remaining>0 at steps0 are legal raw states.
        s.publicStar[0].current=.3f;s.publicStar[0].target=.6f;s.publicStar[0].increment=.03f;s.publicStar[0].remaining=3;s.publicStar[0].dirty=0x80;
        s.mono[0].current=.4f;s.mono[0].remaining=2;s.mono[0].increment=.02f;s.mono[0].dirty=1;
        s.inner[2].remaining=3;s.inner[2].increment=.01f;s.inner[2].dirty=2;
        s.audio[1].target=1;s.audio[1].remaining=7;s.audio[1].dirty=4;
        const auto immutable=s;const auto currents=actual.neural.value;Fixture expected=actual;
        // Consume these warm steps0 histories before introducing new targets.
        // New targets intentionally preserve old remaining; combining them
        // can move physical gain outside the frozen mapper's admitted[0,1]
        // domain. That transition belongs to the rejection corpus below.
        for(unsigned block=0;block<4;++block)compare(actual,expected,Stage::all,mode);
        expect(s.publicStar[0].remaining==0&&s.mono[0].remaining==0&&s.inner[2].remaining==0,"warm steps0 counters are actually consumed before new events");
        for(unsigned block=0;block<24;++block){
            const unsigned id=5+(block+channel)%8;
            const float value=id==12?float(int(block%13)-6):(id==11?float(block%5)*.375f:float((block*7+channel)%101)*.01f);
            set(actual,expected,id,value);compare(actual,expected,Stage::all,mode);
            expect(opaqueUnchanged(s,immutable),"warm stream preserves every node's metadata/opaque/steps");
            expect(neuralCurrentsUnchanged(actual.neural.value,currents),"owner-only warm stream never advances recurrence/current conditioning");
        }
        expect(!same(actual.neural.value.condition.targetScale,currents.condition.targetScale),"inactive target condition changes with public controls");
        expect(!same(actual.neural.value.features,currents.features),"inactive features are recomputed");
        expect(s.outputGain.current==immutable.outputGain.current&&s.polarityGain.current==immutable.polarityGain.current,"inactive output/polarity currents unchanged throughout warm stream");
        const auto gainScheduled=s;
        for(unsigned block=0;block<4;++block)compare(actual,expected,Stage::all,mode);
        expect(same(s.outputGain,gainScheduled.outputGain)&&same(s.polarityGain,gainScheduled.polarityGain),"clean inactive ticks never decrement scheduled output/polarity remaining");
    }
    expect(fingerprint(&modelData,sizeof(modelData))==modelBefore,"all model words immutable");
    Fixture left=fixture(400),right=fixture(401);const Fixture rightBefore=right;
    expect(mac::setPublicNativePhysicalTarget(left.owner.value,7,.9f)&&mac::advanceOwner32(left.owner.value,modelData,left.neural.value),"left channel independent event/tick");++ownerTicks;
    expect(same(right.owner.value,rightBefore.owner.value)&&same(right.neural.value,rightBefore.neural.value),"separate prepared channels share no mutable state");
}
void rejectAll(const Fixture& bad){
    for(unsigned operation=0;operation<6;++operation){Fixture f=bad;const auto before=f;
        bool accepted;countHeap=true;
        if(operation==0)accepted=mac::setPublicNativePhysicalTarget(f.owner.value,5,.5f);
        else accepted=apply(f,Stage(operation-1));
        countHeap=false;++rejections;
        expect(!accepted,"invalid prepared input rejected by every stage entry");
        expect(same(f.owner.value,before.owner.value)&&same(f.neural.value,before.neural.value)&&f.owner.intact()&&f.neural.intact(),"rejection leaves entire owner/neural/redzones unchanged");
    }
}
void guards(std::uint64_t mode){
    const Fixture valid=fixture(500);
    for(unsigned id:{0u,4u,13u,0xffffffffu}){Fixture f=valid;const auto before=f;
        expect(!mac::setPublicNativePhysicalTarget(f.owner.value,id,.5f)&&same(f.owner.value,before.owner.value),"invalid public ID rejected without reassignment");++rejections;
    }
    for(float value:{-.001f,1.001f})for(unsigned id=5;id<=10;++id){Fixture f=valid;const auto before=f;
        expect(!mac::setPublicNativePhysicalTarget(f.owner.value,id,value)&&same(f.owner.value,before.owner.value),"own physical knob range guard is atomic");++rejections;
    }
    for(float value:{-.001f,2.001f}){Fixture f=valid;const auto before=f;
        expect(!mac::setPublicNativePhysicalTarget(f.owner.value,11,value)&&same(f.owner.value,before.owner.value),"own raw Eq physical range guard is atomic");++rejections;
    }
    for(unsigned i=0;i<25;++i){Fixture bad=valid;node(bad.owner.value,i).mode^=4u;rejectAll(bad);
        bad=valid;node(bad.owner.value,i).steps+=1;rejectAll(bad);
    }
    for(float invalid:{std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity()}){
        for(unsigned i=0;i<25;++i)for(unsigned field=0;field<3;++field){Fixture bad=valid;auto& n=node(bad.owner.value,i);
            (field==0?n.target:field==1?n.current:n.increment)=invalid;rejectAll(bad);}
        for(unsigned i=0;i<18;++i){Fixture bad=valid;auto& s=bad.owner.value;
            if(i<7)s.nativeCurrent[i]=invalid;
            else if(i==7)s.compensationLinear=invalid;
            else if(i==8)s.outputTiming.sampleRate=invalid;
            else if(i==9)s.outputTiming.smoothingMilliseconds=invalid;
            else if(i==10)s.polarityTiming.sampleRate=invalid;
            else if(i==11)s.polarityTiming.smoothingMilliseconds=invalid;
            else if(i==12)s.outputGain.current=invalid;
            else if(i==13)s.outputGain.target=invalid;
            else if(i==14)s.outputGain.remainingSamples=invalid;
            else if(i==15)s.polarityGain.current=invalid;
            else if(i==16)s.polarityGain.target=invalid;
            else s.polarityGain.remainingSamples=invalid;
            rejectAll(bad);
        }
        for(unsigned id=5;id<=12;++id){Fixture f=valid;const auto before=f;
            expect(!mac::setPublicNativePhysicalTarget(f.owner.value,id,invalid)&&same(f.owner.value,before.owner.value),"nonfinite physical event rejected atomically");++rejections;
        }
    }
    {
        Fixture f=valid;auto& s=f.owner.value;
        s.publicStar[0].current=.3f;s.publicStar[0].target=.6f;s.publicStar[0].increment=.03f;s.publicStar[0].remaining=3;s.publicStar[0].dirty=1;
        s.mono[0].current=.4f;s.mono[0].remaining=2;s.mono[0].increment=.02f;s.mono[0].dirty=1;
        expect(mac::setPublicNativePhysicalTarget(s,5,0)&&mac::advanceOwner32(s,modelData,f.neural.value),"warm steps0 changed target admits first physical gain0 tick");++ownerTicks;
        const auto before=f;
        Fixture referenceRejected=before;
        expect(!reference(referenceRejected.owner.value,referenceRejected.neural.value,Stage::all)
            &&same(referenceRejected.neural.value,before.neural.value),"reference also stops at out-of-domain mapper rejection before conditioner, without a fallback value");
        expect(!mac::advanceOwner32(s,modelData,f.neural.value)&&same(s,before.owner.value)&&same(f.neural.value,before.neural.value),"preserved steps0 remaining can emit negative physical gain; mapper rejection is atomic");++ownerTicks;++rejections;
    }
    {
        Fixture f=valid;auto& n=f.owner.value.publicStar[0];n.current=n.increment=std::numeric_limits<float>::max();n.remaining=1;n.dirty=1;const auto before=f;
        expect(!mac::advanceOwner32(f.owner.value,modelData,f.neural.value)&&same(f.owner.value,before.owner.value)&&same(f.neural.value,before.neural.value),"FADD overflow after valid finite preflight rejects before any real store");++ownerTicks;++rejections;
    }
    {
        Fixture f=valid;expect(mac::setPublicNativePhysicalTarget(f.owner.value,12,std::numeric_limits<float>::max()),"finite outputDb event has no invented range clamp");const auto before=f;
        expect(!mac::advanceOwner32(f.owner.value,modelData,f.neural.value)&&same(f.owner.value,before.owner.value)&&same(f.neural.value,before.neural.value),"late output exp10f failure rolls back public/mono/inner and never runs real conditioner");++ownerTicks;++rejections;
    }
    {
        Fixture f=valid;f.owner.value.inner[5].target=-std::numeric_limits<float>::max();const auto before=f;
        expect(!mac::forceOwnerInner7(f.owner.value,modelData,f.neural.value)&&same(f.owner.value,before.owner.value)&&same(f.neural.value,before.neural.value),"late Master curve overflow rejects entire inner force including earlier scalar callbacks");++forceCalls;++rejections;
    }
    {
        Fixture f=valid;f.owner.value.audio[0].target=6;f.owner.value.outputTiming={std::numeric_limits<float>::max(),std::numeric_limits<float>::max()};const auto before=f;
        expect(!mac::forceOwnerOutputPolarity2(f.owner.value)&&same(f.owner.value,before.owner.value)&&same(f.neural.value,before.neural.value),"finite timing product overflow rejects whole audio force");++forceCalls;++rejections;
    }
    {
        Fixture f=valid;f.owner.value.publicStar[0].declaredDefault=f32(0x7fc12345);f.owner.value.inner[3].skew=std::numeric_limits<float>::infinity();const auto before=f.owner.value;
        expect(mac::advanceOwner32(f.owner.value,modelData,f.neural.value)&&opaqueUnchanged(f.owner.value,before),"unused metadata is preserved bitwise, not reinterpreted as operational range");++ownerTicks;
    }
    expect(fpcr()==mode,"all guard paths preserve FPCR");
}
} // namespace
void* operator new(std::size_t n){if(countHeap.load(std::memory_order_relaxed))++news;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(countHeap.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){
    RestoreFp restore;
    for(const std::uint64_t mode:{std::uint64_t(0),std::uint64_t(0x01000000)}){
        fpcr(mode);expect(fpcr()==mode,"caller configures FPCR0/FZ1");
        phase="stage forces";forceStages(mode);
        phase="Master96";master96(mode);
        phase="duplicate events";duplicateEvents(mode);
        phase="warm streams";warmStreams(mode);
        phase="guards";guards(mode);
    }
    expect(news==0&&deletes==0,"zero new/delete during owner/reference/guard entries");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"owner_tick_entries\":%llu,\"reference_conditioner_ticks\":%llu,\"force_entries\":%llu,\"rejection_entries\":%llu,\"failures\":%llu,\"new\":%llu,\"delete\":%llu,\"fpcr_modes\":[0,16777216],\"qualification\":\"owned_prepared_owner_semantic_composition\",\"new_original_calls\":0}\n",failures?"false":"true",checks,ownerTicks,referenceTicks,forceCalls,rejections,failures,news.load(),deletes.load());
    return failures?1:0;
}
