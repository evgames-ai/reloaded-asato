#include "RecoveredMacModTremoloMath.hpp"
#include "RecoveredMacModChorusLifecycle.hpp"
#include "../RecoveredModTremolo.hpp"
#include "../RecoveredModMono.hpp"
#include "../../NativeSignalPath.hpp"
#include "../../amps/mac/RecoveredMacGainControls.hpp"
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
    static float levelValue(const NativeSignalPath& p,unsigned c){return p.modulationLevelValues[c];}
};
}
namespace {
namespace tm=mod::mac;
using Block=std::array<float,32>;
unsigned checks=0;bool tracking=false;
std::size_t allocations=0,deallocations=0;
void require(bool value,const char* text){++checks;if(!value)throw std::runtime_error(text);}
float f(std::uint32_t w){float x;std::memcpy(&x,&w,4);return x;}
std::uint32_t w(float x){std::uint32_t result;std::memcpy(&result,&x,4);return result;}
template<class T>bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof(T))==0;}
void* allocate(std::size_t n,std::size_t alignment=0){
    if(tracking)++allocations;void* p=nullptr;
    if(alignment){if(posix_memalign(&p,alignment,n?n:1))p=nullptr;}else p=std::malloc(n?n:1);
    if(!p)throw std::bad_alloc();return p;
}
void release(void* p)noexcept{if(tracking&&p)++deallocations;std::free(p);}
std::uint64_t fpcr()noexcept{
#if defined(__aarch64__)
    std::uint64_t v;asm volatile("mrs %0, fpcr":"=r"(v));return v;
#else
    return 0;
#endif
}
void setFpcr(std::uint64_t v)noexcept{
#if defined(__aarch64__)
    asm volatile("msr fpcr, %0"::"r"(v):"memory");
#else
    (void)v;
#endif
}
struct CallerFpcr {std::uint64_t old;explicit CallerFpcr(std::uint64_t v):old(fpcr()){setFpcr(v);}~CallerFpcr(){setFpcr(old);}};
struct VcaVector {std::uint32_t input,depth,voiceOutput,voiceLevel,baseline,level,expectedWave,expectedExtra,expectedMix,expectedOutput;};
struct ScalarVector {std::uint32_t current,target,remaining,expectedCurrent,expectedRemaining;};
struct CoreVector {std::uint32_t input,expectedOutput,expectedDepth,expectedDepthRemaining,expectedLevel,expectedLevelRemaining;};
#include "TremoloMathVectors.inc"

