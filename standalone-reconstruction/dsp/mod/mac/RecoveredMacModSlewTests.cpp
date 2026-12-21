#include "RecoveredMacModSlew.hpp"
#include "../RecoveredModTremolo.hpp"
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
namespace mc=mod::mac;using Slew=mod::ModSlewState;using Block=std::array<float,32>;
static_assert(sizeof(Slew)==64&&sizeof(mod::ModMonoState)==19180&&sizeof(mod::ModChorusState)==16960&&sizeof(mod::ModTriangleState)==40);
unsigned checks=0,legacyDifferences=0,voiceDifferences=0;bool tracking=false;std::size_t allocations=0,deallocations=0;
void require(bool v,const char* message){++checks;if(!v)throw std::runtime_error(message);}
float f(std::uint32_t v){float x;std::memcpy(&x,&v,4);return x;}
std::uint32_t w(float v){std::uint32_t x;std::memcpy(&x,&v,4);return x;}
template<class T>T copy(const T& v){T out;std::memcpy(&out,&v,sizeof(T));return out;}
template<class T>bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof(T))==0;}
void* allocate(std::size_t n,std::size_t alignment=0){
    if(tracking)++allocations;void* p=nullptr;
    if(alignment){if(posix_memalign(&p,alignment,n?n:1))p=nullptr;}else p=std::malloc(n?n:1);
    if(!p)throw std::bad_alloc();return p;
}
void release(void* p)noexcept{if(tracking&&p)++deallocations;std::free(p);}
std::uint64_t fpcr(){std::uint64_t v;asm volatile("mrs %0,fpcr":"=r"(v));return v;}
void setFpcr(std::uint64_t v){asm volatile("msr fpcr,%0"::"r"(v):"memory");}
struct CallerFpcr {std::uint64_t old;explicit CallerFpcr(std::uint64_t v):old(fpcr()){setFpcr(v);}~CallerFpcr(){setFpcr(old);}};
struct SlewVector {
    std::uint32_t mode,target,intermediate,current,attack,release,up,down,minimum,expectedIntermediate,expectedCurrent;
};
#include "SlewVectors.inc"
void assign(Slew& s,const SlewVector& v){
    s.mode=v.mode;s.target=f(v.target);s.intermediate=f(v.intermediate);s.current=f(v.current);
    s.attackStep=f(v.attack);s.releaseStep=f(v.release);s.upCurve=f(v.up);s.downCurve=f(v.down);s.minimumStep=f(v.minimum);
}
void frozenMath(){
    require(std::size(kSlewVectors)==512&&std::size(kSlewTraceVectors)==160,"frozen slew corpus census");
    for(const auto& v:kSlewVectors){
        Slew s;std::memset(&s,0xa5,sizeof(s));assign(s,v);auto expected=copy(s),legacy=copy(s);
        expected.intermediate=f(v.expectedIntermediate);expected.current=f(v.expectedCurrent);
        require(mc::advanceMacModSlew(s),"independent finite/copy/noop vector rejected");
        require(same(s,expected),"independent slew words or preserved fields differ");
        if(v.mode>=1&&v.mode<=4){
            mod::advanceModSlew(legacy);
            if(w(legacy.intermediate)!=v.expectedIntermediate||w(legacy.current)!=v.expectedCurrent)++legacyDifferences;
        }
        require(fpcr()==0,"slew changed caller FPCR");
    }
    require(legacyDifferences>=8,"slew corpus lacks meaningful PE/Mac order discriminators");
    Slew s;
    for(unsigned i=0;i<std::size(kSlewTraceVectors);++i){
        const auto& v=kSlewTraceVectors[i];
        if(i%32==0)std::memset(&s,0x5a,sizeof(s));
        else require(w(s.intermediate)==v.intermediate&&w(s.current)==v.current,"frozen slew history discontinuity");
        assign(s,v);auto expected=copy(s);expected.intermediate=f(v.expectedIntermediate);expected.current=f(v.expectedCurrent);
        require(mc::advanceMacModSlew(s)&&same(s,expected),"independent sequential slew state differs");
    }
}
void guards(){
    const float nan=f(0x7fc12345u);
    for(unsigned mode=1;mode<=4;++mode){
        for(unsigned field=0;field<3;++field){
            Slew s;s.mode=mode;s.target=.75f;s.intermediate=.25f;s.current=.125f;
            if(field==0)s.target=nan;else if(field==1)s.intermediate=nan;else s.current=nan;
            const auto before=copy(s);
            require(!mc::advanceMacModSlew(s)&&same(s,before),"used nonfinite T/I/C changed slew state");
        }
    }
    Slew s;s.mode=1;s.target=.5f;s.intermediate=.25f;s.current=.125f;s.attackStep=.125f;
    s.upCurve=nan;const auto before=copy(s);
    require(!mc::advanceMacModSlew(s)&&same(s,before),"failed rising coefficient guard committed intermediate prefix");
    s.upCurve=.5f;s.minimumStep=0.f;s.releaseStep=s.downCurve=nan;
    require(mc::advanceMacModSlew(s)&&s.intermediate==.375f&&s.current==.25f,
        "rising mode1 inspected unused falling coefficients");
    s=Slew{};s.mode=2;s.target=0.f;s.intermediate=.5f;s.current=.75f;
    s.releaseStep=s.upCurve=s.downCurve=s.minimumStep=nan;
    require(mc::advanceMacModSlew(s)&&s.intermediate==0.f&&s.current==0.f,
        "mode2 literal falling arm inspected unused coefficients");
    s=Slew{};s.mode=3;s.target=1.f;s.intermediate=0.f;s.current=0.f;
    s.attackStep=s.upCurve=s.minimumStep=nan;
    require(mc::advanceMacModSlew(s)&&s.intermediate==1.f&&s.current==1.f,
        "mode3 literal rising arm inspected unused coefficients");
    s=Slew{};s.mode=4;s.target=s.intermediate=s.current=.5f;s.upCurve=nan;
    const auto equal=copy(s);
    require(!mc::advanceMacModSlew(s)&&same(s,equal),"mode4 did not validate its unconditionally used FMA coefficient");
    s=Slew{};s.mode=4;s.target=1.f;s.intermediate=-std::numeric_limits<float>::max();s.current=0.f;
    s.attackStep=-std::numeric_limits<float>::max();s.upCurve=1.f;s.minimumStep=0.f;
    const auto overflow=copy(s);
    require(!mc::advanceMacModSlew(s)&&same(s,overflow),"finite-input final overflow committed slew state");
}
mod::ModTremoloCoreState core(){
    mod::ModTremoloCoreState c;c.depth={1.f,1.f,0.f};c.level={1.f,1.f,0.f};
    c.voice.phase=.25f;c.voice.increment=0.f;c.voice.phaseOffset=0.f;
    c.voice.level=c.voice.levelTarget=1.f;c.voice.output=.75f;
    c.voice.slew.mode=1;c.voice.slew.target=.5f;c.voice.slew.intermediate=c.voice.slew.current=.25f;
    c.voice.slew.attackStep=c.voice.slew.releaseStep=.125f;
    c.voice.slew.upCurve=c.voice.slew.downCurve=.5f;c.voice.slew.minimumStep=0.f;return c;
}
void voiceAndCore(){
    const SlewVector* trace=nullptr;
    for(unsigned i=0;i<std::size(kSlewTraceVectors);i+=32)if(kSlewTraceVectors[i].mode==1)trace=&kSlewTraceVectors[i];
    require(trace&&trace->target==w(.5f)&&trace->intermediate==w(.25f)&&trace->current==w(.25f),"required dyadic mode1 trace missing");
    auto c=core();const auto caller=fpcr();
    for(unsigned i=0;i<32;++i){
        const auto old=w(c.voice.slew.current);
        require(mod::advanceModPrimaryVoiceMacWave(c.voice)&&w(c.voice.output)==old
            &&w(c.voice.slew.target)==w(.5f)&&w(c.voice.slew.intermediate)==trace[i].expectedIntermediate
            &&w(c.voice.slew.current)==trace[i].expectedCurrent,"Mac voice wave/oldFiltered/slew order differs");
    }
    c=core();Block b;b.fill(.125f);
    require(mod::processModTremoloCoreMacWaveBlock32(b.data(),c),"frozen dyadic Core32 slew path rejected");
    require(b[0]==.09375f&&b[1]==.03125f&&b[2]==.0390625f&&b[3]==.05078125f,
        "Core32 old-voice/old-slew latency or dyadic PCM anchor differs");
    for(const auto& v:kSlewVectors)if(v.target==w(.5f)&&v.mode>=1&&v.mode<=4){
        auto routed=core();assign(routed.voice.slew,v);auto legacy=copy(routed.voice.slew);
        mod::advanceModSlew(legacy);
        if(w(legacy.intermediate)==v.expectedIntermediate&&w(legacy.current)==v.expectedCurrent)continue;
        const auto old=w(routed.voice.slew.current);
        require(mod::advanceModPrimaryVoiceMacWave(routed.voice)&&w(routed.voice.output)==old
            &&w(routed.voice.slew.intermediate)==v.expectedIntermediate&&w(routed.voice.slew.current)==v.expectedCurrent,
            "Mac voice called legacy slew or changed non-dyadic frozen words");
        ++voiceDifferences;
    }
    require(voiceDifferences>=1,"no frozen non-dyadic voice/legacy route discriminator");
    c=core();c.voice.slew.target=.125f;c.voice.slew.upCurve=f(0x7fc12345u);const auto slew=copy(c.voice.slew);
    require(!mod::advanceModPrimaryVoiceMacWave(c.voice)&&w(c.voice.slew.intermediate)==w(slew.intermediate)
        &&w(c.voice.slew.current)==w(slew.current)&&c.voice.slew.target==.5f&&c.voice.output==.75f,
        "late slew rejection lost prefix/output semantics");
    require(fpcr()==caller,"voice/Core bridge changed FPCR");
}
NativeSignalParameters params(){
    NativeSignalParameters p;p.modulationProfile=NativeModulationProfile::macArm64;p.macTremoloClock=true;
    p.ampEnabled=false;p.cabinetEnabled=false;p.gateEnabled=false;p.postEffectsEnabled=false;
    p.equalizer.bypassed=true;p.modulation={.5f,.5f,0.f,0.f,0.f};
    p.metronome.active=false;p.metronomeTransportPlaying=false;return p;
}
bool silent(const Block& b){return std::all_of(b.begin(),b.end(),[](float v){return v==0.f;});}
void nativeAndRealtime(){
    auto p=params();auto path=std::make_unique<NativeSignalPath>();path->prepare(48000.f,p);
    for(unsigned ch=0;ch<2;++ch){
        auto& v=NativeModulationContextTestAccess::state(*path,ch).tremolo.voice;v.phaseOffset=.25f;
        v.slew.mode=1;v.slew.intermediate=v.slew.current=0.f;v.slew.attackStep=v.slew.releaseStep=.25f;
        v.slew.upCurve=v.slew.downCurve=.5f;v.slew.minimumStep=0.f;
    }
    auto& rejected=NativeModulationContextTestAccess::state(*path,1).tremolo.voice.slew;
    rejected.upCurve=f(0x7fc12345u);const auto old=copy(rejected);Block l;l.fill(.125f);auto r=l;
    require(!path->processStereoBlock32(l.data(),r.data())&&silent(l)&&silent(r)
        &&!NativeModulationContextTestAccess::valid(*path)&&w(rejected.intermediate)==w(old.intermediate)
        &&w(rejected.current)==w(old.current),"right slew rejection did not silence stereo/latch or preserved I/C");
    rejected.upCurve=.5f;l.fill(.125f);r=l;
    require(!path->processStereoBlock32(l.data(),r.data())&&silent(l)&&silent(r),"coefficient repair bypassed Native slew latch");
    path->prepare(48000.f,p);l.fill(.125f);r=l;
    require(path->processStereoBlock32(l.data(),r.data()),"fresh prepare did not recover Mac slew route");
    for(unsigned ch=0;ch<2;++ch){
        auto& v=NativeModulationContextTestAccess::state(*path,ch).tremolo.voice;
        v.slew.mode=4;v.slew.attackStep=.125f;v.slew.upCurve=.5f;v.slew.minimumStep=.0001f;
    }
    bool ok=true;for(unsigned i=0;i<8;++i){l.fill(.125f);r=l;ok=path->processStereoBlock32(l.data(),r.data())&&ok;}
    const auto a=allocations,b=deallocations;const auto caller=fpcr();tracking=true;
    for(unsigned i=0;i<32;++i){
        p.modulation.rate=i%2?.25f:.75f;path->setParameters(p);l.fill(.125f);r=l;
        ok=path->processStereoBlock32(l.data(),r.data())&&fpcr()==caller&&ok;
    }
    tracking=false;require(ok&&allocations==a&&deallocations==b,"warm clocked Mac slew route allocated/rejected/changed FPCR");
}
void analyticNormal(){
    Slew s;s.mode=1;s.target=.5f;s.intermediate=s.current=.25f;
    s.attackStep=.125f;s.upCurve=.5f;s.minimumStep=0.f;const auto caller=fpcr();
    require(mc::advanceMacModSlew(s)&&s.intermediate==.375f&&s.current==.3125f,"normal analytical A-mode anchor differs");
    s.mode=4;s.target=.5f;s.intermediate=s.current=.25f;
    require(mc::advanceMacModSlew(s)&&s.intermediate==.375f&&s.current==.3125f,"normal analytical D-mode anchor differs");
    require(fpcr()==caller,"analytical FZ subset changed FPCR");
}
}
void*operator new(std::size_t n){return allocate(n);}void*operator new[](std::size_t n){return allocate(n);}
void operator delete(void* p)noexcept{release(p);}void operator delete[](void* p)noexcept{release(p);}
void operator delete(void* p,std::size_t)noexcept{release(p);}void operator delete[](void* p,std::size_t)noexcept{release(p);}
void*operator new(std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}void*operator new[](std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}
void operator delete(void* p,std::align_val_t)noexcept{release(p);}void operator delete[](void* p,std::align_val_t)noexcept{release(p);}
void operator delete(void* p,std::size_t,std::align_val_t)noexcept{release(p);}void operator delete[](void* p,std::size_t,std::align_val_t)noexcept{release(p);}
int main(){try{
    {CallerFpcr mode(0);frozenMath();guards();voiceAndCore();nativeAndRealtime();analyticNormal();require(fpcr()==0,"FPCR0 changed");}
    {CallerFpcr mode(1ull<<24);analyticNormal();require(fpcr()==(1ull<<24),"FZ1 changed");}
    std::printf("{\"passed\":true,\"checks\":%u,\"vectors\":%zu,\"trace_steps\":%zu,\"legacy_word_discriminators\":%u,\"voice_route_discriminators\":%u,\"rt_stereo_blocks\":32,\"cxx_new\":%zu,\"cxx_delete\":%zu,\"fz1_analytic_only\":true,\"native_admission\":false}\n",checks,std::size(kSlewVectors),std::size(kSlewTraceVectors),legacyDifferences,voiceDifferences,allocations,deallocations);
    return 0;
}catch(const std::exception& e){tracking=false;std::fprintf(stderr,"MacModSlew OWN FAIL: %s\n",e.what());return 1;}}
