#include "RecoveredMacModTremoloControls.hpp"
#include "RecoveredMacModChorusLifecycle.hpp"
#include "../RecoveredModMono.hpp"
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
    static bool valid(const NativeSignalPath& p){return p.modulationValid;}
};
}
namespace {
namespace tm=mod::mac;
using Block=std::array<float,32>;
static_assert(sizeof(mod::ModMonoState)==19180);
static_assert(sizeof(mod::ModChorusState)==16960);
static_assert(sizeof(mod::ModTriangleState)==40);
unsigned checks=0,rateDiscriminators=0,publicRateDiscriminators=0;
bool tracking=false;
std::size_t allocations=0,deallocations=0;
void require(bool v,const char* message){++checks;if(!v)throw std::runtime_error(message);}
float f(std::uint32_t v){float x;std::memcpy(&x,&v,4);return x;}
std::uint32_t w(float x){std::uint32_t v;std::memcpy(&v,&x,4);return v;}
template<class T>bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof(T))==0;}
void* allocate(std::size_t n,std::size_t alignment=0){
    if(tracking)++allocations;void* p=nullptr;
    if(alignment){if(posix_memalign(&p,alignment,n?n:1))p=nullptr;}else p=std::malloc(n?n:1);
    if(!p)throw std::bad_alloc();return p;
}
void release(void* p)noexcept{if(tracking&&p)++deallocations;std::free(p);}
std::uint64_t fpcr()noexcept{std::uint64_t v;asm volatile("mrs %0, fpcr":"=r"(v));return v;}
void setFpcr(std::uint64_t v)noexcept{asm volatile("msr fpcr, %0"::"r"(v):"memory");}
struct CallerFpcr {
    std::uint64_t old;
    explicit CallerFpcr(std::uint64_t v):old(fpcr()){setFpcr(v);}
    ~CallerFpcr(){setFpcr(old);}
};
struct RateVector {std::uint32_t control,expectedHz,expectedIncrement;};
struct StepVector {std::uint32_t milliseconds,sampleRate,expectedStep;};
struct PhaseLevelVector {std::uint32_t phase,increment,phaseOffset,level,target,rise,fall,expectedPhase,expectedShifted,expectedLevel;};
struct VoiceTraceVector {std::uint32_t phase,increment,phaseOffset,level,target,rise,fall,expectedPhase,expectedShifted,expectedLevel;};
#include "RateVoiceVectors.inc"

