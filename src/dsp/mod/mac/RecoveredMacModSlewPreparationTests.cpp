#include "RecoveredMacModSlewPreparation.hpp"
#include "RecoveredMacModSlew.hpp"
#include "../RecoveredModTremolo.hpp"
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
    static bool valid(const NativeSignalPath& p){return p.modulationValid;}
};
}
namespace {
namespace mc=mod::mac;using Slew=mod::ModSlewState;using Block=std::array<float,32>;
static_assert(sizeof(Slew)==64&&sizeof(mod::ModMonoState)==19180&&sizeof(mod::ModChorusState)==16960&&sizeof(mod::ModTriangleState)==40);
unsigned checks=0,divisionDifferences=0,exponentDifferences=0;bool tracking=false;std::size_t allocations=0,deallocations=0;
void require(bool v,const char* m){++checks;if(!v)throw std::runtime_error(m);}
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
struct SlewPrepareVector {
    std::uint32_t sampleRate,attack,release,upTime,downTime,timeScale,useTimeScale,powerUp,powerDown;
    std::uint32_t expectedAttackStep,expectedReleaseStep,expectedUpBase,expectedDownBase,expectedExponent;
    std::uint32_t expectedUpCurve,expectedDownCurve,expectedMinimum;
};
#include "SlewPrepareVectors.inc"
struct PowerProbe {
    const SlewPrepareVector* vector=nullptr;const Slew* packet=nullptr;Slew before;
    unsigned calls=0;bool okay=true;int invalid=-1;bool infiniteExponent=false;
};
float power(float base,float exponent,void* context)noexcept{
    auto& p=*static_cast<PowerProbe*>(context);const unsigned i=p.calls++;
    p.okay=p.okay&&i<2&&(!p.packet||same(*p.packet,p.before));
    p.infiniteExponent=p.infiniteExponent||w(exponent)==0x7f800000u;
    if(p.vector){
        p.okay=p.okay&&w(base)==(i==0?p.vector->expectedUpBase:p.vector->expectedDownBase)
            &&w(exponent)==p.vector->expectedExponent;
        if(static_cast<int>(i)==p.invalid)return f(0x7fc12345u);
        return f(i==0?p.vector->powerUp:p.vector->powerDown);
    }
    return static_cast<int>(i)==p.invalid?f(0x7fc12345u):0.f;
}
void assign(Slew& s,const SlewPrepareVector& v){
    s.attack=f(v.attack);s.release=f(v.release);s.upTime=f(v.upTime);s.downTime=f(v.downTime);
    s.timeScale=f(v.timeScale);s.useTimeScale=v.useTimeScale;
}
Slew expected(const Slew& s,const SlewPrepareVector& v){
    auto out=copy(s);out.sampleRate=f(v.sampleRate);out.attackStep=f(v.expectedAttackStep);
    out.releaseStep=f(v.expectedReleaseStep);out.upCurve=f(v.expectedUpCurve);
    out.downCurve=f(v.expectedDownCurve);out.minimumStep=f(v.expectedMinimum);return out;
}
const SlewPrepareVector& initial(float fs){
    for(const auto& v:kSlewPrepareVectors)if(v.sampleRate==w(fs)&&v.attack==0&&v.release==0
        &&v.upTime==0&&v.downTime==0&&(v.useTimeScale&255u)==0&&v.powerUp==0&&v.powerDown==0)return v;
    throw std::runtime_error("required initial arithmetic vector missing");
}
void frozenMath(){
    require(std::size(kSlewPrepareVectors)==512,"preparation corpus census");
    for(const auto& v:kSlewPrepareVectors){
        Slew s;std::memset(&s,0xa5,sizeof(s));assign(s,v);
        s.sampleRate=f(0x7fc12345u);s.attackStep=s.releaseStep=s.upCurve=s.downCurve=s.minimumStep=f(0x7fc23456u);
        s.target=f(0x7fc34567u);s.intermediate=f(0x80000000u);s.current=f(0x7fc45678u);
        const auto wanted=expected(s,v);PowerProbe probe;probe.vector=&v;probe.packet=&s;probe.before=copy(s);
        require(mc::prepareMacModSlewCoefficientsWithPower(f(v.sampleRate),s,power,&probe),"finite preparation vector rejected");
        require(probe.okay&&probe.calls==2,"power arguments/order or staged packet changed");
        require(same(s,wanted),"prepared coefficient words or untouched packet bytes differ");
        require(fpcr()==0,"preparation changed caller FPCR");
        const float scale=(v.useTimeScale&255u)?f(v.timeScale):1.f;
        const float wrongAttack=(scale/f(v.sampleRate))/(f(v.attack)+f(0x37be37c6u));
        const float wrongExponent=(scale/f(v.sampleRate))*44100.f;
        if(w(wrongAttack)!=v.expectedAttackStep)++divisionDifferences;
        if(w(wrongExponent)!=v.expectedExponent)++exponentDifferences;
    }
    require(divisionDifferences>0&&exponentDifferences>0,"corpus lacks operation-order witnesses");
}
void guards(){
    const float nan=f(0x7fc12345u);
    for(float fs:{0.f,-48000.f,nan,std::numeric_limits<float>::infinity()}){
        Slew s;const auto old=copy(s);PowerProbe p;
        require(!mc::prepareMacModSlewCoefficientsWithPower(fs,s,power,&p)&&same(s,old)&&p.calls==0,"invalid Fs changed packet/called power");
    }
    for(unsigned i=0;i<5;++i){
        Slew s;s.useTimeScale=1;
        if(i==0)s.attack=nan;else if(i==1)s.release=nan;else if(i==2)s.upTime=nan;else if(i==3)s.downTime=nan;else s.timeScale=nan;
        const auto old=copy(s);PowerProbe p;
        require(!mc::prepareMacModSlewCoefficientsWithPower(48000.f,s,power,&p)&&same(s,old)&&p.calls==0,"used nonfinite config changed packet");
    }
    Slew s;s.timeScale=nan;s.useTimeScale=0xffff0000u;const auto unused=copy(s);PowerProbe okay;
    require(mc::prepareMacModSlewCoefficientsWithPower(48000.f,s,power,&okay)&&same(s,expected(unused,initial(48000.f)))
        &&okay.calls==2,"flag upper bytes enabled unused poisoned scale");
    const auto old=copy(s);
    require(!mc::prepareMacModSlewCoefficientsWithPower(48000.f,s,nullptr,nullptr)&&same(s,old),"null provider changed packet");
    for(int i=0;i<2;++i){
        s=Slew{};const auto before=copy(s);PowerProbe p;p.invalid=i;
        require(!mc::prepareMacModSlewCoefficientsWithPower(48000.f,s,power,&p)&&same(s,before),"invalid power return committed prefix");
    }
    s=Slew{};s.attack=-f(0x37be37c6u);const auto denominator=copy(s);PowerProbe bad;
    require(!mc::prepareMacModSlewCoefficientsWithPower(48000.f,s,power,&bad)&&same(s,denominator),"nonfinite final coefficient committed prefix");
    s=Slew{};s.attack=s.release=1.f;s.useTimeScale=1;s.timeScale=std::numeric_limits<float>::max();PowerProbe overflow;
    require(mc::prepareMacModSlewCoefficientsWithPower(std::numeric_limits<float>::max(),s,power,&overflow)
        &&overflow.okay&&overflow.calls==2&&overflow.infiniteExponent&&s.attackStep==0.f&&s.releaseStep==0.f
        &&s.upCurve==1.f&&s.downCurve==1.f&&std::isfinite(s.minimumStep),"transient overflow with finite coefficients rejected");
}
void actualPowerAndHistory(){
    constexpr std::array<std::uint32_t,16> directInitial{{0x472c4400,0,0x3f800000,0,0x3f800000,0,0x3f800000,0,
        0x3f800000,0x3c23d70a,0x3f800000,0,0,0,0,0}};
    Slew s;require(std::memcmp(&s,directInitial.data(),sizeof(s))==0,"OWN numeric initializer differs from direct constructor projection");
    for(float fs:{44100.f,48000.f,96000.f}){
        s=Slew{};const auto wanted=expected(s,initial(fs));const auto control=fpcr();
        require(mc::prepareMacModSlewCoefficients(fs,s)&&same(s,wanted)&&fpcr()==control,"actual powf zero-base preparation differs");
    }
    s=Slew{};s.mode=1;s.target=.5f;s.upTime=s.downTime=0x1p20f;
    const auto wantedMinimum=initial(48000.f).expectedMinimum;
    require(mc::prepareMacModSlewCoefficients(48000.f,s)&&s.upCurve==0.f&&s.downCurve==0.f
        &&s.target==.5f&&s.intermediate==0.f&&s.current==0.f,"actual powf one-base/history preparation differs");
    require(mc::advanceMacModSlew(s)&&s.intermediate==.5f&&w(s.current)==wantedMinimum,"nonzero slew mode did not consume prepared coefficients");
    const auto intermediate=w(s.intermediate),current=w(s.current),target=w(s.target);
    require(mc::prepareMacModSlewCoefficients(44100.f,s)&&w(s.intermediate)==intermediate&&w(s.current)==current
        &&w(s.target)==target&&w(s.minimumStep)==initial(44100.f).expectedMinimum,"Fs update reset history or left stale minimum");
}
void checkPrepared(const Slew& s){
    const auto wanted=expected(Slew{},initial(48000.f));
    require(same(s,wanted),"actual fresh Core/Mono/Native seam did not prepare six slew words");
    require(s.attackStep!=1.f&&s.minimumStep!=.01f,"fresh prepare retained stale aggregate coefficients");
}
NativeSignalParameters params(){
    NativeSignalParameters p;p.modulationProfile=NativeModulationProfile::macArm64;p.macTremoloClock=true;
    p.ampEnabled=false;p.cabinetEnabled=false;p.gateEnabled=false;p.postEffectsEnabled=false;
    p.equalizer.bypassed=true;p.modulation={.5f,.5f,0.f,0.f,0.f};
    p.metronome.active=false;p.metronomeTransportPlaying=false;return p;
}
bool silent(const Block& b){return std::all_of(b.begin(),b.end(),[](float v){return v==0.f;});}
void actualRoutes(){
    mod::ModTremoloCoreState core;require(mod::prepareModTremoloCoreMac(48000.f,.5f,.5f,core),"fresh Mac Core rejected");checkPrepared(core.voice.slew);
    mod::ModTremoloCoreState legacy;mod::prepareModTremoloCore(48000.f,.5f,.5f,legacy);
    require(legacy.voice.slew.attackStep==1.f&&legacy.voice.slew.minimumStep==.01f,"legacy Core preparation changed");
    auto mono=std::make_unique<mod::ModMonoState>();mod::ModMonoControls controls{.5f,.5f,0.f,0.f,0.f};
    require(mod::prepareModMonoMac(48000.f,controls,*mono),"Mac Mono prepare rejected");checkPrepared(mono->tremolo.voice.slew);
    mod::ModClockState clock;
    require(mod::prepareModMonoSourceInitialMac48k(controls,*mono,clock),"sourceInitial Mac Mono rejected");checkPrepared(mono->tremolo.voice.slew);
    auto p=params();auto path=std::make_unique<NativeSignalPath>();
    for(bool initialSelection:{false,true}){
        p.sourceInitialModulation=initialSelection;path->prepare(48000.f,p);
        for(unsigned c=0;c<2;++c)checkPrepared(NativeModulationContextTestAccess::state(*path,c).tremolo.voice.slew);
        auto& voice=NativeModulationContextTestAccess::state(*path,1).tremolo.voice;
        voice.phaseOffset=.25f;voice.slew.mode=1;voice.slew.attackStep=f(0x7fc12345u);
        Block l;l.fill(.125f);auto r=l;
        require(!path->processStereoBlock32(l.data(),r.data())&&silent(l)&&silent(r)
            &&!NativeModulationContextTestAccess::valid(*path),"right invalid prepared coefficient did not latch/silence stereo");
        path->prepare(48000.f,p);
        for(unsigned c=0;c<2;++c)checkPrepared(NativeModulationContextTestAccess::state(*path,c).tremolo.voice.slew);
        l.fill(.125f);r=l;require(path->processStereoBlock32(l.data(),r.data()),"fresh coefficient preparation did not recover Native latch");
    }
    Block l,r;bool ok=true;
    for(unsigned i=0;i<8;++i){l.fill(.125f);r=l;ok=path->processStereoBlock32(l.data(),r.data())&&ok;}
    const auto beforeA=allocations,beforeD=deallocations;const auto caller=fpcr();tracking=true;
    for(unsigned i=0;i<32;++i){
        p.modulation.rate=i%2?.25f:.75f;path->setParameters(p);l.fill(.125f);r=l;
        ok=path->processStereoBlock32(l.data(),r.data())&&fpcr()==caller&&ok;
    }
    tracking=false;require(ok&&allocations==beforeA&&deallocations==beforeD,"warm prepared Native route allocated/rejected/changed FPCR");
}
void analyticFz(){
    Slew s;const auto old=fpcr();
    require(mc::prepareMacModSlewCoefficients(48000.f,s)&&same(s,expected(Slew{},initial(48000.f))),"FZ analytical zero-base anchor differs");
    s=Slew{};s.upTime=s.downTime=0x1p20f;
    require(mc::prepareMacModSlewCoefficients(48000.f,s)&&s.upCurve==0.f&&s.downCurve==0.f,"FZ analytical one-base anchor differs");
    require(fpcr()==old,"analytical preparation changed FPCR");
}
}
void*operator new(std::size_t n){return allocate(n);}void*operator new[](std::size_t n){return allocate(n);}
void operator delete(void* p)noexcept{release(p);}void operator delete[](void* p)noexcept{release(p);}
void operator delete(void* p,std::size_t)noexcept{release(p);}void operator delete[](void* p,std::size_t)noexcept{release(p);}
void*operator new(std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}void*operator new[](std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}
void operator delete(void* p,std::align_val_t)noexcept{release(p);}void operator delete[](void* p,std::align_val_t)noexcept{release(p);}
void operator delete(void* p,std::size_t,std::align_val_t)noexcept{release(p);}void operator delete[](void* p,std::size_t,std::align_val_t)noexcept{release(p);}
int main(){try{
    {CallerFpcr mode(0);frozenMath();guards();actualPowerAndHistory();actualRoutes();analyticFz();require(fpcr()==0,"FPCR0 changed");}
    {CallerFpcr mode(1ull<<24);analyticFz();require(fpcr()==(1ull<<24),"FZ1 changed");}
    std::printf("{\"passed\":true,\"checks\":%u,\"vectors\":%zu,\"expected_words\":4096,\"mock_power_calls\":1024,\"attack_order_discriminators\":%u,\"exponent_order_discriminators\":%u,\"rt_stereo_blocks\":32,\"cxx_new\":%zu,\"cxx_delete\":%zu,\"fz1_analytic_only\":true,\"native_admission\":false}\n",checks,std::size(kSlewPrepareVectors),divisionDifferences,exponentDifferences,allocations,deallocations);
    return 0;
}catch(const std::exception& e){tracking=false;std::fprintf(stderr,"MacModSlewPreparation OWN FAIL: %s\n",e.what());return 1;}}