mod::ModTremoloCoreState coreFixture(){
    mod::ModTremoloCoreState s;
    s.depth={.25f,f(0x3f4ccccdu),96.f};s.level={.75f,f(0x3fa66666u),64.f};
    s.voice.level=s.voice.levelTarget=.375f;s.voice.baseline=.125f;s.voice.output=.75f;
    s.voice.phase=.25f;s.voice.increment=0.f;s.voice.phaseOffset=0.f;
    s.voice.wave.phaseOffset=0.f;s.voice.wave.warp=0.f;s.voice.wave.split=.5f;s.voice.wave.invert=0;
    s.voice.slew.mode=0;s.voice.slew.current=.25f;return s;
}
void frozenMath(){
    require(fpcr()==0,"frozen integer corpus requires FPCR0");
    require(std::size(kVcaVectors)>0&&std::size(kScalarVectors)>0&&std::size(kCoreVectors)==32,"frozen fixture arrays missing");
    for(const auto& v:kVcaVectors){
        const auto r=tm::evaluateMacTremoloVca(f(v.input),f(v.depth),f(v.voiceOutput),f(v.voiceLevel),f(v.baseline),f(v.level));
        require(w(r.wave)==v.expectedWave&&w(r.extra)==v.expectedExtra&&w(r.mix)==v.expectedMix&&w(r.output)==v.expectedOutput,
            "independent VCA stage/output words differ");
        require(fpcr()==0,"VCA changed caller FPCR");
    }
    for(const auto& v:kScalarVectors){
        GainState s{f(v.current),f(v.target),f(v.remaining)};
        const float result=mod::advanceModScalarGain(s);
        require(w(result)==v.expectedCurrent&&w(s.current)==v.expectedCurrent&&w(s.remainingSamples)==v.expectedRemaining
            &&w(s.target)==v.target,"independent scalar state/advanced result differs");
    }
    auto s=coreFixture();auto depth=s.depth,level=s.level;Block audio;
    for(unsigned i=0;i<32;++i){
        const auto& v=kCoreVectors[i];audio[i]=f(v.input);
        require(w(mod::advanceModScalarGain(depth))==v.expectedDepth&&w(depth.remainingSamples)==v.expectedDepthRemaining
            &&w(mod::advanceModScalarGain(level))==v.expectedLevel&&w(level.remainingSamples)==v.expectedLevelRemaining,
            "frozen per-sample scalar trace differs");
    }
    require(mod::processModTremoloCoreMacWaveBlock32(audio.data(),s),"frozen core32 fixture rejected");
    for(unsigned i=0;i<32;++i)require(w(audio[i])==kCoreVectors[i].expectedOutput,"independent core32 PCM differs");
    require(w(s.depth.current)==kCoreVectors[31].expectedDepth&&w(s.depth.remainingSamples)==kCoreVectors[31].expectedDepthRemaining
        &&w(s.level.current)==kCoreVectors[31].expectedLevel&&w(s.level.remainingSamples)==kCoreVectors[31].expectedLevelRemaining,
        "core32 final scalar state differs");
}
void controls(){
    mod::ModTremoloCoreState mac,pe;const float near=f(0x3f000001u),milliseconds=f(0x3fd55554u);
    require(mod::prepareModTremoloCoreMac(48000.f,.5f,near,mac),"Mac cold scalar preparation rejected");
    mod::prepareModTremoloCore(48000.f,.5f,near,pe);
    require(w(mac.depth.current)==0x3f000001u&&w(mac.depth.target)==0x3f000001u&&mac.depth.remainingSamples==0.f
        &&w(pe.depth.target)==0x3f000000u,"Mac near.5 cold zero seed was replaced by PE posthoc retarget");
    require(mac.level.current==1.f&&mac.level.target==1.f&&mac.level.remainingSamples==0.f,
        "cold level offset0 did not seed/snap1");
    require(!mod::prepareModTremoloCoreMac(44100.f,.5f,.5f,mac),"Mac cold scalar preparation admitted non48k");

    require(mod::prepareModTremoloCoreMac(48000.f,.5f,.5f,mac),"prepare warm duplicate");
    mac.depth={.25f,.5f,77.f};mac.level={.75f,1.f,91.f};
    mac.depthTiming.smoothingMilliseconds=mac.levelTiming.smoothingMilliseconds=std::numeric_limits<float>::quiet_NaN();
    const auto d=mac.depth,g=mac.level;float projected=1.f;
    require(mod::setModTremoloIntensityMac(near,mac)&&w(mac.intensity)==0x3f000001u&&same(mac.depth,d),
        "duplicate intensity failed independent value store or changed counter with invalid timing");
    require(mod::setModTremoloLevelOffsetMac(0x1p-23f,mac,&projected)&&w(projected)==0x3f800001u&&same(mac.level,g),
        "duplicate ADD1 failed levelValue prefix or rewrote epsilon-retained target");
    require(!mod::setModTremoloIntensityMac(.75f,mac)&&mac.intensity==.75f&&same(mac.depth,d),
        "rejected intensity timing did not preserve gain and retain value prefix");
    require(!mod::setModTremoloLevelOffsetMac(.5f,mac,&projected)&&projected==1.5f&&same(mac.level,g),
        "rejected level timing did not preserve gain and retain ADD1 prefix");

    require(mod::prepareModTremoloCoreMac(48000.f,.5f,.25f,mac),"prepare timing witness");
    pe=mac;mac.depthTiming.smoothingMilliseconds=pe.depthTiming.smoothingMilliseconds=milliseconds;
    require(mod::setModTremoloIntensityMac(.75f,mac),"Mac depth timing witness rejected");
    mod::setModTremoloIntensity(.75f,pe);
    require(w(mac.depth.remainingSamples)==0x42c00000u&&w(pe.depth.remainingSamples)==0x42800000u,
        "inner depth lost fixed Mac96/PE64 timing witness");
    mac.levelTiming.smoothingMilliseconds=milliseconds;
    require(mod::setModTremoloLevelOffsetMac(.5f,mac,&projected)&&projected==1.5f&&mac.level.target==1.5f
        &&w(mac.level.remainingSamples)==0x42c00000u,"E11 was clamped or used1-minus-offset instead of ADD1");
    const auto before=mac;
    require(!mod::setModTremoloIntensityMac(std::numeric_limits<float>::quiet_NaN(),mac)&&same(mac,before),
        "invalid intensity input changed initial state");
    require(!mod::setModTremoloLevelOffsetMac(std::numeric_limits<float>::infinity(),mac,&projected)&&same(mac,before)&&projected==1.5f,
        "invalid level input changed initial state");
    auto invalid=coreFixture();invalid.depth.current=std::numeric_limits<float>::quiet_NaN();const auto old=invalid;
    Block audio;audio.fill(.125f);const auto oldAudio=audio;
    require(!mod::processModTremoloCoreMacWaveBlock32(audio.data(),invalid)&&same(invalid,old)&&same(audio,oldAudio),
        "invalid initial scalar tuple entered core audio/state mutation");
}
void privateDelivery(){
    auto s=std::make_unique<mod::ModMonoState>();auto c=std::make_unique<tm::MacModChorusRuntimeState>();
    require(mod::prepareModMonoMac(48000.f,{0.f,.5f,1.f,0.f,0.f},*s)
        &&tm::prepareMacModChorusSourceSelected(48000.f,0.f,.5f,0.f,0u,*c),"private C-current preparation rejected");
    s->tremolo.depth={.25f,.25f,0.f};s->tremolo.level={1.f,1.f,0.f};float projected=1.f;
    s->tremolo.depthTiming.smoothingMilliseconds=s->tremolo.levelTiming.smoothingMilliseconds=f(0x3fd55554u);
    amps::setAmpParameterTarget(s->tremoloParameters[3],.75f);
    amps::setAmpParameterTarget(s->tremoloParameters[11],.5f);
    const auto voice=s->tremolo.voice;const auto legacy=*s;
    Block audio;audio.fill(.125f);
    require(mod::processModMonoMacClockedBlock32(audio.data(),*s,*c,nullptr,projected),"Mac private3/11 delivery rejected");
    require(s->currentModel==1&&s->tremolo.intensity==.75f&&projected==1.5f
        &&s->tremolo.depth.target==.75f&&s->tremolo.level.target==1.5f
        &&w(s->tremolo.depth.remainingSamples)==0x42c00000u&&w(s->tremolo.level.remainingSamples)==0x42c00000u
        &&s->tremolo.depth.current==.25f&&s->tremolo.level.current==1.f&&same(s->tremolo.voice,voice),
        "private3/11 callbacks were skipped, swapped or consumed by dormant Tremolo");
    *s=legacy;audio.fill(.125f);mod::processModMonoBlock32(audio.data(),*s);
    require(w(s->tremolo.depth.remainingSamples)==0x42800000u&&s->tremolo.level.target==1.f,
        "Mac private11/arithmetic leaked into the PE route");
}
NativeSignalParameters params(float mode){
    NativeSignalParameters p;p.modulationProfile=NativeModulationProfile::macArm64;
    p.ampEnabled=false;p.cabinetEnabled=false;p.gateEnabled=false;p.postEffectsEnabled=false;
    p.equalizer.bypassed=true;p.modulation={0.f,.5f,mode,0.f,0.f};p.sourceInitialModulation=false;
    p.metronome.active=false;p.metronomeTransportPlaying=false;return p;
}
bool silent(const Block& b){return std::all_of(b.begin(),b.end(),[](float x){return x==0.f;});}
bool finite(const Block& b){return std::all_of(b.begin(),b.end(),[](float x){return std::isfinite(x);});}
void nativeAndRealtime(){
    auto path=std::make_unique<NativeSignalPath>();
    for(unsigned which=0;which<2;++which){
        auto p=params(1.f);path->prepare(48000.f,p);
        require(NativeModulationContextTestAccess::levelValue(*path,0)==1.f
            &&NativeModulationContextTestAccess::levelValue(*path,1)==1.f,"Native cold level projections did not reset1");
        auto& right=NativeModulationContextTestAccess::state(*path,1).tremolo;
        if(which)right.levelTiming.smoothingMilliseconds=std::numeric_limits<float>::quiet_NaN();
        else right.depthTiming.smoothingMilliseconds=std::numeric_limits<float>::quiet_NaN();
        const auto rejected=which?right.level:right.depth;
        if(which)for(unsigned ch=0;ch<2;++ch)amps::setAmpParameterTarget(
            NativeModulationContextTestAccess::state(*path,ch).tremoloParameters[11],.5f);
        else{p.modulation.intensity=.75f;path->setParameters(p);}
        Block l;l.fill(.125f);auto r=l;
        require(!path->processStereoBlock32(l.data(),r.data())&&silent(l)&&silent(r)
            &&!NativeModulationContextTestAccess::valid(*path),"inner callback rejection did not silence stereo/latch");
        require(same(which?right.level:right.depth,rejected)
            &&(which?NativeModulationContextTestAccess::levelValue(*path,1)==1.5f:right.intensity==.75f),
            "right callback lost rejected-gain preservation/value prefix");
        if(which)right.levelTiming.smoothingMilliseconds=10.f;else right.depthTiming.smoothingMilliseconds=10.f;
        l.fill(.125f);r=l;
        require(!path->processStereoBlock32(l.data(),r.data())&&silent(l)&&silent(r),"repair bypassed inner callback latch");
        path->prepare(48000.f,p);l.fill(.125f);r=l;
        require(path->processStereoBlock32(l.data(),r.data())
            &&NativeModulationContextTestAccess::levelValue(*path,0)==1.f
            &&NativeModulationContextTestAccess::levelValue(*path,1)==1.f,"fresh prepare did not recover/reset inner callback failure");
    }
    auto p=params(0.f);p.modulation.intensity=f(0x3f4ccccdu);path->prepare(48000.f,p);
    for(unsigned ch=0;ch<2;++ch)NativeModulationContextTestAccess::state(*path,ch).tremolo=coreFixture();
    bool ok=true;Block l;l.fill(.125f);auto r=l;
    for(unsigned i=0;i<8;++i){l.fill(.125f);r=l;ok=path->processStereoBlock32(l.data(),r.data())&&ok;}
    require(ok,"scalar/VCA warmup rejected");
    const auto a=allocations,d=deallocations;const auto caller=fpcr();tracking=true;
    for(unsigned i=0;i<32;++i){
        l.fill(.125f);r=l;ok=path->processStereoBlock32(l.data(),r.data())&&ok;
        ok=finite(l)&&finite(r)&&fpcr()==caller&&ok;path->setParameters(p);
    }
    tracking=false;require(ok&&allocations==a&&deallocations==d,"warm scalar/VCA route allocated, rejected or changed FPCR");
}
void normalSubset(){
    // Exact dyadic inputs; all USED arithmetic operands/results are zero or
    // normal. These analytical anchors do not reuse the general FZ0 fixtures.
    const auto r=tm::evaluateMacTremoloVca(.5f,.5f,.75f,.5f,.25f,1.5f);
    require(r.wave==.5f&&r.extra==1.25f&&r.mix==.75f&&r.output==.46875f,"normal analytical VCA frame differs");
    GainState gain{0.f,1.f,32.f};require(mod::advanceModScalarGain(gain)==.03125f&&gain.remainingSamples==31.f,"normal scalar anchor differs");
    auto s=coreFixture();s.depth={.5f,.5f,0.f};s.level={1.5f,1.5f,0.f};
    s.voice.level=s.voice.levelTarget=.5f;s.voice.baseline=.25f;s.voice.output=.5f;s.voice.slew.current=.5f;
    Block b;b.fill(.5f);const auto caller=fpcr();
    require(mod::processModTremoloCoreMacWaveBlock32(b.data(),s),"normal analytical core rejected");
    for(float x:b)require(w(x)==0x3edc0000u,"normal analytical32 PCM is not55/128");
    require(fpcr()==caller,"normal subset changed FPCR");
}
}
void*operator new(std::size_t n){return allocate(n);}void*operator new[](std::size_t n){return allocate(n);}
void operator delete(void* p)noexcept{release(p);}void operator delete[](void* p)noexcept{release(p);}
void operator delete(void* p,std::size_t)noexcept{release(p);}void operator delete[](void* p,std::size_t)noexcept{release(p);}
void*operator new(std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}void*operator new[](std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}
void operator delete(void* p,std::align_val_t)noexcept{release(p);}void operator delete[](void* p,std::align_val_t)noexcept{release(p);}
void operator delete(void* p,std::size_t,std::align_val_t)noexcept{release(p);}void operator delete[](void* p,std::size_t,std::align_val_t)noexcept{release(p);}
int main(){try{
#if defined(__APPLE__) && defined(__aarch64__)
    {CallerFpcr mode(0);frozenMath();controls();privateDelivery();nativeAndRealtime();normalSubset();require(fpcr()==0,"FPCR0 changed");}
    {CallerFpcr mode(1ull<<24);normalSubset();require(fpcr()==(1ull<<24),"FZ1 changed");}
    std::printf("{\"passed\":true,\"checks\":%u,\"vca_vectors\":%zu,\"scalar_vectors\":%zu,\"core_vectors\":%zu,\"rt_blocks\":32,\"cxx_new\":%zu,\"cxx_delete\":%zu,\"fz1_analytic_only\":true,\"native_admission\":false}\n",checks,std::size(kVcaVectors),std::size(kScalarVectors),std::size(kCoreVectors),allocations,deallocations);
#else
    std::printf("{\"passed\":true,\"skipped\":\"Darwin ARM64 system-math/FPCR profile required\",\"native_admission\":false}\n");
#endif
    return 0;
}catch(const std::exception& e){tracking=false;std::fprintf(stderr,"MacModTremolo OWN FAIL: %s\n",e.what());return 1;}}