std::uint32_t stepWord(float ms,float fs){
    for(const auto& v:kStepVectors)if(v.milliseconds==w(ms)&&v.sampleRate==w(fs))return v.expectedStep;
    throw std::runtime_error("required independent step anchor absent");
}
template<class V>void supplyVoice(const V& v,mod::ModPrimaryVoiceState& s){
    s.phase=f(v.phase);s.increment=f(v.increment);s.phaseOffset=f(v.phaseOffset);
    s.level=f(v.level);s.levelTarget=f(v.target);s.levelRise=f(v.rise);s.levelFall=f(v.fall);
}
template<class V>void checkVoice(const V& v,mod::ModPrimaryVoiceState& s){
    const auto oldFiltered=w(s.slew.current);
    require(mod::advanceModPrimaryVoiceMacWave(s),"finite phase/level vector rejected");
    require(w(s.phase)==v.expectedPhase&&w(s.reportedPhase)==v.expectedPhase
        &&w(s.shiftedPhase)==v.expectedShifted&&w(s.level)==v.expectedLevel,
        "independent phase/level state words differ");
    require(w(s.levelTarget)==v.target&&w(s.levelRise)==v.rise&&w(s.levelFall)==v.fall
        &&w(s.phaseOffset)==v.phaseOffset&&w(s.increment)==v.increment,
        "phase/level advance changed supplied controls");
    require(w(s.output)==oldFiltered,"voice no longer retains old slew value after wave");
    require(fpcr()==0,"phase/level changed caller FPCR");
}
void frozenMath(){
    require(std::size(kRateVectors)>=512&&std::size(kStepVectors)>=128
        &&std::size(kPhaseLevelVectors)>=192&&std::size(kVoiceTraceVectors)==128,
        "independent rate/voice corpus incomplete");
    for(const auto& v:kRateVectors){
        float out=-99.f;mod::ModTremoloCoreState mac,legacy;
        require(tm::mapMacModTremoloRate(f(v.control),out)&&w(out)==v.expectedHz,
            "independent normalized-rate word differs");
        require(mod::setModTremoloRateMac(f(v.control),mac)&&w(mac.frequency)==v.expectedHz
            &&w(mac.voice.increment)==v.expectedIncrement&&w(mac.nativeRate)==v.control,
            "rate Core setter differs from independent Hertz/increment words");
        mod::setModTremoloRate(f(v.control),legacy);
        if(w(legacy.frequency)!=v.expectedHz)++rateDiscriminators;
        require(fpcr()==0,"rate mapping changed FPCR");
    }
    require(rateDiscriminators>=20,"corpus lost multiply-before-divide discriminators");
    for(const auto& v:kStepVectors){
        float out=-99.f;mod::ModTremoloCoreState s;s.voice.slew.sampleRate=f(v.sampleRate);
        require(tm::mapMacModTremoloVoiceStep(f(v.milliseconds),f(v.sampleRate),out)
            &&w(out)==v.expectedStep,"independent envelope step differs");
        require(mod::setModTremoloVoiceRiseMac(f(v.milliseconds),s)
            &&mod::setModTremoloVoiceFallMac(f(v.milliseconds),s)
            &&w(s.voice.levelRise)==v.expectedStep&&w(s.voice.levelFall)==v.expectedStep,
            "envelope Core setters differ from frozen step words");
    }
    for(const auto& v:kPhaseLevelVectors){
        mod::ModPrimaryVoiceState s;s.slew.mode=0;s.slew.current=.25f;supplyVoice(v,s);checkVoice(v,s);
    }
    mod::ModPrimaryVoiceState s;
    for(unsigned i=0;i<std::size(kVoiceTraceVectors);++i){
        const auto& v=kVoiceTraceVectors[i];
        if(i%32==0){s=mod::ModPrimaryVoiceState{};s.slew.mode=0;s.slew.current=.25f;}
        else require(w(s.phase)==v.phase&&w(s.level)==v.level,"frozen trace has a discontinuous state");
        supplyVoice(v,s);checkVoice(v,s);
    }
}
void gatesAndGuards(){
    constexpr std::array<std::uint32_t,13> input{{0xff7fffff,0xbfc00000,0xbf000001,0xbf000000,
        0xbeffffff,0x80000000,0x00000000,0x3effffff,0x3f000000,0x3f000001,0x3f800000,0x3fc00000,0x7f7fffff}};
    for(unsigned i=0;i<input.size();++i){
        const auto expected=i>=8?0x3f800000u:0u;float out=-99.f;mod::ModTremoloCoreState s;
        require(tm::mapMacModTremoloVoiceTarget(f(input[i]),out)&&w(out)==expected
            &&mod::setModTremoloVoiceGateMac(f(input[i]),s)&&w(s.voice.levelTarget)==expected,
            "gate ties-away boundary or positive-zero result differs");
    }
    const float nan=std::numeric_limits<float>::quiet_NaN(),inf=std::numeric_limits<float>::infinity();
    for(float bad:{nan,inf,-inf,-.125f,1.125f}){
        float out=-99.f;mod::ModTremoloCoreState s;const auto before=s;
        require(!tm::mapMacModTremoloRate(bad,out)&&out==-99.f
            &&!mod::setModTremoloRateMac(bad,s)&&same(s,before),"invalid normalized rate committed state/output");
    }
    for(float bad:{nan,inf,-inf}){
        float out=-99.f;mod::ModTremoloCoreState s;const auto before=s;
        require(!tm::mapMacModTremoloVoiceTarget(bad,out)&&out==-99.f
            &&!mod::setModTremoloVoiceGateMac(bad,s)&&same(s,before),"invalid gate committed state/output");
        require(!tm::mapMacModTremoloVoiceStep(bad,48000.f,out)&&out==-99.f
            &&!mod::setModTremoloVoiceRiseMac(bad,s)&&!mod::setModTremoloVoiceFallMac(bad,s)
            &&same(s,before),"invalid envelope milliseconds committed state/output");
        require(!mod::setModTremoloFrequencyMac(bad,s)&&same(s,before),"invalid physical rate committed state");
    }
    for(float bad:{nan,inf,-1.f,0.f}){
        float out=-99.f;mod::ModTremoloCoreState s;s.depthTiming.sampleRate=s.voice.slew.sampleRate=bad;const auto before=s;
        require(!tm::mapMacModTremoloVoiceStep(1.f,bad,out)&&out==-99.f
            &&!mod::setModTremoloVoiceRiseMac(1.f,s)&&!mod::setModTremoloVoiceFallMac(1.f,s)
            &&!mod::setModTremoloFrequencyMac(1.f,s)&&same(s,before),"invalid supplied Fs committed state/output");
    }
    float out=-99.f;const float maximum=std::numeric_limits<float>::max();
    require(tm::mapMacModTremoloVoiceStep(maximum,maximum,out)&&w(out)==0,
        "permitted positive product overflow did not produce zero step");
    require(tm::mapMacModTremoloVoiceStep(-maximum,maximum,out)&&out==1.f,
        "permitted negative product overflow did not select maxNum1");
    mod::ModTremoloCoreState s;
    require(mod::setModTremoloFrequencyMac(-6000.f,s)&&s.voice.increment==-.125f,
        "finite private free-rate callback invented a nonnegative clamp");
    for(unsigned i=0;i<4;++i){
        mod::ModPrimaryVoiceState voice;
        switch(i){case 0:voice.level=nan;break;case 1:voice.levelTarget=nan;break;
            case 2:voice.levelRise=nan;break;default:voice.levelFall=nan;break;}
        const auto before=voice;
        require(!mod::advanceModPrimaryVoiceMacWave(voice)&&same(voice,before),
            "invalid voice-level tuple advanced phase before rejection");
    }
}
void preparationAndEvents(){
    auto s=std::make_unique<mod::ModMonoState>();auto direct=std::make_unique<mod::ModMonoState>();
    auto c=std::make_unique<tm::MacModChorusRuntimeState>();
    require(mod::prepareModMonoMac(48000.f,{.5f,.5f,1.f,0.f,0.f},*s),"Mac Mono preparation failed");
    require(w(s->tremolo.voice.levelRise)==stepWord(1000.f,48000.f)
        &&w(s->tremolo.voice.levelFall)==stepWord(1000.f,48000.f)
        &&s->tremoloParameters[9].target==1000.f&&s->tremoloParameters[9].current==1000.f
        &&s->tremoloParameters[10].target==1000.f&&s->tremoloParameters[10].current==1000.f,
        "Mac preparation retained legacy1ms or mismatched private9/10 seeds");
    mod::prepareModMono(48000.f,{.5f,.5f,1.f,0.f,0.f},*direct);
    require(direct->tremoloParameters[9].target==1.f&&direct->tremoloParameters[10].target==1.f
        &&w(direct->tremolo.voice.levelRise)==stepWord(1.f,48000.f),"Mac voice defaults leaked into legacy preparation");
    for(const auto& v:kRateVectors){
        const float rate=f(v.control),oldRate=rate==0.f?.5f:0.f;
        require(mod::prepareModMonoMac(48000.f,{oldRate,.5f,1.f,0.f,0.f},*s)
            &&tm::prepareMacModChorusSourceSelected(48000.f,oldRate,.5f,0.f,0,*c)
            &&mod::prepareModMonoMac(48000.f,{rate,.5f,1.f,0.f,0.f},*direct),"rate/event preparation failed");
        const auto phase=s->tremolo.voice.phase;
        mod::setModMonoParameter(mod::ModMonoParameter::rate,rate,*s);Block b;b.fill(.125f);
        require(mod::processModMonoMacClockedBlock32(b.data(),*s,*c,nullptr),"forced public rate event failed");
        require(w(s->tremolo.frequency)==v.expectedHz&&w(s->tremolo.voice.increment)==v.expectedIncrement
            &&w(s->tremolo.frequency)==w(direct->tremolo.frequency)
            &&w(s->tremolo.voice.increment)==w(direct->tremolo.voice.increment)
            &&w(s->tremoloParameters[0].target)==v.expectedHz&&w(s->tremolo.nativeRate)==v.control,
            "public rate fanout and direct Mac preparation disagree");
        require(w(c->rate)==v.control&&w(s->chorusParameters[0].target)==v.control
            &&s->tremolo.voice.phase==phase,"public rate corrupted normalized C value or advanced dormant T phase");
        mod::ModTremoloCoreState legacy;mod::setModTremoloRate(rate,legacy);
        if(w(legacy.frequency)!=v.expectedHz)++publicRateDiscriminators;
    }
    require(publicRateDiscriminators>=20,"public rate fanout lost order discriminators");
    require(mod::prepareModMonoMac(48000.f,{.5f,.5f,1.f,0.f,0.f},*s)
        &&tm::prepareMacModChorusSourceSelected(48000.f,.5f,.5f,0.f,0,*c),"private callback preparation failed");
    s->tremolo.voice.level=.375f;const auto phase=s->tremolo.voice.phase;
    amps::setAmpParameterTarget(s->tremoloParameters[0],-6000.f);
    amps::setAmpParameterTarget(s->tremoloParameters[8],0.f);
    amps::setAmpParameterTarget(s->tremoloParameters[9],0.f);
    amps::setAmpParameterTarget(s->tremoloParameters[10],500.f);
    const auto legacy=*s;Block b;b.fill(.125f);
    require(mod::processModMonoMacClockedBlock32(b.data(),*s,*c,nullptr),"private0/8/9/10 delivery failed");
    require(s->tremolo.frequency==-6000.f&&s->tremolo.voice.increment==-.125f
        &&s->tremolo.voice.levelTarget==0.f&&w(s->tremolo.voice.levelRise)==stepWord(0.f,48000.f)
        &&w(s->tremolo.voice.levelFall)==stepWord(500.f,48000.f)
        &&s->tremolo.voice.phase==phase&&s->tremolo.voice.level==.375f,
        "private callbacks were skipped/swapped or consumed dormant Tremolo state");
    *direct=legacy;b.fill(.125f);mod::processModMonoBlock32(b.data(),*direct);
    require(direct->tremolo.voice.levelTarget==1.f
        &&w(direct->tremolo.voice.levelRise)==w(legacy.tremolo.voice.levelRise)
        &&w(direct->tremolo.voice.levelFall)==w(legacy.tremolo.voice.levelFall),"Mac private8/9/10 leaked into legacy route");
}
NativeSignalParameters params(){
    NativeSignalParameters p;p.modulationProfile=NativeModulationProfile::macArm64;
    p.ampEnabled=false;p.cabinetEnabled=false;p.gateEnabled=false;p.postEffectsEnabled=false;
    p.equalizer.bypassed=true;p.modulation={0.f,.5f,0.f,0.f,0.f};p.sourceInitialModulation=false;
    p.metronome.active=false;p.metronomeTransportPlaying=false;return p;
}
bool silent(const Block& b){return std::all_of(b.begin(),b.end(),[](float v){return v==0.f;});}
bool finite(const Block& b){return std::all_of(b.begin(),b.end(),[](float v){return std::isfinite(v);});}
void nativeAndRealtime(){
    auto p=params();auto path=std::make_unique<NativeSignalPath>();path->prepare(48000.f,p);
    for(unsigned ch=0;ch<2;++ch){
        auto& voice=NativeModulationContextTestAccess::state(*path,ch).tremolo.voice;
        voice.phase=ch?.625f:.125f;voice.increment=.125f;voice.phaseOffset=0.f;
        voice.level=ch?0.f:.75f;voice.levelTarget=ch?1.f:0.f;voice.levelRise=.03125f;voice.levelFall=.015625f;
    }
    Block l;l.fill(.125f);auto r=l;
    require(path->processStereoBlock32(l.data(),r.data()),"Native phase/envelope stereo route rejected");
    const auto& left=NativeModulationContextTestAccess::state(*path,0).tremolo.voice;
    const auto& right=NativeModulationContextTestAccess::state(*path,1).tremolo.voice;
    require(left.phase==.125f&&right.phase==.625f&&left.level==.25f&&right.level==1.f,
        "Native stereo phase/envelope ownership or32-step order differs");
    for(unsigned ch=0;ch<2;++ch)amps::setAmpParameterTarget(
        NativeModulationContextTestAccess::state(*path,ch).tremoloParameters[0],2.f);
    auto& broken=NativeModulationContextTestAccess::state(*path,1).tremolo;
    broken.depthTiming.sampleRate=0.f;const auto oldHz=broken.frequency,oldIncrement=broken.voice.increment;
    l.fill(.125f);r=l;
    require(!path->processStereoBlock32(l.data(),r.data())&&silent(l)&&silent(r)
        &&!NativeModulationContextTestAccess::valid(*path)
        &&broken.frequency==oldHz&&broken.voice.increment==oldIncrement,"invalid free-rate Fs did not silence/latch/preserve rejected setter");
    broken.depthTiming.sampleRate=48000.f;l.fill(.125f);r=l;
    require(!path->processStereoBlock32(l.data(),r.data())&&silent(l)&&silent(r),"field repair bypassed Native failure latch");
    path->prepare(48000.f,p);l.fill(.125f);r=l;
    require(path->processStereoBlock32(l.data(),r.data()),"fresh preparation did not recover rate failure");
    bool ok=true;
    for(unsigned i=0;i<8;++i){l.fill(.125f);r=l;ok=path->processStereoBlock32(l.data(),r.data())&&ok;}
    const auto a=allocations,d=deallocations;const auto caller=fpcr();tracking=true;
    for(unsigned i=0;i<32;++i){
        p.modulation.rate=i%2?.25f:.75f;path->setParameters(p);l.fill(.125f);r=l;
        ok=path->processStereoBlock32(l.data(),r.data())&&finite(l)&&finite(r)&&fpcr()==caller&&ok;
    }
    tracking=false;require(ok&&allocations==a&&deallocations==d,"warm rate/envelope route rejected/allocated/changed FPCR");
}
void normalSubset(){
    const auto caller=fpcr();float target,step,hertz;
    require(tm::mapMacModTremoloVoiceTarget(.5f,target)&&target==1.f,"analytical gate anchor differs");
    require(tm::mapMacModTremoloVoiceStep(0.f,48000.f,step)&&step==1.f,"analytical zero-ms anchor differs");
    require(tm::mapMacModTremoloVoiceStep(1000.f,48000.f,step)&&w(step)==stepWord(1000.f,48000.f),
        "normal1000ms anchor differs");
    require(tm::mapMacModTremoloRate(0.f,hertz)&&w(hertz)==0x3f30a3d7u,"normal rate endpoint differs");
    mod::ModPrimaryVoiceState v;v.phase=.9375f;v.increment=.125f;v.phaseOffset=-.25f;
    v.level=.5f;v.levelTarget=1.f;v.levelRise=.25f;v.slew.current=.25f;v.slew.mode=0;
    require(mod::advanceModPrimaryVoiceMacWave(v)&&v.phase==.0625f&&v.shiftedPhase==.8125f
        &&v.level==.75f&&v.output==.25f,"normal phase/envelope analytical anchor differs");
    require(fpcr()==caller,"analytical subset changed caller FPCR");
}
}
void*operator new(std::size_t n){return allocate(n);}void*operator new[](std::size_t n){return allocate(n);}
void operator delete(void* p)noexcept{release(p);}void operator delete[](void* p)noexcept{release(p);}
void operator delete(void* p,std::size_t)noexcept{release(p);}void operator delete[](void* p,std::size_t)noexcept{release(p);}
void*operator new(std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}void*operator new[](std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}
void operator delete(void* p,std::align_val_t)noexcept{release(p);}void operator delete[](void* p,std::align_val_t)noexcept{release(p);}
void operator delete(void* p,std::size_t,std::align_val_t)noexcept{release(p);}void operator delete[](void* p,std::size_t,std::align_val_t)noexcept{release(p);}
int main(){try{
    {CallerFpcr mode(0);frozenMath();gatesAndGuards();preparationAndEvents();nativeAndRealtime();normalSubset();require(fpcr()==0,"FPCR0 changed");}
    {CallerFpcr mode(1ull<<24);normalSubset();require(fpcr()==(1ull<<24),"FZ1 changed");}
    std::printf("{\"passed\":true,\"checks\":%u,\"rate_vectors\":%zu,\"step_vectors\":%zu,\"phase_vectors\":%zu,\"trace_steps\":%zu,\"rate_order_discriminators\":%u,\"public_rate_order_discriminators\":%u,\"rt_blocks\":32,\"cxx_new\":%zu,\"cxx_delete\":%zu,\"fz1_analytic_only\":true,\"native_admission\":false}\n",
        checks,std::size(kRateVectors),std::size(kStepVectors),std::size(kPhaseLevelVectors),std::size(kVoiceTraceVectors),rateDiscriminators,publicRateDiscriminators,allocations,deallocations);
    return 0;
}catch(const std::exception& e){tracking=false;std::fprintf(stderr,"MacModTremoloControls OWN FAIL: %s\n",e.what());return 1;}}
