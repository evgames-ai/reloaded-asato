#include "RecoveredMacModTremoloMorph.hpp"
#include "RecoveredMacModChorusLifecycle.hpp"
#include "../RecoveredModInitialSelection.hpp"
#include "../../NativeSignalPath.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>

using namespace reloaded::dsp;
namespace reloaded::dsp {
struct NativeModulationContextTestAccess {
    static mod::ModMonoState& state(NativeSignalPath& p,unsigned c){return p.modulation[c];}
    static mod::mac::MacModTremoloMorphRuntime& morph(NativeSignalPath& p,unsigned c){return p.modulationTremoloMorphs[c];}
    static bool valid(const NativeSignalPath& p){return p.modulationValid;}
};
}
namespace {
namespace mc=mod::mac;using Slew=mod::ModSlewState;using Core=mod::ModTremoloCoreState;
using Runtime=mc::MacModTremoloMorphRuntime;using Bank=mc::MacModTremoloWaveBank;
using Access=NativeModulationContextTestAccess;using Block=std::array<float,32>;
static_assert(sizeof(Slew)==64&&sizeof(mod::ModMonoState)==19180&&sizeof(mod::ModChorusState)==16960
    &&sizeof(mod::ModTriangleState)==40&&sizeof(mod::ModCosineWaveState)==28);
unsigned checks=0,providerCalls=0,invalidProviderCalls=0,zeroRows=0;int currentRow=-1;
bool tracking=false;std::size_t allocations=0,deallocations=0;
void require(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
float f(std::uint32_t word){float value;std::memcpy(&value,&word,4);return value;}
std::uint32_t w(float value){std::uint32_t word;std::memcpy(&word,&value,4);return word;}
template<class T>T copy(const T& value){T result;std::memcpy(&result,&value,sizeof(T));return result;}
template<class T>bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof(T))==0;}
void* allocate(std::size_t size,std::size_t alignment=0){
    if(tracking)++allocations;void* pointer=nullptr;
    if(alignment){if(posix_memalign(&pointer,alignment,size?size:1))pointer=nullptr;}else pointer=std::malloc(size?size:1);
    if(!pointer)throw std::bad_alloc();return pointer;
}
void release(void* pointer)noexcept{if(tracking&&pointer)++deallocations;std::free(pointer);}
std::uint64_t fpcr(){std::uint64_t value;asm volatile("mrs %0,fpcr":"=r"(value));return value;}
void setFpcr(std::uint64_t value){asm volatile("msr fpcr,%0"::"r"(value):"memory");}
struct CallerFpcr {std::uint64_t old;explicit CallerFpcr(std::uint64_t value):old(fpcr()){setFpcr(value);}~CallerFpcr(){setFpcr(old);}};
struct MorphPrepareVector {
    std::uint32_t Fs,aRelease,aDownTime,aScale,aFlag,aExpReturn,aPowerReturn;
    std::uint32_t bRelease,bDownTime,bScale,bFlag,bExpReturn,bPowerReturn;
    std::uint32_t aAttackStep,aReleaseStep,aExponent,aExpArgument,aDownBase,aUpCurve,aDownCurve,aMinimum;
    std::uint32_t bAttackStep,bReleaseStep,bExponent,bExpArgument,bDownBase,bUpCurve,bDownCurve,bMinimum;
};
struct TremoloRetimeVector {
    std::uint32_t shapeBias,raw,aFs,aRelease,aDownTime,aScale,aFlag,aUpReturn,aDownReturn;
    std::uint32_t bFs,bRelease,bDownTime,bScale,bFlag,bUpReturn,bDownReturn;
    std::uint32_t sum,quarter,aAttackStep,aReleaseStep,aUpBase,aDownBase,aExponent,aUpCurve,aDownCurve,aMinimum;
    std::uint32_t bAttackStep,bReleaseStep,bUpBase,bDownBase,bExponent,bUpCurve,bDownCurve,bMinimum;
};
#include "TremoloMorphVectors.inc"
struct Probe {
    Slew* a=nullptr;Slew* b=nullptr;
    std::array<Slew,4> beforeA,beforeB;
    std::array<unsigned,4> kinds{};
    std::array<std::uint32_t,4> args{},exponents{},returns{};
    unsigned calls=0;bool okay=true;int badReturn=-1;
};
float supplied(unsigned kind,float argument,float exponent,void* context)noexcept{
    auto& probe=*static_cast<Probe*>(context);const auto index=probe.calls++;
    if(index>=4){probe.okay=false;return 0.f;}
    probe.okay=probe.okay&&probe.kinds[index]==kind&&w(argument)==probe.args[index]
        &&w(exponent)==probe.exponents[index]&&same(*probe.a,probe.beforeA[index])&&same(*probe.b,probe.beforeB[index]);
    return static_cast<int>(index)==probe.badReturn?f(0x7fc12345u):f(probe.returns[index]);
}
float exponential(float argument,void* context)noexcept{return supplied(1,argument,0.f,context);}
float power(float argument,float exponent,void* context)noexcept{return supplied(2,argument,exponent,context);}
Slew poisoned(){
    Slew state;state.sampleRate=state.attack=state.attackStep=state.releaseStep=state.upTime=state.upCurve
        =state.downCurve=state.minimumStep=f(0x7fcabcdeu);
    state.mode=3;state.target=f(0x80000000u);state.intermediate=f(0x7fc23456u);state.current=.375f;return state;
}
void config(Slew& state,std::uint32_t fs,std::uint32_t release,std::uint32_t down,std::uint32_t scale,std::uint32_t flag){
    state.sampleRate=f(fs);state.release=f(release);state.downTime=f(down);state.timeScale=f(scale);state.useTimeScale=flag;
}
void setup(Slew& state,std::uint32_t fs,std::uint32_t attackStep,std::uint32_t releaseStep){
    state.sampleRate=f(fs);state.mode=4;state.attack=state.upTime=f(0x3dcccccdu);
    state.attackStep=f(attackStep);state.releaseStep=f(releaseStep);
}
void finish(Slew& state,std::uint32_t up,std::uint32_t down,std::uint32_t minimum){
    state.upCurve=f(up);state.downCurve=f(down);state.minimumStep=f(minimum);
}
void morphCorpus(){
    require(std::size(kMorphPrepareVectors)==128,"morph vector census");
    for(const auto& vector:kMorphPrepareVectors){
        ++currentRow;auto a=poisoned(),b=poisoned();
        config(a,0x7fc11111u,vector.aRelease,vector.aDownTime,vector.aScale,vector.aFlag);
        config(b,0x7fc22222u,vector.bRelease,vector.bDownTime,vector.bScale,vector.bFlag);
        const auto initialA=copy(a),initialB=copy(b);
        Probe probe;probe.a=&a;probe.b=&b;probe.kinds={1,2,1,2};
        probe.args={vector.aExpArgument,vector.aDownBase,vector.bExpArgument,vector.bDownBase};
        probe.exponents={0,vector.aExponent,0,vector.bExponent};
        probe.returns={vector.aExpReturn,vector.aPowerReturn,vector.bExpReturn,vector.bPowerReturn};
        auto expectedA=copy(a),expectedB=copy(b);
        setup(expectedA,vector.Fs,vector.aAttackStep,vector.aReleaseStep);
        probe.beforeA[0]=copy(expectedA);probe.beforeB[0]=copy(expectedB);
        expectedA.upCurve=f(vector.aUpCurve);probe.beforeA[1]=copy(expectedA);probe.beforeB[1]=copy(expectedB);
        finish(expectedA,vector.aUpCurve,vector.aDownCurve,vector.aMinimum);
        setup(expectedB,vector.Fs,vector.bAttackStep,vector.bReleaseStep);
        probe.beforeA[2]=copy(expectedA);probe.beforeB[2]=copy(expectedB);
        expectedB.upCurve=f(vector.bUpCurve);probe.beforeA[3]=copy(expectedA);probe.beforeB[3]=copy(expectedB);
        finish(expectedB,vector.bUpCurve,vector.bDownCurve,vector.bMinimum);
        require(mc::prepareMacModMorphEnvelopesWithProviders(f(vector.Fs),a,b,{exponential,power,&probe}),"morph coefficient row rejected");
        require(probe.okay&&probe.calls==4,"morph provider arguments/order/store prefixes differ");
        require(same(a,expectedA)&&same(b,expectedB),"morph coefficients/forced fields/history differ");
        require(fpcr()==0,"morph coefficient row changed FPCR");providerCalls+=probe.calls;
        if(currentRow==0)for(int bad=0;bad<4;++bad){
            a=initialA;b=initialB;probe.calls=0;probe.okay=true;probe.badReturn=bad;
            require(!mc::prepareMacModMorphEnvelopesWithProviders(f(vector.Fs),a,b,{exponential,power,&probe})
                &&probe.okay&&probe.calls==static_cast<unsigned>(bad+1),"invalid provider return did not stop at declared prefix");
            require(same(a,probe.beforeA[bad])&&same(b,probe.beforeB[bad]),"late invalid provider rolled back or overcommitted envelopes");
            invalidProviderCalls+=probe.calls;
        }
    }
    currentRow=-1;
}
void retimeCorpus(){
    require(std::size(kTremoloRetimeVectors)==128,"retime vector census");
    for(const auto& vector:kTremoloRetimeVectors){
        ++currentRow;Core core;Runtime runtime;
        core.voice.output=.125f;runtime.siblingVoice.output=-.25f;
        auto& a=core.voice.slew;auto& b=runtime.siblingVoice.slew;a=poisoned();b=poisoned();
        config(a,vector.aFs,vector.aRelease,vector.aDownTime,vector.aScale,vector.aFlag);
        config(b,vector.bFs,vector.bRelease,vector.bDownTime,vector.bScale,vector.bFlag);
        runtime.shapeBias=f(vector.shapeBias);runtime.primary.pendingSlewMode=runtime.sibling.pendingSlewMode=1;
        auto expectedA=copy(a),expectedB=copy(b);Probe probe;probe.a=&a;probe.b=&b;probe.kinds={2,2,2,2};
        const bool zero=f(vector.sum)==0.f;
        if(!zero){
            probe.args={vector.aUpBase,vector.aDownBase,vector.bUpBase,vector.bDownBase};
            probe.exponents={vector.aExponent,vector.aExponent,vector.bExponent,vector.bExponent};
            probe.returns={vector.aUpReturn,vector.aDownReturn,vector.bUpReturn,vector.bDownReturn};
            expectedA.attack=expectedB.attack=expectedA.upTime=f(vector.quarter);
            expectedA.attackStep=f(vector.aAttackStep);expectedA.releaseStep=f(vector.aReleaseStep);
            probe.beforeA[0]=copy(expectedA);probe.beforeB[0]=copy(expectedB);
            expectedA.upCurve=f(vector.aUpCurve);probe.beforeA[1]=copy(expectedA);probe.beforeB[1]=copy(expectedB);
            finish(expectedA,vector.aUpCurve,vector.aDownCurve,vector.aMinimum);
            expectedB.upTime=f(vector.quarter);expectedB.attackStep=f(vector.bAttackStep);expectedB.releaseStep=f(vector.bReleaseStep);
            probe.beforeA[2]=copy(expectedA);probe.beforeB[2]=copy(expectedB);
            expectedB.upCurve=f(vector.bUpCurve);probe.beforeA[3]=copy(expectedA);probe.beforeB[3]=copy(expectedB);
            finish(expectedB,vector.bUpCurve,vector.bDownCurve,vector.bMinimum);
        }else ++zeroRows;
        require(mc::setMacModTremoloMorphParameterWithPower(7,f(vector.raw),core,runtime,zero?nullptr:power,&probe),"retime row rejected");
        require(probe.okay&&probe.calls==(zero?0u:4u),"retime provider arguments/order/store prefixes differ");
        require(w(runtime.smoothing)==vector.sum&&w(runtime.rawSmoothing)==vector.raw,"retime scalar store differs");
        require(same(a,expectedA)&&same(b,expectedB),"retime coefficient/times/untouched field words differ");
        require(runtime.primary.pendingSlewMode==(zero?0u:4u)&&runtime.sibling.pendingSlewMode==(zero?0u:4u)
            &&runtime.primary.dirty==1&&runtime.sibling.dirty==1,"retime did not queue both banks");
        require(runtime.primary.previous.target==.125f&&runtime.primary.previous.intermediate==.125f&&runtime.primary.previous.current==.125f
            &&runtime.sibling.previous.target==-.25f&&runtime.sibling.previous.intermediate==-.25f&&runtime.sibling.previous.current==-.25f
            &&runtime.primary.morph.target==1.f&&runtime.sibling.morph.target==1.f,"startMorph history/order differs");
        require(fpcr()==0,"retime changed FPCR");providerCalls+=probe.calls;
    }
    currentRow=-1;require(zeroRows==16&&providerCalls==960&&invalidProviderCalls==10,"lazy/provider census differs");
}
void fast(Slew& state){state.mode=4;state.attackStep=1.f;state.upCurve=1.f;state.minimumStep=0.f;}
void queueAndCommit(){
    Core core;Runtime runtime;core.voice.output=f(0x7fc12345u);runtime.siblingVoice.output=-.25f;
    runtime.primary.pendingShapeB=6;runtime.primary.pendingInvertA=1;runtime.primary.pendingInvertB=255;
    require(mc::setMacModTremoloMorphParameterWithPower(4,1.9f,core,runtime,nullptr,nullptr),"selector truncation row rejected");
    require(runtime.primary.pendingShapeA==3&&runtime.sibling.pendingShapeA==3&&runtime.primary.first.mode==0
        &&runtime.primary.pendingShapeB==6&&runtime.primary.pendingInvertA==1&&runtime.primary.pendingInvertB==255,
        "selector rounded, changed active/B/invert queues, or missed sibling");
    require(w(runtime.primary.previous.target)==0x7fc12345u&&w(runtime.primary.previous.intermediate)==0x7fc12345u
        &&w(runtime.primary.previous.current)==0x7fc12345u,"startMorph did not copy raw output words");
    runtime.primary.dirty=0;runtime.sibling.dirty=0;runtime.primary.morph.target=0.f;
    require(mc::setMacModTremoloMorphParameterWithPower(4,1.2f,core,runtime,nullptr,nullptr)
        &&runtime.primary.dirty==0&&runtime.primary.morph.target==0.f,"duplicate pending shape restarted transition");
    core=Core{};runtime=Runtime{};runtime.primary.morph.current=.5f;runtime.primary.previous.current=.75f;
    require(mc::setMacModTremoloMorphParameter(4,4.f,core,runtime)&&runtime.primary.pendingShapeA==5
        &&runtime.primary.previous.current==.75f&&runtime.primary.morph.target==1.f,"nonzero morph restart reset previous history");
    core=Core{};Bank bank;auto& voice=core.voice;voice.phase=0.f;voice.increment=.25f;
    voice.slew.current=.25f;voice.slew.mode=0;voice.slew.attackStep=voice.slew.upCurve=1.f;voice.slew.minimumStep=0.f;
    voice.wave.invert=0xabcd0000u;bank.secondWave.invert=0xf0000000u;bank.first.mode=4;bank.dirty=1;
    bank.pendingShapeA=5;bank.pendingShapeB=6;bank.pendingInvertA=1;bank.pendingInvertB=255;bank.pendingSlewMode=4;
    fast(bank.morph);bank.morph.target=1.f;bank.morph.intermediate=bank.morph.current=.5f;
    fast(bank.previous);bank.previous.intermediate=bank.previous.current=.75f;
    require(mc::advanceMacModPrimaryVoiceWithMorph(voice,bank)&&voice.output==.5f,"morph used post-advance envelope/previous value");
    require(bank.first.mode==5&&bank.second.mode==6&&voice.slew.mode==4&&bank.morph.target==0.f&&bank.dirty==1
        &&voice.wave.invert==0xabcd0001u&&bank.secondWave.invert==0xf00000ffu,"deferred commit order or low invert byte differs");
    require(mc::advanceMacModPrimaryVoiceWithMorph(voice,bank)&&voice.output==.25f&&bank.dirty==0&&voice.slew.current==.5f,
        "second morph half failed to retain old slew output/clear dirty");
    voice=mod::ModPrimaryVoiceState{};voice.phase=.25f;bank=Bank{};bank.first.mode=4;
    bank.morph.current=bank.previous.current=f(0x7fc12345u);bank.pendingShapeA=0xffffffffu;
    require(mc::advanceMacModPrimaryVoiceWithMorph(voice,bank)&&voice.output==0.f&&std::isnan(bank.morph.current),
        "dirtyfalse read poisoned unused envelopes/pending state");
}
void controlsAndGuards(){
    Core core;Runtime runtime;core.voice.wave.warp=.375f;runtime.siblingVoice.wave.warp=-.25f;
    const auto second=copy(runtime.primary.secondWave);const auto morph=copy(runtime.primary.morph);
    require(mc::setMacModTremoloMorphParameterWithPower(5,.25f,core,runtime,nullptr,nullptr)
        &&core.voice.wave.split==.625f&&runtime.siblingVoice.wave.split==.625f
        &&runtime.primary.rawWaveControl==.25f&&runtime.sibling.rawWaveControl==.25f
        &&core.voice.wave.warp==.375f&&runtime.siblingVoice.wave.warp==-.25f
        &&same(runtime.primary.secondWave,second)&&same(runtime.primary.morph,morph),"private5 raw/split mutated warp/Bwave/morph");
    const float phase=core.voice.phaseOffset;
    require(mc::setMacModTremoloMorphParameterWithPower(6,2.f,core,runtime,nullptr,nullptr)
        &&runtime.halfControl6==1.f&&core.voice.phaseOffset==phase,"private6 invented a phase consumer");
    for(unsigned slot:{0u,3u,8u,0xffffffffu}){
        const auto a=copy(core);const auto b=copy(runtime);
        require(!mc::setMacModTremoloMorphParameter(slot,0.f,core,runtime)&&same(core,a)&&same(runtime,b),"unsupported slot changed state");
    }
    for(float invalid:{f(0x7fc12345u),std::numeric_limits<float>::infinity()}){
        const auto a=copy(core);const auto b=copy(runtime);
        require(!mc::setMacModTremoloMorphParameter(4,invalid,core,runtime)&&same(core,a)&&same(runtime,b),"nonfinite control changed state");
    }
    for(float fs:{0.f,-48000.f,f(0x7fc12345u)}){
        Slew a,b;const auto beforeA=copy(a),beforeB=copy(b);Probe probe;
        require(!mc::prepareMacModMorphEnvelopesWithProviders(fs,a,b,{exponential,power,&probe})
            &&same(a,beforeA)&&same(b,beforeB)&&probe.calls==0,"invalid Fs changed envelope/called provider");
    }
    Slew a,b;const auto beforeA=copy(a),beforeB=copy(b);
    require(!mc::prepareMacModMorphEnvelopesWithProviders(48000.f,a,b,{})&&same(a,beforeA)&&same(b,beforeB),"null provider changed packet");
    core=Core{};runtime=Runtime{};require(!mc::prepareMacModTremoloMorph48k(core,runtime)&&!runtime.prepared,"unprepared Core admitted");
}
void analytic(){
    const auto caller=fpcr();Slew a,b;a.useTimeScale=b.useTimeScale=1;a.timeScale=b.timeScale=0.f;
    a.target=f(0x7fc12345u);b.current=-0.f;
    require(mc::prepareMacModMorphEnvelopes(48000.f,a,b)&&a.mode==4&&b.mode==4
        &&a.attackStep==0.f&&b.attackStep==0.f&&a.upCurve==0.f&&b.upCurve==0.f
        &&a.downCurve==0.f&&b.downCurve==0.f&&a.minimumStep==0.f&&b.minimumStep==0.f
        &&w(a.target)==0x7fc12345u&&w(b.current)==0x80000000u,"real exp2f0/powf0^0 analytic anchor differs");
    require(fpcr()==caller,"analytic coefficient prep changed FPCR");
}
NativeSignalParameters parameters(){
    NativeSignalParameters p;p.modulationProfile=NativeModulationProfile::macArm64;p.macTremoloClock=true;p.macTremoloMorph=true;
    p.ampEnabled=p.cabinetEnabled=p.gateEnabled=p.postEffectsEnabled=false;p.equalizer.bypassed=true;
    p.modulation={.5f,.5f,0.f,0.f,0.f};p.metronome.active=false;p.metronomeTransportPlaying=false;return p;
}
bool silent(const Block& block){return std::all_of(block.begin(),block.end(),[](float value){return value==0.f;});}
void nativeRoutes(){
    auto p=parameters();auto path=std::make_unique<NativeSignalPath>();Block left,right;
    for(bool sourceInitial:{false,true}){
        p.sourceInitialModulation=sourceInitial;path->prepare(48000.f,p);
        for(unsigned c=0;c<2;++c){
            auto& runtime=Access::morph(*path,c);require(runtime.prepared&&runtime.primary.morph.mode==4
                &&runtime.primary.morph.attack==.1f&&runtime.primary.previous.upTime==.1f,"Native prepare missed morph owner");
            fast(runtime.primary.morph);fast(runtime.primary.previous);
            amps::setAmpParameterTarget(Access::state(*path,c).tremoloParameters[4],3.9f);
        }
        left.fill(.125f);right=left;
        require(path->processStereoBlock32(left.data(),right.data()),"Native morph route rejected valid private shape event");
        for(unsigned c=0;c<2;++c){
            const auto& runtime=Access::morph(*path,c);
            require(runtime.primary.first.mode==4&&runtime.primary.pendingShapeA==4&&runtime.sibling.pendingShapeA==4
                &&runtime.primary.dirty==0,"actual scheduler did not snap/truncate/deliver/commit primary shape");
        }
        Access::morph(*path,1).primary.first.mode=13;left.fill(.125f);right=left;
        require(!path->processStereoBlock32(left.data(),right.data())&&silent(left)&&silent(right)&&!Access::valid(*path),
            "right invalid selected wave did not silence/latch both channels");
        path->prepare(48000.f,p);left.fill(.125f);right=left;
        require(path->processStereoBlock32(left.data(),right.data())&&Access::valid(*path),"fresh Native prepare did not recover morph latch");
        Access::morph(*path,1).siblingVoice.slew.sampleRate=f(0x7fc12345u);
        for(unsigned c=0;c<2;++c)amps::setAmpParameterTarget(Access::state(*path,c).tremoloParameters[7],.1f);
        left.fill(.125f);right=left;
        require(!path->processStereoBlock32(left.data(),right.data())&&silent(left)&&silent(right)&&!Access::valid(*path),
            "private7 sibling-bank failure did not propagate through actual scheduler/stereo latch");
        path->prepare(48000.f,p);
    }
    p=parameters();p.modulation.mode=1.f;path->prepare(48000.f,p);
    for(unsigned c=0;c<2;++c)amps::setAmpParameterTarget(Access::state(*path,c).tremoloParameters[4],1.f);
    left.fill(.125f);right=left;
    require(path->processStereoBlock32(left.data(),right.data()),"dormant Tremolo event rejected");
    for(unsigned c=0;c<2;++c){
        const auto& runtime=Access::morph(*path,c);
        require(runtime.primary.pendingShapeA==3&&runtime.primary.first.mode==0&&runtime.primary.dirty==1
            &&runtime.primary.morph.current==0.f,"dormant Tremolo skipped callback or advanced envelope");
    }
    p=parameters();p.macTremoloClock=false;path->prepare(48000.f,p);left.fill(.125f);right=left;
    require(!path->processStereoBlock32(left.data(),right.data())&&silent(left)&&silent(right),"morph without primary clock admitted");
    p=parameters();path->prepare(48000.f,p);p.macTremoloMorph=false;path->setParameters(p);
    require(!Access::morph(*path,0).prepared&&!Access::morph(*path,1).prepared,"optout did not reprepare/clear runtime");
    left.fill(.125f);right=left;require(path->processStereoBlock32(left.data(),right.data()),"legacy clock route broke on optout");
    p.macTremoloMorph=true;path->setParameters(p);
    require(Access::morph(*path,0).prepared&&Access::morph(*path,1).prepared,"optin did not reprepare both runtimes");
    bool okay=true;
    for(unsigned block=0;block<8;++block){
        for(unsigned c=0;c<2;++c)amps::setAmpParameterTarget(Access::state(*path,c).tremoloParameters[4],float(block%4+1));
        left.fill(.125f);right=left;okay=path->processStereoBlock32(left.data(),right.data())&&okay;
    }
    const auto beforeAllocations=allocations,beforeDeallocations=deallocations;const auto caller=fpcr();tracking=true;
    for(unsigned block=0;block<32;++block){
        for(unsigned c=0;c<2;++c)amps::setAmpParameterTarget(Access::state(*path,c).tremoloParameters[4],float(block%4+1));
        left.fill(.125f);right=left;okay=path->processStereoBlock32(left.data(),right.data())&&fpcr()==caller&&okay;
    }
    tracking=false;require(okay&&allocations==beforeAllocations&&deallocations==beforeDeallocations,"warm Native morph route allocated/rejected/changed FPCR");
}
}
void*operator new(std::size_t n){return allocate(n);}void*operator new[](std::size_t n){return allocate(n);}
void operator delete(void* p)noexcept{release(p);}void operator delete[](void* p)noexcept{release(p);}
void operator delete(void* p,std::size_t)noexcept{release(p);}void operator delete[](void* p,std::size_t)noexcept{release(p);}
void*operator new(std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}void*operator new[](std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}
void operator delete(void* p,std::align_val_t)noexcept{release(p);}void operator delete[](void* p,std::align_val_t)noexcept{release(p);}
void operator delete(void* p,std::size_t,std::align_val_t)noexcept{release(p);}void operator delete[](void* p,std::size_t,std::align_val_t)noexcept{release(p);}
int main(){try{
    {CallerFpcr mode(0);morphCorpus();retimeCorpus();queueAndCommit();controlsAndGuards();analytic();nativeRoutes();require(fpcr()==0,"FPCR0 changed");}
    {CallerFpcr mode(1ull<<24);analytic();require(fpcr()==(1ull<<24),"FZ1 analytic anchor changed FPCR");}
    std::printf("{\"passed\":true,\"checks\":%u,\"morph_vectors\":128,\"retime_vectors\":128,\"expected_words\":4352,\"arithmetic_words\":4080,\"zero_placeholders\":272,\"zero_retime_rows\":%u,\"mock_provider_calls_in_valid_fixtures\":%u,\"invalid_mock_provider_calls\":%u,\"mock_provider_calls_total\":%u,\"rt_stereo_blocks\":32,\"cxx_new\":%zu,\"cxx_delete\":%zu,\"fz1_analytic_only\":true,\"selected_primary_morph_app_activation\":true,\"sibling_audio_qualified\":false,\"private6_consumer_qualified\":false,\"native_admission\":false}\n",checks,zeroRows,providerCalls,invalidProviderCalls,providerCalls+invalidProviderCalls,allocations,deallocations);
    return 0;
}catch(const std::exception& error){tracking=false;std::fprintf(stderr,"MacTremoloMorph OWN FAIL row %d: %s\n",currentRow,error.what());return 1;}}
