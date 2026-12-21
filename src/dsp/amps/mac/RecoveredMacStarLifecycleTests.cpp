#include "RecoveredMacStarLifecycle.hpp"
#include "RecoveredMacMonoGain.hpp"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error Numerical Mac Star lifecycle tests require Apple ARM64.
#endif
namespace {
namespace mac=reloaded::dsp::amps::mac;
using reloaded::dsp::GainState;using reloaded::dsp::amps::StarModelData;
using mac::StarOwnerState;using mac::StarCoreState;using mac::StarParameter64;
#include "../StarModelData.inc"
std::atomic<bool> countHeap{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,seeds=0,neuralEffects=0,gainSnaps=0,partialSnaps=0,guardRejections=0;
const char* phase="startup";
struct HeapWatch {bool old=countHeap.exchange(true);~HeapWatch(){countHeap=old;}};
float f32(std::uint32_t word){float x;std::memcpy(&x,&word,4);return x;}
std::uint32_t bits(float x){std::uint32_t word;std::memcpy(&word,&x,4);return word;}
bool finite(float x){return (bits(x)&0x7f800000u)!=0x7f800000u;}
std::uint64_t fpcr(){std::uint64_t x;asm volatile("mrs %0, fpcr":"=r"(x));return x;}
void fpcr(std::uint64_t x){asm volatile("msr fpcr, %0"::"r"(x):"memory");}
struct RestoreFp {std::uint64_t old=fpcr();~RestoreFp(){fpcr(old);}};
void expect(bool ok,const char* why){++checks;if(!ok){++failures;if(failures<16)std::fprintf(stderr,"FAIL [%s] %s\n",phase,why);}}
template<class T>bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof(T))==0;}
template<class T>struct Guarded {
    std::array<std::uint8_t,64> before;T value{};std::array<std::uint8_t,64> after;
    Guarded(){before.fill(0x63);after.fill(0xad);}
    bool intact()const{for(auto x:before)if(x!=0x63)return false;for(auto x:after)if(x!=0xad)return false;return true;}
};
struct World {
    Guarded<StarOwnerState> owner;Guarded<StarCoreState> neural;
    std::array<GainState,3> otherGains{{{.2f,.3f,32},{.6f,.8f,64},{-.4f,-1,96}}};
    std::array<std::uint32_t,384> otherHistory;
    std::array<std::uint32_t,6> routeFields{{2,1,1,17,43,71}};
    World(){otherHistory.fill(0x3d6315a8);}
};
StarParameter64& node(StarOwnerState& s,unsigned i){
    if(i<8)return s.publicStar[i];i-=8;if(i<8)return s.mono[i];i-=8;
    if(i<7)return s.inner[i];return s.audio[i-7];
}
const StarParameter64& node(const StarOwnerState& s,unsigned i){return node(const_cast<StarOwnerState&>(s),i);}
void metadata(StarOwnerState& s){
    for(unsigned i=0;i<25;++i){auto& n=node(s,i);
        n.declaredDefault=f32(0x7fc00001u+i);n.minimum=-float(i+4);n.maximum=float(i+7);n.skew=f32(0x7f800000);
        for(unsigned j=0;j<n.reserved14.size();++j)n.reserved14[j]=std::byte(0x51+i+j);
        for(unsigned j=0;j<n.ownerBytes.size();++j)n.ownerBytes[j]=std::byte(0xa0+i+j);
        for(unsigned j=0;j<n.reserved2d.size();++j)n.reserved2d[j]=std::byte(0xd0+i+j);
    }
}
bool metadataSame(const StarOwnerState& a,const StarOwnerState& b){
    for(unsigned i=0;i<25;++i){const auto& x=node(a,i);const auto& y=node(b,i);
        if(std::memcmp(reinterpret_cast<const std::uint8_t*>(&x)+4,reinterpret_cast<const std::uint8_t*>(&y)+4,0x24)!=0||x.reserved2d!=y.reserved2d)return false;
    }return true;
}
bool nodesSame(const StarOwnerState& a,const StarOwnerState& b){
    return same(a.publicStar,b.publicStar)&&same(a.mono,b.mono)&&same(a.inner,b.inner)&&same(a.audio,b.audio);
}
std::uint64_t fingerprint(const void* address,std::size_t bytes){
    auto* p=static_cast<const std::uint8_t*>(address);std::uint64_t h=1469598103934665603ull;
    for(std::size_t i=0;i<bytes;++i){h^=p[i];h*=1099511628211ull;}return h;
}
void warmNeural(StarCoreState& s,unsigned id){
    std::uint32_t random=0x783a5c19u+id*7919u;
    auto fill=[&](auto& values,float scale){for(auto& x:values){random=random*1664525u+1013904223u;x=(float(random>>8)*0x1p-23f-1.f)*scale;}};
    fill(s.condition.targetScale,.3f);fill(s.condition.targetOffset,.4f);fill(s.condition.currentScale,.7f);fill(s.condition.currentOffset,.2f);
    fill(s.recurrent.hidden,.3f);fill(s.recurrent.scratch,.25f);fill(s.features,.4f);fill(s.hyperScratch,.6f);
}
World prepared(unsigned id=0){
    World w;metadata(w.owner.value);mac::seedStarOwnerOperationalDefaults(w.owner.value);warmNeural(w.neural.value,id);return w;
}
void seedCases(std::uint64_t mode){
    World w;metadata(w.owner.value);warmNeural(w.neural.value,8);
    for(unsigned i=0;i<25;++i){auto& n=node(w.owner.value,i);
        n.mode=0x9182;n.steps=0x7123;n.remaining=0x1234;n.dirty=0x80;
        n.target=f32(0x7fc12345);n.current=f32(0xff800000);n.increment=f32(0x7f800000);
    }
    w.owner.value.nativeCurrent.fill(f32(0x7fc12121));w.owner.value.compensationLinear=f32(0x7f800000);
    w.owner.value.outputTiming={-1,-2};w.owner.value.polarityTiming={-3,-4};w.owner.value.outputGain={-5,-6,-7};w.owner.value.polarityGain={-8,-9,-10};
    const World before=w;
    {HeapWatch h;mac::seedStarOwnerOperationalDefaults(w.owner.value);++seeds;}
    for(unsigned i=0;i<25;++i){const auto& n=node(w.owner.value,i);const bool publicOrMono=i<16;const unsigned j=i<8?i:(i<16?i-8:i-16);
        const std::uint32_t wantedMode=(i<16&&j==6)?1u:(i==24?2u:0u);
        const std::uint32_t wantedSteps=i==9?96u:0u;
        const std::uint32_t wantedTarget=publicOrMono?(j==1?0x3e99999au:(j>=6?0u:0x3f000000u)):(i<23?(j==6?0u:0x3f000000u):0u);
        expect(n.mode==wantedMode&&n.steps==wantedSteps&&n.remaining==0&&n.dirty==1,"all25 seeded mode/count/dirty fields match explicit source bits");
        expect(bits(n.target)==wantedTarget&&bits(n.current)==wantedTarget&&bits(n.increment)==(i>=23?0x80000000u:0u),"all25 target/current/increment bits including audio-0");
    }
    const auto& s=w.owner.value;
    for(float x:s.nativeCurrent)expect(bits(x)==0x3f000000,"seed provisional raw7 is sevenhalves, including Master/Eq");
    expect(bits(s.compensationLinear)==0,"seed compensation+0");
    expect(s.outputTiming.sampleRate==48000&&s.outputTiming.smoothingMilliseconds==20&&s.polarityTiming.sampleRate==48000&&s.polarityTiming.smoothingMilliseconds==100,"seed distinct20/100ms timing tuples");
    for(const auto* g:{&s.outputGain,&s.polarityGain})expect(bits(g->current)==0&&bits(g->target)==0&&bits(g->remainingSamples)==0,"seed both GainStates allpositivezero");
    expect(metadataSame(s,before.owner.value),"seed preserves caller metadata/opaque/reserves, including unused NaNs");
    expect(same(w.neural,before.neural)&&same(w.otherGains,before.otherGains)&&same(w.otherHistory,before.otherHistory)&&w.routeFields==before.routeFields,"seed has no neural/other-model/routing effects");
    expect(w.owner.intact()&&w.neural.intact()&&fpcr()==mode,"seed canaries and FPCR");
}
template<class Values>bool finiteArray(const Values& a){for(float x:a)if(!finite(x))return false;return true;}
bool regeneratedFinite(const StarCoreState& s){return finiteArray(s.condition.targetScale)&&finiteArray(s.condition.targetOffset)&&finiteArray(s.features)&&finiteArray(s.hyperScratch);}
bool neuralReference(const mac::StarNativeControls& raw,StarCoreState& staged){
    staged.recurrent.hidden.fill(0.f);staged.condition.currentScale.fill(0.f);staged.condition.currentOffset.fill(0.f);
    return mac::updateStarCondition(raw,modelData,staged)&&regeneratedFinite(staged);
}
void neuralCases(std::uint64_t mode){
    const auto modelBefore=fingerprint(&modelData,sizeof(modelData));
    constexpr std::uint32_t ignoredBits[]{0x00000000,0x80000000,0x00000001,0x80000001,0x7fc12345,0x7f812345,0x7f800000,0xff800000,0x3e800000,0xbe800000};
    for(unsigned id=0;id<12;++id){World w=prepared(id);auto& old=w.neural.value;
        for(unsigned i=0;i<old.recurrent.scratch.size();++i)old.recurrent.scratch[i]=f32(ignoredBits[(i+id)%10]);
        // Overwritten arrays may be nonfinite. Cold feature/hyper zeros below
        // are OWN fixture memory policy only, not inferred source cold bytes.
        old.recurrent.hidden.fill(f32(0x7fc12345));old.condition.currentScale.fill(f32(0x7f800000));old.condition.currentOffset.fill(f32(0xff800000));
        if(id%2==0){old.features.fill(0);old.hyperScratch.fill(0);}else{old.features.fill(f32(0x7fc99999));old.hyperScratch.fill(f32(0x7f800000));}
        const auto before=w;auto expected=old;
        Guarded<mac::StarNativeControls> raw;raw.value={{.1f+float(id%3)*.3f,.2f,.4f,.6f,.8f,id%2?.3f:f32(0x3f800004),float(id%3)}};
        const auto rawBefore=raw;
        bool accepted,referenceAccepted;
        {HeapWatch h;referenceAccepted=neuralReference(raw.value,expected);accepted=mac::applyStarNeuralPrepareEffect(raw.value.data(),modelData,w.neural.value);++neuralEffects;}
        expect(referenceAccepted&&accepted,"neural effect accepts finite raw and does not reject ignored arbitrary-bit scratch");
        expect(same(w.neural.value,expected),"all1424 neural words match explicit reset+conditioner composition");
        expect(same(w.neural.value.recurrent.scratch,before.neural.value.recurrent.scratch),"all128 scratch words preserve NaN/Inf/subnormal/signedzero bytes at both FPCR modes");
        for(float x:w.neural.value.recurrent.hidden)expect(bits(x)==0,"hidden reset positivezero");
        expect(finiteArray(w.neural.value.condition.targetScale)&&finiteArray(w.neural.value.condition.targetOffset)&&finiteArray(w.neural.value.features)&&finiteArray(w.neural.value.hyperScratch),"derived finite guard covers regenerated arrays only");
        for(float x:w.neural.value.condition.currentScale)expect(bits(x)==0,"currentScale reset positivezero");
        for(float x:w.neural.value.condition.currentOffset)expect(bits(x)==0,"currentOffset reset positivezero");
        expect(same(w.owner,before.owner)&&same(raw,rawBefore)&&same(w.otherGains,before.otherGains)&&same(w.otherHistory,before.otherHistory)&&w.routeFields==before.routeFields,"neural effect preserves owner/raw/model-adjacent/routing scopes");
        expect(w.owner.intact()&&w.neural.intact()&&raw.intact()&&fpcr()==mode,"neural canaries and FPCR");
    }
    expect(fingerprint(&modelData,sizeof(modelData))==modelBefore,"entire model immutable");
}
// OWN textual A64 arithmetic from the saved prepare crop; no original bytes.
__attribute__((noinline)) float referenceLinear(float db){
    const float factor=f32(0x3d4ccccd);float exponent;
    asm volatile("fmul %s[out], %s[in], %s[factor]" :[out]"=&w"(exponent):[in]"w"(db),[factor]"w"(factor));
    return ::__exp10f(exponent);
}
__attribute__((noinline)) float referencePolarity(float raw){
    float rounded,result;const float plus=1,minus=-1;
    asm volatile("frinta %s[rounded], %s[raw]\nfcmp %s[rounded], #0.0\nfcsel %s[result], %s[minus], %s[plus], gt"
        :[rounded]"=&w"(rounded),[result]"=&w"(result):[raw]"w"(raw),[minus]"w"(minus),[plus]"w"(plus):"cc");
    return result;
}
__attribute__((noinline)) float referenceSelect(float previous,float desired){
    float difference,result;const float epsilon=f32(0x3727c5ac);
    asm volatile("fabd %s[difference], %s[previous], %s[desired]\nfcmp %s[difference], %s[epsilon]\nfcsel %s[result], %s[desired], %s[previous], gt"
        :[difference]"=&w"(difference),[result]"=&w"(result):[previous]"w"(previous),[desired]"w"(desired),[epsilon]"w"(epsilon):"cc");
    return result;
}
void gainReference(StarOwnerState& s,float rate){
    const float out=referenceSelect(s.outputGain.target,referenceLinear(s.audio[0].target));
    const float pol=referenceSelect(s.polarityGain.target,referencePolarity(s.audio[1].target));
    s.outputTiming.sampleRate=rate;s.polarityTiming.sampleRate=rate;
    const auto outBits=bits(out),polBits=bits(pol);
    std::memcpy(&s.outputGain.current,&outBits,4);std::memcpy(&s.outputGain.target,&outBits,4);s.outputGain.remainingSamples=0;
    std::memcpy(&s.polarityGain.current,&polBits,4);std::memcpy(&s.polarityGain.target,&polBits,4);s.polarityGain.remainingSamples=0;
}
void gainCases(std::uint64_t mode){
    constexpr std::uint32_t targets[]{0,0x80000000,1,0x80000001,0x3727c5ab,0x3727c5ac,0x3727c5ad,0xb727c5ab,0xb727c5ac,0xb727c5ad,0x3f800000,0xbf800000};
    constexpr float decibels[]{-1000,-60,-3,0,6,12};
    constexpr float polarities[]{-1,-.5f,-0.f,0,.49f,.5f,1,2};
    const float rates[]{22050,44100,48000,96000,f32(0x80000000),std::numeric_limits<float>::max()};
    for(unsigned id=0;id<144;++id){World w=prepared(id+20);auto& s=w.owner.value;
        s.audio[0].target=decibels[(id/12)%6];s.audio[1].target=polarities[id%8];
        s.outputGain.target=f32(targets[id%12]);s.polarityGain.target=id%2?referencePolarity(s.audio[1].target):.25f;
        s.outputGain.current=f32(0x7fc12345);s.outputGain.remainingSamples=f32(0x7f800000);
        s.polarityGain.current=f32(0xff800000);s.polarityGain.remainingSamples=f32(0x7fc99999);
        s.outputTiming.smoothingMilliseconds=f32(0x7fc23456);s.polarityTiming.smoothingMilliseconds=f32(0x7f800000);
        s.nativeCurrent.fill(f32(0x7fc45678));s.compensationLinear=f32(0xff800000);
        s.publicStar[0].target=f32(0x7fc11111);s.mono[1].current=f32(0x7f800000);s.inner[3].increment=f32(0xff800000);
        const auto before=w;auto expected=s;const float rate=rates[(id/8)%6];bool accepted;
        {HeapWatch h;gainReference(expected,rate);accepted=mac::snapStarGainsFromExistingNodeTargets(s,rate);++gainSnaps;}
        expect(accepted&&same(s,expected),"pre-public gain snap matches independent A64 FMUL/FABD/FCSEL/FRINTA and normal exp10f");
        expect(nodesSame(s,before.owner.value),"gain snap leaves all25 complete nodes unchanged");
        expect(same(s.outputTiming.smoothingMilliseconds,before.owner.value.outputTiming.smoothingMilliseconds)&&same(s.polarityTiming.smoothingMilliseconds,before.owner.value.polarityTiming.smoothingMilliseconds),"unused nonfinite ms preserved without scheduler/validation");
        expect(same(s.nativeCurrent,before.owner.value.nativeCurrent)&&same(s.compensationLinear,before.owner.value.compensationLinear),"unread raw7/compensation arbitrary bits preserved");
        expect(same(w.neural,before.neural)&&same(w.otherGains,before.otherGains)&&same(w.otherHistory,before.otherHistory)&&w.routeFields==before.routeFields,"gain snap preserves neural and independent scopes");
        expect(bits(s.outputGain.remainingSamples)==0&&bits(s.polarityGain.remainingSamples)==0&&bits(s.outputTiming.sampleRate)==bits(rate)&&bits(s.polarityTiming.sampleRate)==bits(rate),"remainingpositivezero and explicit Fs bitstores");
        expect(w.owner.intact()&&w.neural.intact()&&fpcr()==mode,"gain snap canaries/FPCR");
    }
    for(auto target:targets){World w=prepared();auto& s=w.owner.value;s.audio[0].target=-1000;s.outputGain.target=f32(target);
        const bool preserve=(target&0x7fffffff)<=0x3727c5ac;
        {HeapWatch h;expect(mac::snapStarGainsFromExistingNodeTargets(s,48000),"epsilon edge snap accepted");++gainSnaps;}
        expect(bits(s.outputGain.target)==(preserve?target:0u)&&bits(s.outputGain.current)==bits(s.outputGain.target),"epsilon equality/neighbor/subnormal/-0 preserve OLD target bits exactly");
    }
}
void partialCases(std::uint64_t mode){
    constexpr std::uint32_t targets[]{0,0x80000000,1,0x80000001,0x3f800000,0xbf800000,0x7f7fffff,0xff7fffff};
    for(unsigned i=0;i<8;++i){World w=prepared(i+200);auto& s=w.owner.value;
        s.outputGain={f32(0x7fc12345),f32(targets[i]),f32(0x7f800000)};
        s.polarityGain={f32(0xff800000),f32(targets[7-i]),f32(0x7fc22222)};
        const auto before=w;auto expected=s;const auto a=bits(s.outputGain.target),b=bits(s.polarityGain.target);
        std::memcpy(&expected.outputGain.current,&a,4);std::memcpy(&expected.polarityGain.current,&b,4);
        expected.outputGain.remainingSamples=0;expected.polarityGain.remainingSamples=0;bool accepted;
        {HeapWatch h;accepted=mac::snapStarAudioGainStatesToTargets(s.outputGain,s.polarityGain);++partialSnaps;}
        expect(accepted&&same(s,expected),"partial slots effect copies exact finite target bits, ignoring oldcurrent/remaining");
        expect(nodesSame(s,before.owner.value)&&same(w.neural,before.neural)&&same(w.otherGains,before.otherGains)&&same(w.otherHistory,before.otherHistory)&&w.routeFields==before.routeFields,"partial slots effect leaves nodes/neural/other-model/routing unchanged");
        expect(w.owner.intact()&&w.neural.intact()&&fpcr()==mode,"partial slots canaries/FPCR");
    }
}
void forcesAndOrder(std::uint64_t mode){
    World w=prepared(300);auto& s=w.owner.value;const auto metadataBefore=s;const auto scratchBefore=w.neural.value.recurrent.scratch;
    {HeapWatch h;expect(mac::applyStarNeuralPrepareEffect(s.nativeCurrent.data(),modelData,w.neural.value),"explicit neural prepare before stages");++neuralEffects;}
    const auto nodesBefore=s;
    {HeapWatch h;expect(mac::snapStarGainsFromExistingNodeTargets(s,48000),"old default targets snap");++gainSnaps;}
    expect(nodesSame(s,nodesBefore)&&bits(s.audio[0].increment)==0x80000000&&bits(s.audio[1].increment)==0x80000000,"gain snap neither forces nodes nor changes ctor-0 increments");
    expect(bits(s.outputGain.current)==0x3f800000&&bits(s.polarityGain.current)==0x3f800000,"old default targets snap both gains1");
    const auto beforePublic=s;
    {HeapWatch h;expect(mac::forceOwnerPublic8(s),"isolated public force");}
    expect(same(s.nativeCurrent,beforePublic.nativeCurrent)&&same(s.outputGain,beforePublic.outputGain),"public force does not implicitly reach native/gain state");
    {HeapWatch h;expect(mac::forceOwnerMono8(s),"isolated mono force");}
    expect(bits(s.inner[5].increment)==0xbe4ccccc&&bits(s.inner[5].current)==0x3f000000,"Master setter leaves obsolete .3-.5 increment before inner force");
    expect(bits(s.audio[0].increment)==0&&bits(s.audio[1].increment)==0x80000000,"default mono output FSUB replaces output-0 only");
    {HeapWatch h;expect(mac::forceOwnerInner7(s,modelData,w.neural.value),"isolated inner force");}
    expect(bits(s.inner[5].increment)==0xbe4ccccc&&bits(s.inner[5].current)==0x3e99999a&&s.inner[5].remaining==0&&s.inner[5].dirty==0,"innerforce preserves obsoleteMaster increment, snaps exact .3");
    const auto beforeAudio=s;
    {HeapWatch h;expect(mac::forceOwnerOutputPolarity2(s),"isolated audio force");}
    expect(same(s.outputGain,beforeAudio.outputGain)&&same(s.polarityGain,beforeAudio.polarityGain),"default audio callback targets duplicate already snapped gains; no extra ramp");
    expect(metadataSame(s,metadataBefore)&&same(w.neural.value.recurrent.scratch,scratchBefore),"all staged effects/forces preserve metadata and warm scratch");
    World correct=prepared(301),wrong=correct;
    {HeapWatch h;expect(mac::setPublicNativePhysicalTarget(correct.owner.value,12,6)&&mac::setPublicNativePhysicalTarget(wrong.owner.value,12,6),"pending new public+6dB event");
        expect(mac::snapStarGainsFromExistingNodeTargets(correct.owner.value,48000),"source snap still reads OLD internal0dB");++gainSnaps;}
    for(auto* world:{&correct,&wrong}){HeapWatch h;auto& p=world->owner.value;
        expect(mac::forceOwnerPublic8(p)&&mac::forceOwnerMono8(p)&&mac::forceOwnerInner7(p,modelData,world->neural.value)&&mac::forceOwnerOutputPolarity2(p),"explicit separate force sequence for order witness");}
    expect(correct.owner.value.outputGain.current==1&&correct.owner.value.outputGain.target>1&&correct.owner.value.outputGain.remainingSamples==960,"old0->new+6 source order keeps current1 and schedules960 samples");
    {HeapWatch h;expect(mac::snapStarGainsFromExistingNodeTargets(wrong.owner.value,48000),"deliberately WRONG late snap for counterexample");++gainSnaps;}
    expect(wrong.owner.value.outputGain.current==wrong.owner.value.outputGain.target&&wrong.owner.value.outputGain.remainingSamples==0,"late snap demonstrably removes scheduled ramp");
    std::array<float,32> correctAudio,wrongAudio;correctAudio.fill(1);wrongAudio.fill(1);
    auto cg=correct.owner.value.outputGain,wg=wrong.owner.value.outputGain;
    {HeapWatch h;mac::processMonoGainBlock32(correctAudio.data(),cg);mac::processMonoGainBlock32(wrongAudio.data(),wg);}
    expect(correctAudio[0]==1&&wrongAudio[0]==wrong.owner.value.outputGain.target&&correctAudio[0]!=wrongAudio[0],"qualified own gain leaf exposes firstsample order difference without amp/audio fitting");
    expect(w.owner.intact()&&correct.owner.intact()&&wrong.owner.intact()&&fpcr()==mode,"force/order canaries and FPCR");
}
void neuralReject(World& w,const float* raw,const StarModelData& model,const char* why){
    const auto before=w;bool accepted;{HeapWatch h;accepted=mac::applyStarNeuralPrepareEffect(raw,model,w.neural.value);++neuralEffects;}
    ++guardRejections;expect(!accepted&&same(w.owner,before.owner)&&same(w.neural,before.neural)&&same(w.otherGains,before.otherGains)&&same(w.otherHistory,before.otherHistory)&&w.routeFields==before.routeFields,why);
}
void guards(std::uint64_t mode){
    World w=prepared(400);mac::StarNativeControls raw{{.5f,.5f,.5f,.5f,.5f,.3f,0}};
    neuralReject(w,nullptr,modelData,"nullraw rejected atomically");
    alignas(16)std::array<std::uint8_t,32> unaligned{};
    neuralReject(w,reinterpret_cast<const float*>(unaligned.data()+1),modelData,"misalignedraw rejected before read");
    neuralReject(w,reinterpret_cast<const float*>(~std::uintptr_t(3)),modelData,"overflowedrawspan rejected before read");
    neuralReject(w,w.neural.value.features.data(),modelData,"raw span inside neural rejected without changing either");
    neuralReject(w,modelData.network.input.data(),modelData,"raw span inside immutable model rejected");
    auto changed=std::make_unique<StarModelData>(modelData);
    for(auto bias:{0x80000000u,0x3f800000u,0x7fc12345u}){changed->network.outputBias=f32(bias);neuralReject(w,raw.data(),*changed,"nonpositivezero model bias rejected without mutation");}
    for(float invalid:{f32(0x7fc12345),f32(0x7f800000),f32(0xff800000)}){
        for(unsigned i=0;i<7;++i){auto bad=raw;bad[i]=invalid;neuralReject(w,bad.data(),modelData,"all nonfinite raw slots rejected atomically");}
        for(unsigned field=0;field<5;++field){World bad=prepared();float rate=48000;
            if(field==0)bad.owner.value.audio[0].target=invalid;else if(field==1)bad.owner.value.audio[1].target=invalid;
            else if(field==2)bad.owner.value.outputGain.target=invalid;else if(field==3)bad.owner.value.polarityGain.target=invalid;else rate=invalid;
            const auto before=bad;bool accepted;{HeapWatch h;accepted=mac::snapStarGainsFromExistingNodeTargets(bad.owner.value,rate);++gainSnaps;}
            expect(!accepted&&same(bad.owner,before.owner)&&same(bad.neural,before.neural),"every actually read nonfinite pre-snap input rejected atomically");++guardRejections;
        }
        for(unsigned which=0;which<2;++which){World bad=prepared();(which?bad.owner.value.polarityGain:bad.owner.value.outputGain).target=invalid;
            const auto before=bad;bool accepted;{HeapWatch h;accepted=mac::snapStarAudioGainStatesToTargets(bad.owner.value.outputGain,bad.owner.value.polarityGain);++partialSnaps;}
            expect(!accepted&&same(bad.owner,before.owner),"both nonfinite partial-snap targets reject atomically");++guardRejections;}
    }
    {
        World bad=prepared();const auto before=bad;bool accepted;
        {HeapWatch h;accepted=mac::snapStarAudioGainStatesToTargets(bad.owner.value.outputGain,bad.owner.value.outputGain);++partialSnaps;}
        expect(!accepted&&same(bad.owner,before.owner),"same GainState alias rejected before writes");++guardRejections;
    }
    for(float db:{std::numeric_limits<float>::max(),770.f}){World bad=prepared();bad.owner.value.audio[0].target=db;bad.owner.value.outputGain.target=-std::numeric_limits<float>::max();const auto before=bad;bool accepted;
        {HeapWatch h;accepted=mac::snapStarGainsFromExistingNodeTargets(bad.owner.value,96000);++gainSnaps;}
        expect(!accepted&&same(bad.owner,before.owner)&&same(bad.neural,before.neural),"nonfinite exp10f or finite-target difference overflow rejects before Fs/current stores");++guardRejections;}
    unsigned derivedRejected=0;
    for(unsigned pattern=0;pattern<4;++pattern){World test=prepared(500+pattern);auto huge=raw;
        for(unsigned i=0;i<7;++i)huge[i]=pattern==0?(i==0?std::numeric_limits<float>::max():0.f):((pattern==1||((i+pattern)&1))?std::numeric_limits<float>::max():-std::numeric_limits<float>::max());
        const auto before=test;auto expected=test.neural.value;bool ref,accepted;
        {HeapWatch h;ref=neuralReference(huge,expected);accepted=mac::applyStarNeuralPrepareEffect(huge.data(),modelData,test.neural.value);++neuralEffects;}
        expect(accepted==ref,"derived-finite guard follows explicit regenerated-array classification");
        if(ref)expect(same(test.neural.value,expected),"finite extreme case matches reference");
        else{++derivedRejected;++guardRejections;expect(same(test.neural,before.neural),"nonfinite regenerated arrays reject full neural staging without checking preservedscratch");}
    }
    expect(derivedRejected==0,"these four fixed-model finite extreme patterns regenerate finite arrays; no rejection is invented");
    // Negative robustness case OUTSIDE the prepared model-identity precondition.
    // It exercises the defensive regenerated-array guard without asserting
    // that any finite input of the actual fixed model must overflow its output.
    changed->network.outputBias=0.f;changed->scaleBias[0]=f32(0x7f800000);
    neuralReject(w,raw.data(),*changed,"invalid OWN model scaleBiasInf rejected by regenerated-array guard before commit; not an admitted source model");
    expect(w.owner.intact()&&w.neural.intact()&&fpcr()==mode,"all rejection canaries and FPCR");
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
        phase="seed";seedCases(mode);phase="neural";neuralCases(mode);phase="pre-snap";gainCases(mode);
        phase="partial slots";partialCases(mode);phase="force order";forcesAndOrder(mode);phase="guards";guards(mode);
    }
    expect(news==0&&deletes==0,"zero new/delete during counted own effect/reference/force/guard work");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"seed_entries\":%llu,\"neural_effect_entries\":%llu,\"gain_snap_entries\":%llu,\"partial_snap_entries\":%llu,\"guard_rejections\":%llu,\"failures\":%llu,\"new\":%llu,\"delete\":%llu,\"fpcr_modes\":[0,16777216],\"qualification\":\"owned_source_static_numerical_effects_only\",\"new_original_calls\":0}\n",failures?"false":"true",checks,seeds,neuralEffects,gainSnaps,partialSnaps,guardRejections,failures,news.load(),deletes.load());
    return failures?1:0;
}
