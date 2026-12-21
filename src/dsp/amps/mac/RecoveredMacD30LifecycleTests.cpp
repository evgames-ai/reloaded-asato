#include "RecoveredMacD30Lifecycle.hpp"
#include "MacD30ConditionerCorpus.hpp"
#include "MacMonoGainOwnedA64.hpp"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error Numerical D30 Mac prepare effects require Apple ARM64.
#endif
namespace {
namespace mac=reloaded::dsp::amps::mac;
namespace data=reloaded::tests::macD30Corpus;
using Owner=mac::D30OwnerState;using Model=data::Model;using State=data::State;
using Raw=mac::D30NativeControls;using reloaded::dsp::GainState;
std::atomic<bool> countHeap{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,neuralEntries=0,gainEntries=0,rejections=0;
unsigned long long retainedSelections=0,changedSelections=0,activeBlocks=0,orderWitnesses=0;
const char* phase="startup";
struct Observe {bool old=countHeap.exchange(true);~Observe(){countHeap=old;}};
std::uint32_t bits(float value){std::uint32_t word;std::memcpy(&word,&value,4);return word;}
float f32(std::uint32_t word){float value;std::memcpy(&value,&word,4);return value;}
std::uint64_t fpcr(){std::uint64_t value;asm volatile("mrs %0, fpcr":"=r"(value));return value;}
void fpcr(std::uint64_t value){asm volatile("msr fpcr, %0"::"r"(value):"memory");}
struct RestoreFp {std::uint64_t saved=fpcr();~RestoreFp(){fpcr(saved);}};
void expect(bool ok,const char* message){++checks;if(!ok){++failures;if(failures<16)std::fprintf(stderr,"FAIL [%s] %s\n",phase,message);}}
template<class T>bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof(T))==0;}
template<class T>struct Guarded {
    std::array<std::uint8_t,64> prefix;T value{};std::array<std::uint8_t,64> suffix;
    Guarded(){prefix.fill(0xc7);suffix.fill(0x5d);}
    bool intact()const{for(auto b:prefix)if(b!=0xc7)return false;for(auto b:suffix)if(b!=0x5d)return false;return true;}
};
struct World {
    Guarded<Owner> owner;Guarded<State> neural;
    std::array<GainState,3> otherGains{{{.2f,.3f,32},{.6f,.8f,64},{-.4f,-1,96}}};
    std::array<std::uint32_t,384> otherHistory{};
    std::array<std::uint32_t,6> route{{2,1,1,17,43,71}};
    World(){otherHistory.fill(0x3d6315a8);}
};
mac::StarParameter64& node(Owner& s,unsigned index){
    if(index<5)return s.publicD30[index];index-=5;
    if(index<5)return s.mono[index];index-=5;
    if(index<4)return s.inner[index];return s.audio[index-4];
}
// Explicit OWN initialized fixture, not a Source cold factory or prepare port.
World fixture(unsigned seed=0){
    World w;auto& s=w.owner.value;std::memset(&s,0x5b,sizeof(s));
    for(unsigned i=0;i<16;++i){auto& n=node(s,i);
        n.mode=0;n.steps=0;n.remaining=0;n.dirty=1;n.target=n.current=.5f;n.increment=0;
        n.declaredDefault=f32(0x7fc00001u+i);n.minimum=-float(i+4);n.maximum=float(i+7);n.skew=INFINITY;
        for(unsigned j=0;j<n.reserved14.size();++j)n.reserved14[j]=std::byte(0x51+i+j);
        for(unsigned j=0;j<n.ownerBytes.size();++j)n.ownerBytes[j]=std::byte(0xa0+i+j);
        for(unsigned j=0;j<n.reserved2d.size();++j)n.reserved2d[j]=std::byte(0xd0+i+j);
    }
    s.publicD30[3].steps=256;s.audio[1].mode=2;
    s.publicD30[4].target=s.publicD30[4].current=s.mono[4].target=s.mono[4].current=0;
    for(auto& n:s.audio){n.target=n.current=0;n.increment=-0.f;}
    s.nativeCurrent={{.1f,.2f,.3f,.4f}};s.levels={f32(0x3e361887),.4f,f32(0x3f8f9e4d)};
    s.outputTiming={48000,20};s.polarityTiming={48000,100};
    s.outputGain={.2f,.3f,96};s.polarityGain={.8f,1,128};
    w.neural.value=data::makeInitialState(seed%2);return w;
}
template<class Values>bool finiteValues(const Values& values){for(float value:values)if(!std::isfinite(value))return false;return true;}
template<class Values>bool positiveZeros(const Values& values){for(float value:values)if(bits(value)!=0u)return false;return true;}
bool regeneratedFinite(const State& state){
    return finiteValues(state.condition.targetScale)&&finiteValues(state.condition.targetOffset)
        &&finiteValues(state.features)&&finiteValues(state.hyperScratch);
}
// Expected final numerical effect: explicit write mask + already-qualified
// conditioner. Does not call the production prepare effect or use its result.
bool neuralReference(const Raw& raw,const Model& model,State& expected){
    expected.recurrent.hidden.fill(0);expected.condition.currentScale.fill(0);expected.condition.currentOffset.fill(0);
    return mac::updateD30Condition(raw,model,expected)&&regeneratedFinite(expected);
}
void neuralCases(std::uint64_t mode){
    constexpr std::uint32_t opaque[]{0,0x80000000,1,0x80000001,0x00800001,0x80800001,
        0x7fc12345,0x7f812345,0x7f800000,0xff800000,0x3e800000,0xbe800000};
    const auto rawCases=data::makeRawCases();
    for(unsigned modelId=0;modelId<3;++modelId){Guarded<Model> model;data::makeModel(modelId,model.value);const auto modelBefore=model;
        for(unsigned rawId=0;rawId<32;++rawId)for(unsigned warm=0;warm<2;++warm){
            World w=fixture(warm);auto& n=w.neural.value;
            for(unsigned i=0;i<128;++i)n.recurrent.scratch[i]=f32(opaque[(i+rawId+warm)%12]);
            n.recurrent.hidden.fill(f32(0x7fc12345));n.condition.currentScale.fill(INFINITY);n.condition.currentOffset.fill(-INFINITY);
            n.condition.targetScale.fill(f32(0x7fcabcde));n.condition.targetOffset.fill(INFINITY);
            n.features.fill(f32(0x7f812345));n.hyperScratch.fill(-INFINITY);
            Guarded<Raw> raw;raw.value=rawCases[rawId];const auto before=w;const auto rawBefore=raw;auto expected=n;
            bool ref,accepted;{Observe observe;ref=neuralReference(raw.value,model.value,expected);
                ++neuralEntries;accepted=mac::applyD30NeuralPrepareEffect(raw.value.data(),model.value,n);}
            expect(ref&&accepted&&same(n,expected),"all5504 neural bytes match explicit final reset and qualified conditioner");
            expect(same(n.recurrent.scratch,before.neural.value.recurrent.scratch),"all128 recurrent scratch words preserve arbitrary initialized bits");
            expect(positiveZeros(n.recurrent.hidden)&&positiveZeros(n.condition.currentScale)&&positiveZeros(n.condition.currentOffset),"only hidden/current condition arrays reset to positivezero");
            expect(regeneratedFinite(n),"every regenerated array is finite");
            expect(same(w.owner,before.owner)&&same(w.otherGains,before.otherGains)&&same(w.otherHistory,before.otherHistory)&&same(w.route,before.route)&&same(raw,rawBefore),"raw4/owner/other-model histories and route are unchanged");
            expect(w.owner.intact()&&w.neural.intact()&&raw.intact()&&model.intact()&&fpcr()==mode,"neural canaries and inherited FPCR");
            if(rawId==0&&warm==1){const auto settled=n;bool again;
                {Observe observe;++neuralEntries;again=mac::applyD30NeuralPrepareEffect(raw.value.data(),model.value,n);}
                expect(again&&same(n,settled),"repeated final effect keeps identical targets and preserves warm scratch");
            }
        }
        for(auto outside:{0x7fc12345u,0x7f812345u,0x7f800000u}){
            Guarded<std::array<float,5>> span;span.value={{.125f,.375f,.625f,.875f,f32(outside)}};
            const auto spanBefore=span;Raw first4;std::memcpy(first4.data(),span.value.data(),16);
            World w=fixture(1);auto expected=w.neural.value;bool ref,accepted;
            {Observe observe;ref=neuralReference(first4,model.value,expected);++neuralEntries;
                accepted=mac::applyD30NeuralPrepareEffect(span.value.data(),model.value,w.neural.value);}
            expect(ref&&accepted&&same(w.neural.value,expected),"four finite raw values accepted with fifth adjacent float NaN/Inf outside the input mask");
            expect(same(span,spanBefore)&&span.intact()&&w.neural.intact()&&fpcr()==mode,"whole five-float carrier remains unchanged; only first4 are interpreted");
        }
        expect(same(model,modelBefore),"entire explicit model and redzones remain byte-identical");
    }
}
// Independent SELF-AUTHORED A64 expected arithmetic; ordinary libSystem math
// remains shared. No commercial instruction bytes, objects or address calls.
__attribute__((noinline)) float referenceLinear(float db){
    const float factor=f32(0x3d4ccccd);float exponent;
    asm volatile("fmul %s[out], %s[in], %s[factor]":[out]"=&w"(exponent):[in]"w"(db),[factor]"w"(factor));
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
void gainReference(Owner& s,float sampleRate){
    const float output=referenceSelect(s.outputGain.target,referenceLinear(s.audio[0].target));
    const float polarity=referenceSelect(s.polarityGain.target,referencePolarity(s.audio[1].target));
    const auto outputBits=bits(output),polarityBits=bits(polarity);
    retainedSelections+=outputBits==bits(s.outputGain.target);changedSelections+=outputBits!=bits(s.outputGain.target);
    retainedSelections+=polarityBits==bits(s.polarityGain.target);changedSelections+=polarityBits!=bits(s.polarityGain.target);
    s.outputTiming.sampleRate=s.polarityTiming.sampleRate=sampleRate;
    std::memcpy(&s.outputGain.current,&outputBits,4);std::memcpy(&s.outputGain.target,&outputBits,4);
    std::memcpy(&s.polarityGain.current,&polarityBits,4);std::memcpy(&s.polarityGain.target,&polarityBits,4);
    s.outputGain.remainingSamples=s.polarityGain.remainingSamples=0;
}
void gainCases(std::uint64_t mode){
    constexpr std::uint32_t targets[]{0,0x80000000,1,0x80000001,0x3727c5ab,0x3727c5ac,0x3727c5ad,
        0xb727c5ab,0xb727c5ac,0xb727c5ad,0x3f800000,0xbf800000};
    constexpr float dbs[]{-1000,-60,-3,0,6,12};
    const float polarities[]{-1,-.5f,-0.f,0,.49f,f32(0x3effffff),.5f,f32(0x3f000001),1,2};
    const float rates[]{0,-0.f,22050,44100,48000,96000,std::numeric_limits<float>::max(),-96000};
    for(unsigned id=0;id<720;++id){World w=fixture(id);auto& s=w.owner.value;
        // Invalid whole-owner profile is deliberate: presnap must not inspect
        // ANY of these initialized unused fields, including nonfinite ms.
        for(unsigned i=0;i<16;++i){auto& n=node(s,i);n.mode=0x9182;n.steps=0x7123;n.remaining=0x1234;n.dirty=0x80;
            n.target=f32(0x7fc11111u+i);n.current=INFINITY;n.increment=-INFINITY;}
        s.audio[0].target=dbs[(id/12)%6];s.audio[1].target=polarities[id%10];
        s.outputGain.target=f32(targets[id%12]);s.polarityGain.target=id%2?referencePolarity(s.audio[1].target):.25f;
        s.outputGain.current=f32(0x7fc12345);s.outputGain.remainingSamples=INFINITY;
        s.polarityGain.current=-INFINITY;s.polarityGain.remainingSamples=f32(0x7f812345);
        s.outputTiming={INFINITY,f32(0x7fc23456)};s.polarityTiming={-INFINITY,INFINITY};
        s.nativeCurrent.fill(f32(0x7fc45678));s.levels={-INFINITY,INFINITY,f32(0x7fc22222)};
        const auto before=w;auto expected=s;const float rate=rates[(id/10)%8];bool accepted;
        {Observe observe;gainReference(expected,rate);++gainEntries;accepted=mac::snapD30GainsFromExistingNodeTargets(s,rate);}
        expect(accepted&&same(s,expected),"all1096 owner bytes match independent A64 presnap math and exact write mask");
        expect(same(s.publicD30,before.owner.value.publicD30)&&same(s.mono,before.owner.value.mono)
            &&same(s.inner,before.owner.value.inner)&&same(s.audio,before.owner.value.audio),"all16 entire nodes remain unchanged");
        expect(same(s.outputTiming.smoothingMilliseconds,before.owner.value.outputTiming.smoothingMilliseconds)
            &&same(s.polarityTiming.smoothingMilliseconds,before.owner.value.polarityTiming.smoothingMilliseconds),"unread nonfinite ms remain unchanged without scheduling");
        expect(same(s.nativeCurrent,before.owner.value.nativeCurrent)&&same(s.levels,before.owner.value.levels),"unread Raw4 and all linear fields preserve arbitrary bits");
        expect(same(w.neural,before.neural)&&same(w.otherGains,before.otherGains)&&same(w.otherHistory,before.otherHistory)&&same(w.route,before.route),"presnap has no neural/history/routing effect");
        expect(bits(s.outputGain.remainingSamples)==0&&bits(s.polarityGain.remainingSamples)==0
            &&bits(s.outputTiming.sampleRate)==bits(rate)&&bits(s.polarityTiming.sampleRate)==bits(rate),"remainingpositivezero and explicit finite Fs bits including negativezero");
        expect(w.owner.intact()&&w.neural.intact()&&fpcr()==mode,"presnap canaries and FPCR");
    }
    for(auto target:targets){World w=fixture();auto& s=w.owner.value;s.audio[0].target=-1000;s.outputGain.target=f32(target);
        const bool retain=(target&0x7fffffffu)<=0x3727c5ac;bool accepted;
        {Observe observe;++gainEntries;accepted=mac::snapD30GainsFromExistingNodeTargets(s,48000);}
        expect(accepted&&bits(s.outputGain.target)==(retain?target:0u)&&bits(s.outputGain.current)==bits(s.outputGain.target),"epsilon equality/neighbors retain exact old signedzero/subnormal/threshold bits");
    }
}
void neuralReject(World& w,const float* raw,const Model& model,const char* message){
    const auto before=w;const Model modelBefore=model;bool accepted;
    {Observe observe;++neuralEntries;accepted=mac::applyD30NeuralPrepareEffect(raw,model,w.neural.value);}++rejections;
    expect(!accepted&&same(w,before)&&same(model,modelBefore)&&w.owner.intact()&&w.neural.intact(),message);
}
void gainReject(World& w,float rate,const char* message){
    const auto before=w;bool accepted;{Observe observe;++gainEntries;accepted=mac::snapD30GainsFromExistingNodeTargets(w.owner.value,rate);}++rejections;
    expect(!accepted&&same(w,before)&&w.owner.intact()&&w.neural.intact(),message);
}
void guards(const Model& model,std::uint64_t mode){
    World w=fixture(1000);Raw raw{{.1f,.2f,.3f,.4f}};
    neuralReject(w,nullptr,model,"nullRaw4 rejected before read");
    alignas(16)std::array<std::uint8_t,32> unaligned{};
    neuralReject(w,reinterpret_cast<const float*>(unaligned.data()+1),model,"misaligned Raw4 rejected atomically");
    neuralReject(w,reinterpret_cast<const float*>(~std::uintptr_t(3)),model,"overflowed16B raw span rejected before read");
    neuralReject(w,w.neural.value.features.data(),model,"raw span inside neural rejected before writes");
    neuralReject(w,w.neural.value.hyperScratch.data()+30,model,"partial raw span crossing neural end rejected before read");
    neuralReject(w,model.network.input.data(),model,"raw span inside immutable model rejected");
    neuralReject(w,model.initialHidden.data()+46,model,"partial raw span crossing model end rejected before read");
    Guarded<Model> changed;changed.value=model;
    for(auto bias:{0x80000000u,0x3f800000u,0xbf800000u,0x7fc12345u,0x7f812345u,0x7f800000u,0xff800000u}){
        changed.value.network.outputBias=f32(bias);neuralReject(w,raw.data(),changed.value,"model outputBias must be BITS+0; const model and state preserved");}
    for(float invalid:{f32(0x7fc12345),f32(0x7f812345),INFINITY,-INFINITY}){
        for(unsigned slot=0;slot<4;++slot){auto bad=raw;bad[slot]=invalid;neuralReject(w,bad.data(),model,"each nonfinite Raw4 slot rejects atomically");}
        for(unsigned field=0;field<5;++field){World bad=fixture();float rate=48000;
            if(field==0)bad.owner.value.audio[0].target=invalid;else if(field==1)bad.owner.value.audio[1].target=invalid;
            else if(field==2)bad.owner.value.outputGain.target=invalid;else if(field==3)bad.owner.value.polarityGain.target=invalid;else rate=invalid;
            gainReject(bad,rate,"every actually read nonfinite presnap input rejects both gains and entire world atomically");
        }
    }
    for(float db:{std::numeric_limits<float>::max(),770.f}){World bad=fixture();
        bad.owner.value.audio[0].target=db;bad.owner.value.outputGain.target=-std::numeric_limits<float>::max();
        gainReject(bad,96000,"output exp10f or finite-target difference overflow rejects before Fs/current/target stores");}
    // Defensive derived-value checks OUTSIDE the valid prepared model/arithmetic
    // precondition; they do not assert a failure for the actual Source model.
    for(unsigned poison=0;poison<4;++poison){changed.value=model;
        if(poison==0)changed.value.scaleBias[0]=INFINITY;
        else if(poison==1)changed.value.offsetBias[0]=f32(0x7fc12345);
        else if(poison==2)changed.value.hyperBias[32]=INFINITY;
        else changed.value.hyperBias[32]=f32(0x7fc12345);
        auto explicitResult=w.neural.value;expect(!neuralReference(raw,changed.value,explicitResult),"poison produces a nonfinite regenerated group in explicit reference");
        neuralReject(w,raw.data(),changed.value,"generated-array failure discards entire staged neural state, preserving scratch and old currents");
    }
    changed.value=model;changed.value.hyperWeights.fill(0);changed.value.hyperBias.fill(0);
    for(unsigned i=32;i<48;++i)changed.value.hyperBias[i]=1;
    changed.value.scaleBias.fill(std::numeric_limits<float>::max());changed.value.scaleMatrix.fill(std::numeric_limits<float>::max());
    expect(finiteValues(changed.value.scaleBias)&&finiteValues(changed.value.scaleMatrix),"finite OWN negative-robustness model starts with finite projection operands");
    neuralReject(w,raw.data(),changed.value,"finite model operands with overflowing generated arithmetic reject atomically");
    expect(changed.intact()&&fpcr()==mode,"guard model redzones and FPCR");
}
float multiply(float a,float b){float result;asm volatile("fmul %s[out], %s[a], %s[b]":[out]"=&w"(result):[a]"w"(a),[b]"w"(b));return result;}
void independentGain(float* samples,GainState& gain){
    std::array<float,3> raw{{gain.current,gain.target,gain.remainingSamples}};
    ownedMacMonoGain::process(samples,raw.data());gain={raw[0],raw[1],raw[2]};
}
void explicitActive(const float* input,float* output,World& w,const Model& model){auto& s=w.owner.value;
    for(unsigned i=0;i<32;++i)output[i]=multiply(input[i],s.levels.inputLinear);
    expect(mac::updateD30Condition(s.nativeCurrent,model,w.neural.value),"explicit active conditioner accepts");
    mac::processD30CoreBlock32(output,output,model,w.neural.value);
    for(unsigned i=0;i<32;++i)output[i]=multiply(output[i],s.levels.compensationLinear);
    for(unsigned i=0;i<32;++i)output[i]=multiply(output[i],s.levels.outputLinear);
    independentGain(output,s.outputGain);independentGain(output,s.polarityGain);
}
bool qualifiedForceSequence(World& w,const Model& model){auto& s=w.owner.value;
    // Previously qualified owner is a dependency here, not a new independent
    // owner oracle. Each of its stages remains an explicit call.
    return mac::forceOwnerPublic5(s)&&mac::forceOwnerMono5(s)
        &&mac::forceOwnerInner4(s,model,w.neural.value)&&mac::forceOwnerOutputPolarity2(s);
}
void composition(const Model& model,std::uint64_t mode){
    for(float rate:{22050.f,44100.f,48000.f,96000.f}){
        World actual=fixture(1001),expected=actual,wrong=actual;auto& s=actual.owner.value;
        const auto rawBefore=s.nativeCurrent;const auto original=actual;
        for(auto* w:{&actual,&expected,&wrong}){
            w->owner.value.publicD30[0].target=.25f;w->owner.value.publicD30[1].target=.75f;
            w->owner.value.publicD30[2].target=.6f;w->owner.value.publicD30[3].target=.85f;
            w->owner.value.publicD30[4].target=6;
        }
        bool accepted,ref;{Observe observe;
            ref=neuralReference(expected.owner.value.nativeCurrent,model,expected.neural.value);
            ++neuralEntries;accepted=mac::applyD30NeuralPrepareEffect(s.nativeCurrent.data(),model,actual.neural.value);
        }
        expect(ref&&accepted&&same(actual.neural,expected.neural)&&same(s.nativeCurrent,rawBefore),"neural effect uses EXISTING Raw4 before public forces");
        expect(same(actual.neural.value.recurrent.scratch,original.neural.value.recurrent.scratch),"warm scratch remains intact through numerical prepare");
        const auto nodesBefore=s;
        {Observe observe;gainReference(expected.owner.value,rate);++gainEntries;accepted=mac::snapD30GainsFromExistingNodeTargets(s,rate);}
        expect(accepted&&same(s,expected.owner.value)&&same(s.publicD30,nodesBefore.publicD30)&&same(s.audio,nodesBefore.audio),"gain presnap uses OLD Audio0dB and never forces pending public+6dB");
        expect(s.outputGain.current==1&&s.outputGain.remainingSamples==0,"old output target snaps current1 before public forces");
        {Observe observe;expect(qualifiedForceSequence(actual,model)&&qualifiedForceSequence(expected,model),"explicit public/Mono/inner/conditioner/audio forces accepted");}
        expect(same(actual,expected)&&s.outputGain.current==1&&s.outputGain.target>1&&s.outputGain.remainingSamples>0,"new public+6 schedules output ramp AFTER presnap, no automatic second snap");
        expect(s.publicD30[3].steps==256&&s.publicD30[3].remaining==0&&bits(s.nativeCurrent[2])==bits(.85f),"public force snaps Master without another256-step ramp");
        // Deliberately wrong late snap is a counterexample, not an alternate
        // expected path. It removes the scheduled ramp and changes gain audio.
        wrong=actual;{Observe observe;++gainEntries;expect(mac::snapD30GainsFromExistingNodeTargets(wrong.owner.value,rate),"deliberately wrong late snap completes");}
        expect(wrong.owner.value.outputGain.current==wrong.owner.value.outputGain.target&&wrong.owner.value.outputGain.remainingSamples==0,"wrong late snap demonstrably removes scheduled output ramp");
        std::array<float,32> correctGainAudio,wrongGainAudio;correctGainAudio.fill(1);wrongGainAudio.fill(1);
        auto correctGain=s.outputGain,wrongGain=wrong.owner.value.outputGain;
        {Observe observe;mac::processMonoGainBlock32(correctGainAudio.data(),correctGain);mac::processMonoGainBlock32(wrongGainAudio.data(),wrongGain);}
        expect(correctGainAudio[0]==1&&wrongGainAudio[0]==wrong.owner.value.outputGain.target&&!same(correctGainAudio,wrongGainAudio),"qualified gain leaf exposes wrong-order waveform without fitting");++orderWitnesses;
        Guarded<std::array<float,32>> input,audio,expectedAudio;
        for(unsigned block=0;block<8;++block){
            for(unsigned i=0;i<32;++i)input.value[i]=float(int((i*17+block*3)%97)-48)*.0003f;
            const auto inputBefore=input;bool ok;
            {Observe observe;explicitActive(input.value.data(),expectedAudio.value.data(),expected,model);
                ok=mac::processD30ActiveBlock32(input.value.data(),audio.value.data(),s.nativeCurrent,s.levels,
                    model,actual.neural.value,s.outputGain,s.polarityGain);}
            ++activeBlocks;
            expect(ok&&same(audio.value,expectedAudio.value)&&same(actual,expected),"prepared effects/forces to active32 matches explicit multiplies, qualified neural/owner and independent MonoGain");
            expect(same(input,inputBefore)&&input.intact()&&audio.intact()&&expectedAudio.intact()
                &&actual.owner.intact()&&actual.neural.intact()&&fpcr()==mode,"active continuation inputs/redzones/FPCR preserved");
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
    RestoreFp restore;Guarded<Model> model;data::makeModel(0,model.value);const auto before=model;
    for(const std::uint64_t mode:{std::uint64_t(0),std::uint64_t(0x01000000)}){
        fpcr(mode);expect(fpcr()==mode,"caller configures FPCR0/FZ1");
        phase="neural final effect";neuralCases(mode);
        phase="gain presnap";gainCases(mode);
        phase="guards";guards(model.value,mode);
        phase="force order and active";composition(model.value,mode);
    }
    expect(same(model,before)&&model.intact(),"entire trained fixture model remains byte-identical");
    expect(news==0&&deletes==0,"zero observed ordinary C++ new/delete in direct effect/reference/force/active calls");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"neural_effect_entries\":%llu,\"gain_presnap_entries\":%llu,\"guard_rejections\":%llu,\"reference_retained_selections\":%llu,\"reference_changed_selections\":%llu,\"active_blocks\":%llu,\"wrong_order_witnesses\":%llu,\"failures\":%llu,\"new\":%llu,\"delete\":%llu,\"fpcr_modes\":[0,16777216],\"qualification\":\"owned_static_d30_numerical_prepare_effects_and_prepared_composition\",\"new_original_calls\":0}\n",
        failures?"false":"true",checks,neuralEntries,gainEntries,rejections,retainedSelections,changedSelections,activeBlocks,orderWitnesses,failures,news.load(),deletes.load());
    return failures?1:0;
}
