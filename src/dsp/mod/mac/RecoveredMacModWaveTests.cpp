#include "RecoveredMacModWave.hpp"
#include "RecoveredMacModChorusLifecycle.hpp"
#include "../RecoveredModTremolo.hpp"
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
    static mod::ModMonoState& state(NativeSignalPath& p,unsigned ch){return p.modulation[ch];}
    static const mod::mac::MacModChorusRuntimeState& chorus(const NativeSignalPath& p,unsigned ch){return p.modulationMac[ch];}
    static bool valid(const NativeSignalPath& p){return p.modulationValid;}
};
}
namespace {
namespace mw=mod::mac;
using Block=std::array<float,32>;
unsigned checks=0;
bool tracking=false;
std::size_t allocations=0,deallocations=0;
void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
float fromWord(std::uint32_t w){float f;std::memcpy(&f,&w,4);return f;}
std::uint32_t word(float f){std::uint32_t w;std::memcpy(&w,&f,4);return w;}
template<class T> bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof(T))==0;}
template<class T> std::unique_ptr<T> snapshot(const T& a){auto p=std::make_unique<T>();std::memcpy(p.get(),&a,sizeof(T));return p;}
void* allocate(std::size_t n,std::size_t align=0){
    if(tracking)++allocations;
    void* p=nullptr;
    if(align){if(posix_memalign(&p,align,n?n:1))p=nullptr;}else p=std::malloc(n?n:1);
    if(!p)throw std::bad_alloc();return p;
}
void release(void* p)noexcept{if(tracking&&p)++deallocations;std::free(p);}
std::uint64_t fpcr()noexcept{
#if defined(__aarch64__)
    std::uint64_t value;asm volatile("mrs %0, fpcr":"=r"(value));return value;
#else
    return 0;
#endif
}
void setFpcr(std::uint64_t value)noexcept{
#if defined(__aarch64__)
    asm volatile("msr fpcr, %0"::"r"(value):"memory");
#else
    (void)value;
#endif
}
struct CallerFpcr {
    std::uint64_t saved;
    explicit CallerFpcr(std::uint64_t value):saved(fpcr()){setFpcr(value);}
    ~CallerFpcr(){setFpcr(saved);}
};

struct WaveVector {
    std::uint32_t source,offset,initialPhase,initialPrevious;
    std::int32_t initialWrap;
    std::uint32_t warp,split,invert,callbackReturn,expectedPhase,expectedPrevious;
    std::int32_t expectedWrap;
    std::uint32_t expectedWarped,expectedSplit,expectedAngle,expectedOutput;
};
struct TraceRange {unsigned begin,count;};
#include "shape0/WaveVectors.inc"
static_assert(std::size(kGrid)==3560&&std::size(kTraceSteps)==48&&std::size(kTraceRanges)==2);

struct Probe {
    mod::ModCosineWaveState* state=nullptr;
    float* output=nullptr;
    std::uint32_t phase=0,previous=0,angle=0,returned=0,sentinel=0;
    std::int32_t wrap=0;
    std::uint64_t callerFpcr=0;
    unsigned calls=0;
    bool ok=true,changeInvert=false;
    std::uint32_t newInvert=0;
} probe;
float suppliedSine(float angle){
    ++probe.calls;
    probe.ok=probe.ok&&probe.state&&probe.output
        &&word(probe.state->phase)==probe.phase
        &&word(probe.state->previousPhase)==probe.previous
        &&probe.state->wrap==probe.wrap&&word(angle)==probe.angle
        &&word(*probe.output)==probe.sentinel&&fpcr()==probe.callerFpcr;
    if(probe.changeInvert)probe.state->invert=probe.newInvert;
    return fromWord(probe.returned);
}
mod::ModCosineWaveState stateFor(const WaveVector& v){
    mod::ModCosineWaveState s;
    s.phase=fromWord(v.initialPhase);s.previousPhase=fromWord(v.initialPrevious);
    s.phaseOffset=fromWord(v.offset);s.warp=fromWord(v.warp);s.split=fromWord(v.split);
    s.wrap=v.initialWrap;s.invert=v.invert;return s;
}
void runVector(const WaveVector& v,mod::ModCosineWaveState& state){
    const auto before=state;
    float output=fromWord(0x3d4abcdeu);
    probe={&state,&output,v.expectedPhase,v.expectedPrevious,v.expectedAngle,v.callbackReturn,
        word(output),v.expectedWrap,fpcr(),0,true,false,0};
    require(mw::sampleMacModWaveWithSine(fromWord(v.source),state,output,suppliedSine),"frozen adapter input rejected");
    require(probe.calls==1&&probe.ok,"callback argument/history/output order differs from independent vector");
    require(word(output)==v.expectedOutput,"frozen adapter output word differs");
    require(word(state.phase)==v.expectedPhase&&word(state.previousPhase)==v.expectedPrevious
        &&state.wrap==v.expectedWrap,"frozen adapter history differs");
    require(word(state.phaseOffset)==word(before.phaseOffset)&&word(state.warp)==word(before.warp)
        &&word(state.split)==word(before.split)&&state.invert==before.invert,"adapter changed preserved parameters");
    require(fpcr()==probe.callerFpcr,"adapter changed caller FPCR");
}
void frozenFpcrZero(){
    // The entire frozen integer oracle requires RN/gradual underflow.
    require(fpcr()==0,"full frozen corpus requires FPCR0");
    for(const auto& v:kGrid){auto s=stateFor(v);runVector(v,s);}
    for(const auto& range:kTraceRanges){
        auto s=stateFor(kTraceSteps[range.begin]);
        for(unsigned j=0;j<range.count;++j){
            const auto& v=kTraceSteps[range.begin+j];
            require(word(s.phase)==v.initialPhase&&word(s.previousPhase)==v.initialPrevious
                &&s.wrap==v.initialWrap,"trace did not retain previous adapter history");
            s.phaseOffset=fromWord(v.offset);s.warp=fromWord(v.warp);
            s.split=fromWord(v.split);s.invert=v.invert;
            runVector(v,s);
        }
    }
}
mod::ModCosineWaveState normalWave(){
    mod::ModCosineWaveState s;s.phase=.875f;s.previousPhase=1.f;s.phaseOffset=0.f;
    s.warp=0.f;s.split=.5f;s.wrap=-23;s.invert=0;return s;
}
void analyticalAdapter(){
    // All USED operands/intermediates are exactly zero or normal here.
    // No FZ0 subnormal fixture is reused as an FZ1 oracle.
    for(float sine:{-1.f,-.5f,0.f,.5f,1.f})for(std::uint32_t invert:{0u,255u}){
        auto s=normalWave();s.invert=invert;float out=.125f;
        probe={&s,&out,0x3e800000u,0x3e800000u,0u,word(sine),word(out),1,fpcr(),0,true,false,0};
        require(mw::sampleMacModWaveWithSine(.25f,s,out,suppliedSine)&&probe.ok&&probe.calls==1,
            "normal analytical callback case rejected or reordered");
        const float expected=invert?.5f-.5f*sine:.5f+.5f*sine;
        require(word(out)==word(expected)&&fpcr()==probe.callerFpcr,"analytical normal affine output or FPCR differs");
    }
    auto s=normalWave();float out=.125f;const auto caller=fpcr();
    require(mw::sampleMacModWave(.25f,s,out)&&word(out)==0x3f000000u&&fpcr()==caller,
        "local system sine at exact angle0 did not compose to.5");
}
void feedbackAndRejections(){
    for(std::uint32_t fresh:{0u,255u}){
        auto s=normalWave();s.invert=fresh?0u:255u;float out=.125f;
        probe={&s,&out,0x3e000000u,0x3e000000u,0xbf490fdbu,0x3f000000u,word(out),1,fpcr(),0,true,true,fresh};
        require(mw::sampleMacModWaveWithSine(.125f,s,out,suppliedSine)&&probe.ok&&probe.calls==1,
            "fresh-invert callback/history case failed");
        require(word(out)==(fresh?0x3e800000u:0x3f400000u)&&s.invert==fresh,"adapter cached invert before callback");
    }
    // Initial failure does not call the provider or commit any prefix.
    for(unsigned bad=0;bad<15;++bad){
        auto s=normalWave();float source=.125f,out=.125f;
        switch(bad){
            case 0:source=std::numeric_limits<float>::quiet_NaN();break;
            case 1:source=fromWord(0x40000001u);break;
            case 2:source=fromWord(0xc0000001u);break;
            case 3:s.phaseOffset=std::numeric_limits<float>::infinity();break;
            case 4:s.phaseOffset=3.f;break;
            case 5:s.previousPhase=-.25f;break;
            case 6:s.previousPhase=fromWord(0x3f800001u);break;
            case 7:s.warp=-1.f;break;
            case 8:s.warp=1.f;break;
            case 9:s.warp=std::numeric_limits<float>::quiet_NaN();break;
            case 10:s.split=0.f;break;
            case 11:s.split=1.f;break;
            case 12:s.split=std::numeric_limits<float>::quiet_NaN();break;
            case 13:s.invert=256u;break;
            case 14:break;
        }
        const auto before=s;const auto output=out;probe.calls=0;
        require(!mw::sampleMacModWaveWithSine(source,s,out,bad==14?nullptr:suppliedSine)
            &&same(s,before)&&word(out)==word(output)&&probe.calls==0,"initial adapter rejection changed state/output or called provider");
    }
    for(std::uint32_t result:{0x7fc12345u,0x7f800000u,0x3f800001u,0xbf800001u}){
        auto s=normalWave();float out=.125f;
        probe={&s,&out,0x3e000000u,0x3e000000u,0xbf490fdbu,result,word(out),1,fpcr(),0,true,false,0};
        require(!mw::sampleMacModWaveWithSine(.125f,s,out,suppliedSine)&&probe.ok&&probe.calls==1,
            "bad provider result did not reject after the history prefix");
        require(word(out)==0x3e000000u&&word(s.phase)==0x3e000000u
            &&word(s.previousPhase)==0x3e000000u&&s.wrap==1,"late rejection incorrectly committed output or rolled history back");
    }
    auto s=normalWave();float out=.125f;
    probe={&s,&out,0x3e000000u,0x3e000000u,0xbf490fdbu,0u,word(out),1,fpcr(),0,true,true,256u};
    require(!mw::sampleMacModWaveWithSine(.125f,s,out,suppliedSine)&&probe.ok&&s.invert==256u
        &&word(out)==0x3e000000u&&s.wrap==1,"fresh invalid invert did not retain callback/history prefix and output");
    s=normalWave();s.phase=fromWord(0x7fc00123u);out=.125f;
    require(mw::sampleMacModWave(.25f,s,out)&&s.phase==.25f,"unused old phase imposed a new finite admission");
}
mod::ModTremoloCoreState analyticCore(){
    mod::ModTremoloCoreState s;
    s.depth={1.f,1.f,0.f};s.level={1.f,1.f,0.f};s.nativeRate=0.f;s.intensity=1.f;s.frequency=0.f;
    auto& v=s.voice;v.phase=.25f;v.increment=0.f;v.phaseOffset=0.f;v.output=.75f;
    v.level=v.levelTarget=1.f;v.baseline=0.f;v.wave=normalWave();v.wave.previousPhase=.25f;
    v.wave.wrap=17;v.slew.mode=0;v.slew.current=.25f;v.slew.intermediate=.125f;v.slew.target=.875f;
    return s;
}
void latencyAndOuter(){
    const auto caller=fpcr();
    auto core=analyticCore();auto voice=core.voice;
    require(mod::advanceModPrimaryVoiceMacWave(voice)&&word(voice.output)==0x3e800000u
        &&word(voice.slew.current)==0x3f000000u,"first voice advance lost oldFiltered latency");
    require(mod::advanceModPrimaryVoiceMacWave(voice)&&word(voice.output)==0x3f000000u,
        "second voice advance did not expose the previous.5 slew value");
    Block audio;audio.fill(1.f);
    require(mod::processModTremoloCoreMacWaveBlock32(audio.data(),core),"analytical MacWave core rejected");
    for(unsigned i=0;i<32;++i)require(word(audio[i])==(i==0?0x3f400000u:i==1?0x3e800000u:0x3f000000u),
        "core PCM is not the analytical.75,.25,.5 latency sequence");
    require(core.voice.output==.5f&&core.voice.slew.current==.5f&&core.voice.phase==.25f
        &&core.voice.shiftedPhase==.25f&&fpcr()==caller,"analytical core state or caller FPCR changed");
    auto outer=std::make_unique<mod::ModMonoState>();
    auto c=std::make_unique<mw::MacModChorusRuntimeState>();
    const mod::ModMonoControls controls{0.f,1.f,0.f,0.f,0.f};
    require(mod::prepareModMonoMac(48000.f,controls,*outer)
        &&mw::prepareMacModChorusSourceSelected(48000.f,0.f,1.f,0.f,0u,*c),"outer wave composition preparation rejected");
    outer->tremolo=analyticCore();
    outer->modelAlignment.samples.fill(1.f);outer->bypassAlignment.samples.fill(1.f);
    const auto dormant=snapshot(*c);auto expected=outer->tremolo;
    Block direct;direct.fill(1.f);audio=direct;
    require(mod::processModTremoloCoreMacWaveBlock32(direct.data(),expected)
        &&mod::processModMonoMacClockedBlock32(audio.data(),*outer,*c,nullptr),"actual currentModel0 MacWave wrapper rejected");
    require(same(audio,direct)&&same(outer->tremolo,expected)&&same(*c,*dormant)
        &&fpcr()==caller,"outer route changed component PCM/state, advanced C, or changed FPCR");
}
NativeSignalParameters nativeParameters(NativeModulationProfile profile){
    NativeSignalParameters p;p.amplifierProfile=NativeAmpProfile::windowsPe;
    p.modulationProfile=profile;p.sourceInitialModulation=false;
    p.ampEnabled=false;p.cabinetEnabled=false;p.gateEnabled=false;p.postEffectsEnabled=false;
    p.equalizer.bypassed=true;p.modulation={0.f,1.f,0.f,0.f,0.f};
    p.metronome.active=false;p.metronomeTransportPlaying=false;return p;
}
void seedNative(NativeSignalPath& p){
    for(unsigned ch=0;ch<2;++ch){
        auto& s=NativeModulationContextTestAccess::state(p,ch);s.tremolo=analyticCore();
        if(ch){s.tremolo.voice.phase=.75f;s.tremolo.voice.phaseOffset=-.5f;
            s.tremolo.voice.output=.125f;s.tremolo.voice.slew.current=.875f;}
    }
}
bool finite(const Block& b){return std::all_of(b.begin(),b.end(),[](float x){return std::isfinite(x);});}
bool silent(const Block& b){return std::all_of(b.begin(),b.end(),[](float x){return x==0.f;});}
void nativeRoutesAndLatch(){
    auto path=std::make_unique<NativeSignalPath>();const auto caller=fpcr();
    for(auto profile:{NativeModulationProfile::windowsPe,NativeModulationProfile::macArm64}){
        auto p=nativeParameters(profile);path->prepare(48000.f,p);seedNative(*path);
        auto l=Block{},r=l;l.fill(1.f);r=l;
        mod::ModSourceClock frame;frame.resync=1;frame.seconds=.375;const auto before=frame;
        require(path->processStereoBlock32(l.data(),r.data(),frame)&&finite(l)&&finite(r),
            "Native selected Tremolo route rejected normal stereo fixture");
        for(unsigned ch=0;ch<2;++ch){
            const auto& s=NativeModulationContextTestAccess::state(*path,ch).tremolo;
            require(s.voice.phase==(ch?.75f:.25f)&&s.voice.output==.5f&&s.voice.slew.current==.5f,
                "Native did not advance separate voice owners on both channels");
        }
        require(same(frame,before)&&fpcr()==caller,"Native mutated borrowed context or FPCR");
        // A zero split is a checked Mac-only failure, not a new legacy clamp.
        path->prepare(48000.f,p);seedNative(*path);
        NativeModulationContextTestAccess::state(*path,1).tremolo.voice.wave.split=0.f;
        l.fill(1.f);r=l;const bool accepted=path->processStereoBlock32(l.data(),r.data());
        if(profile==NativeModulationProfile::windowsPe)
            require(accepted&&finite(l)&&finite(r),"Mac wave admission leaked into the legacy route");
        else {
            require(!accepted&&silent(l)&&silent(r)&&!NativeModulationContextTestAccess::valid(*path),
                "right MacWave rejection did not silence stereo and latch");
            NativeModulationContextTestAccess::state(*path,1).tremolo.voice.wave.split=.5f;
            l.fill(1.f);r=l;
            require(!path->processStereoBlock32(l.data(),r.data())&&silent(l)&&silent(r),
                "repairing a wave field bypassed the Native epoch latch");
            path->prepare(48000.f,p);seedNative(*path);l.fill(1.f);r=l;
            require(path->processStereoBlock32(l.data(),r.data()),"fresh prepare did not recover MacWave route");
        }
    }
}
void nonzeroWaveRouting(){
    // Frozen integer-oracle ANGLES, then the declared local sinf provider.
    // This checks routing; it makes no accuracy/native-provider claim for sinf.
    unsigned selected=0,differentFromPe=0;bool checkedOuter=false;
    for(const auto& row:kGrid){
        const float phase=fromWord(row.source);
        const float warp=fromWord(row.warp),split=fromWord(row.split);
        if(!(phase>.01f&&phase<.99f&&warp>=-.75f&&warp<=.75f&&split>=.125f&&split<=.875f))continue;
        mod::ModPrimaryVoiceState initial;
        initial.phase=phase;initial.increment=0.f;initial.phaseOffset=0.f;
        initial.output=.75f;initial.wave=stateFor(row);
        initial.slew.mode=0;initial.slew.current=.125f;
        const float sine=::sinf(fromWord(row.expectedAngle));
        float expectedWave=::fmaf(sine,.5f,.5f);
        if(row.invert)expectedWave=1.f-expectedWave;
        auto actual=initial,legacy=initial;
        require(mod::advanceModPrimaryVoiceMacWave(actual),"nonzero Mac voice rejected frozen wave configuration");
        mod::advanceModPrimaryVoice(legacy);
        require(word(actual.slew.current)==word(expectedWave)&&actual.output==.125f,
            "Mac voice did not use the frozen angle with the declared local sine");
        require(word(actual.wave.phase)==row.expectedPhase&&word(actual.wave.previousPhase)==row.expectedPrevious
            &&actual.wave.wrap==row.expectedWrap,"nonzero voice lost frozen wave history");
        ++selected;
        if(word(legacy.slew.current)!=word(expectedWave)){
            ++differentFromPe;
            if(!checkedOuter){
                auto outer=std::make_unique<mod::ModMonoState>();
                auto c=std::make_unique<mw::MacModChorusRuntimeState>();
                require(mod::prepareModMonoMac(48000.f,{0.f,1.f,0.f,0.f,0.f},*outer)
                    &&mw::prepareMacModChorusSourceSelected(48000.f,0.f,1.f,0.f,0u,*c),
                    "nonzero outer fixture could not prepare");
                outer->tremolo=analyticCore();outer->tremolo.voice=initial;
                outer->modelAlignment.samples.fill(1.f);outer->bypassAlignment.samples.fill(1.f);
                const auto dormant=snapshot(*c);Block audio;audio.fill(1.f);
                require(mod::processModMonoMacClockedBlock32(audio.data(),*outer,*c,nullptr),
                    "nonzero actual Mac outer route rejected");
                for(unsigned i=0;i<32;++i)
                    require(word(audio[i])==word(i==0?.75f:i==1?.125f:expectedWave),
                        "actual outer Mac PCM still uses the PE wave or lost sample ordering");
                require(same(*c,*dormant)&&word(outer->tremolo.voice.slew.current)==word(expectedWave),
                    "nonzero outer wave changed dormant C or its final wave endpoint");
                checkedOuter=true;
            }
        }
    }
    require(selected==1300&&differentFromPe>0&&checkedOuter,
        "nonzero routing witnesses failed to distinguish the Mac and PE wave paths");
}
void realtime(bool native){
    const auto caller=fpcr();bool ok=true;
    auto core=analyticCore();Block l;l.fill(1.f);auto r=l;
    auto path=std::make_unique<NativeSignalPath>();
    const auto p=nativeParameters(NativeModulationProfile::macArm64);
    if(native){path->prepare(48000.f,p);seedNative(*path);}
    for(unsigned i=0;i<8;++i){l.fill(1.f);r=l;
        ok=(native?path->processStereoBlock32(l.data(),r.data()):mod::processModTremoloCoreMacWaveBlock32(l.data(),core))&&ok;}
    require(ok,"wave RT warmup rejected");
    const auto a=allocations,d=deallocations;tracking=true;
    for(unsigned i=0;i<32;++i){
        l.fill(1.f);r=l;
        ok=(native?path->processStereoBlock32(l.data(),r.data()):mod::processModTremoloCoreMacWaveBlock32(l.data(),core))&&ok;
        ok=ok&&finite(l)&&finite(r)&&fpcr()==caller;
        if(native)path->setParameters(p);
    }
    tracking=false;
    require(ok&&allocations==a&&deallocations==d,"warmed wave route allocated C++ objects, rejected or changed FPCR");
}
}
void*operator new(std::size_t n){return allocate(n);}void*operator new[](std::size_t n){return allocate(n);}
void operator delete(void* p)noexcept{release(p);}void operator delete[](void* p)noexcept{release(p);}
void operator delete(void* p,std::size_t)noexcept{release(p);}void operator delete[](void* p,std::size_t)noexcept{release(p);}
void*operator new(std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}
void*operator new[](std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}
void operator delete(void* p,std::align_val_t)noexcept{release(p);}void operator delete[](void* p,std::align_val_t)noexcept{release(p);}
void operator delete(void* p,std::size_t,std::align_val_t)noexcept{release(p);}void operator delete[](void* p,std::size_t,std::align_val_t)noexcept{release(p);}
int main(){try{
#if defined(__APPLE__) && defined(__aarch64__)
    {CallerFpcr mode(0);frozenFpcrZero();feedbackAndRejections();analyticalAdapter();latencyAndOuter();nativeRoutesAndLatch();nonzeroWaveRouting();realtime(true);require(fpcr()==0,"FPCR0 not preserved");}
    // Only the explicitly normal/zero analytical subset is compared here.
    // The complete frozen FZ0 oracle is deliberately NOT reused under FZ1.
    {CallerFpcr mode(1ull<<24);analyticalAdapter();latencyAndOuter();realtime(false);require(fpcr()==(1ull<<24),"FZ1 caller FPCR not preserved");}
    std::printf("{\"passed\":true,\"checks\":%u,\"frozen_grid_fpcr0\":3560,\"trace_steps_fpcr0\":48,\"fz1_normal_analytic_only\":true,\"native_rt_blocks\":32,\"fz1_core_rt_blocks\":32,\"cxx_new\":%zu,\"cxx_delete\":%zu,\"native_admission\":false}\n",checks,allocations,deallocations);
#else
    std::printf("{\"passed\":true,\"skipped\":\"Darwin ARM64 FPCR/system-math integration required\",\"native_admission\":false}\n");
#endif
    return 0;
}catch(const std::exception& e){tracking=false;std::fprintf(stderr,"MacModWave OWN FAIL: %s\n",e.what());return 1;}}
