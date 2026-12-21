// Written-only private binding tests. The reference composes accepted leaves
// and unchanged OWN scale. V26 gain expectations use OWN A64 Mono clones;
// the other accepted-leaf compositions are NOT independent numeric oracles.
// Inputs are fixed in WRITTEN_INPUTS.json before this source was authored.
#include "NativeAudioAdapter.hpp"
#include "MacTapeStereoGainReference.hpp"
#include "timefx/tape/mac/RecoveredMacTapeProcessing.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>
#include <type_traits>

namespace tone_alloc { std::atomic<std::uint64_t> news{0},deletes{0}; }
void* operator new(std::size_t n){tone_alloc::news.fetch_add(1);if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void* operator new(std::size_t n,std::align_val_t a){tone_alloc::news.fetch_add(1);void* p=nullptr;if(!::posix_memalign(&p,static_cast<std::size_t>(a),n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n,std::align_val_t a){return ::operator new(n,a);}
void* operator new(std::size_t n,const std::nothrow_t&)noexcept{try{return ::operator new(n);}catch(...){return nullptr;}}
void* operator new[](std::size_t n,const std::nothrow_t&)noexcept{try{return ::operator new[](n);}catch(...){return nullptr;}}
void* operator new(std::size_t n,std::align_val_t a,const std::nothrow_t&)noexcept{try{return ::operator new(n,a);}catch(...){return nullptr;}}
void* operator new[](std::size_t n,std::align_val_t a,const std::nothrow_t&)noexcept{try{return ::operator new[](n,a);}catch(...){return nullptr;}}
void operator delete(void* p)noexcept{tone_alloc::deletes.fetch_add(1);std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete(void* p,std::align_val_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::align_val_t)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t,std::align_val_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t,std::align_val_t)noexcept{::operator delete(p);}
void operator delete(void* p,const std::nothrow_t&)noexcept{::operator delete(p);}
void operator delete[](void* p,const std::nothrow_t&)noexcept{::operator delete(p);}
void operator delete(void* p,std::align_val_t a,const std::nothrow_t&)noexcept{::operator delete(p,a);}
void operator delete[](void* p,std::align_val_t a,const std::nothrow_t&)noexcept{::operator delete(p,a);}

namespace reloaded::dsp::timefx::tape {
struct MacTapeIntegrationTestAccess {
    static auto& delay(RecoveredTapeDelay& p){return p.object.dsp;}
    static auto& arena(RecoveredTapeDelay& p){return p.arena;}
    static auto& context(RecoveredTapeDelay& p){return p.processing;}
};
}
namespace reloaded::dsp {
struct NativeMacTapeIntegrationTestAccess {
    static auto& owner(NativeSignalPath& p){return *p.tapeDelay;}
    static auto& path(NativeAudioAdapter& p){return p.path;}
    static const auto& from(const NativeAudioAdapter& p,unsigned channel){return p.fromInternal[channel];}
    static auto queued(const NativeAudioAdapter& p){return p.queued;}
    static bool rejected(const NativeAudioAdapter& p){return p.graphRejected;}
    static void quantum(NativeAudioAdapter& p){for(auto& channel:p.internal)channel.fill(0.f);p.internalCount=32;p.processInternalBlock();}
};
}
namespace {
namespace d=reloaded::dsp;
namespace t=d::timefx::tape;
namespace m=t::mac;
using Block=std::array<float,32>;
using Profile=t::TapeProcessingProfile;
using Access=t::MacTapeIntegrationTestAccess;
using Native=d::NativeMacTapeIntegrationTestAccess;
unsigned checks=0;
void check(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
float value(std::uint32_t bits){float result;std::memcpy(&result,&bits,4);return result;}
std::uint32_t word(const float& x){std::uint32_t result;std::memcpy(&result,&x,4);return result;}
template<class T>auto image(const T& object){static_assert(std::is_trivially_copyable_v<T>);std::array<unsigned char,sizeof(T)> result;std::memcpy(result.data(),&object,sizeof(T));return result;}
std::uint64_t fpcr(){std::uint64_t result;asm volatile("mrs %0,fpcr":"=r"(result)::"memory");return result;}
void fpcr(std::uint64_t bits){asm volatile("msr fpcr,%0\nisb"::"r"(bits):"memory");}
struct FpScope {std::uint64_t saved=fpcr();explicit FpScope(std::uint64_t bits){fpcr(bits);}~FpScope(){fpcr(saved);}};
template<class F>bool call(F function){
    const auto n=tone_alloc::news.load();const auto del=tone_alloc::deletes.load();const auto environment=fpcr();
    const bool ok=function();
    check(n==tone_alloc::news.load()&&del==tone_alloc::deletes.load(),"controlled Tone composition changed C++ new/delete");
    check(environment==fpcr(),"Tone composition changed inherited FPCR");return ok;
}
template<class T>struct Box {
    std::array<std::uint32_t,4> before{{0x13579bdfu,0x13579bdfu,0x13579bdfu,0x13579bdfu}};
    T object{};
    std::array<std::uint32_t,4> after{{0x2468ace0u,0x2468ace0u,0x2468ace0u,0x2468ace0u}};
};
template<class T>void canaries(const Box<T>& box){for(auto x:box.before)check(x==0x13579bdfu,"prefix canary changed");for(auto x:box.after)check(x==0x2468ace0u,"suffix canary changed");}
struct Stereo {Box<Block> left,right;};
Stereo audio(unsigned block){Stereo result;for(unsigned i=0;i<32;++i){result.left.object[i]=float(int((i*7+block*3)%31)-15)*0x1p-9f;result.right.object[i]=float(int((i*11+block*5)%23)-11)*0x1p-10f;}return result;}
void canaries(const Stereo& a){canaries(a.left);canaries(a.right);}
void sameAudio(const Stereo& a,const Stereo& b){check(image(a.left.object)==image(b.left.object)&&image(a.right.object)==image(b.right.object),"Tone audio differs from qualified-leaf composition");}
void prepare(t::TapeProcessingContext& context){check(t::prepareTapeProcessing(Profile::experimentalMacPrimitives,48000.f,context),"Mac metadata prepare rejected");}
t::TapeDelaySettings settings(){t::TapeDelaySettings s;s.active=true;s.syncMode=0;s.timeMilliseconds=32.f;return s;}
d::NativeSignalParameters parameters(Profile profile=Profile::experimentalMacPrimitives){d::NativeSignalParameters p;p.tapeProcessingProfile=profile;p.gateEnabled=p.ampEnabled=p.cabinetEnabled=p.pedalsEnabled=false;p.postEffectsEnabled=true;p.tapeDelay=settings();p.reverb.active=false;return p;}

// Fixed supplied fields; no native producer/default/cold identity is claimed.
constexpr std::array<std::array<float,5>,6> coefficients{{
    {{1.25f,-.375f,.0625f,-.25f,.125f}},{{.875f,.125f,-.1875f,.0625f,-.03125f}},
    {{.75f,.25f,-.125f,.125f,-.0625f}},{{1.125f,-.3125f,.09375f,-.1875f,.03125f}},
    {{.625f,-.1875f,.15625f,-.125f,.0625f}},{{.9375f,.3125f,-.0625f,.25f,-.125f}}
}};
constexpr std::array<std::array<float,2>,6> histories{{
    {{.03125f,-.00390625f}},{{-.0234375f,.005859375f}},{{-.015625f,.0078125f}},
    {{.01953125f,-.009765625f}},{{.01171875f,.001953125f}},{{-.02734375f,.013671875f}}
}};
constexpr std::array<float,6> scales{{.75f,1.125f,.5f,.875f,1.25f,.625f}};
constexpr std::array<float,3> currents{{.625f,.75f,.875f}};
constexpr std::array<float,3> targets{{.875f,1.125f,1.25f}};
constexpr std::array<float,3> remaining{{160.f,192.f,224.f}};
void fixture(t::TapeStereoBand& band,unsigned selected){
    band={};band.parameters.fill(static_cast<std::uint8_t>(0x40+selected));band.tail.fill(static_cast<std::uint8_t>(0x60+selected));
    for(unsigned channel=0;channel<2;++channel){const unsigned position=2*selected+channel;auto& f=band.filters[channel];
        f.coefficients=coefficients[position];f.history={{histories[position][0],histories[position][1],value(0x7fc30303u+position),value(0xff800000u)}};
        f.scale=scales[position];f.sampleRate=value(0x7fc10101u+position);f.frequency=value(0xff800000u);f.q=value(0x7fc20202u+position);f.gain=value(0x7f800000u);f.type=0xface0000u+position;
    }
    band.gain={value(0x7fc40404u+selected),value(0x7f800000u),currents[selected],targets[selected],remaining[selected]};
}
void fixture(std::array<t::TapeStereoBand,3>& tone){for(unsigned selected=0;selected<3;++selected)fixture(tone[selected],selected);}
void preserved(const t::TapeStereoBand& now,const t::TapeStereoBand& before){
    check(now.parameters==before.parameters&&now.tail==before.tail,"Tone parameter/tail bytes changed");
    for(unsigned channel=0;channel<2;++channel){const auto& f=now.filters[channel];const auto& old=before.filters[channel];
        check(image(f.coefficients)==image(old.coefficients)&&word(f.scale)==word(old.scale),"Tone coefficients/scale changed");
        check(word(f.history[2])==word(old.history[2])&&word(f.history[3])==word(old.history[3]),"unused Tone history was consumed or published");
        check(word(f.sampleRate)==word(old.sampleRate)&&word(f.frequency)==word(old.frequency)&&word(f.q)==word(old.q)&&word(f.gain)==word(old.gain)&&f.type==old.type,"unused Tone metadata changed");
    }
    check(word(now.gain.sampleRate)==word(before.gain.sampleRate)&&word(now.gain.milliseconds)==word(before.gain.milliseconds),"unused shared-gain producer fields changed");
}
struct Stage {unsigned band=3,channel=2;bool sharedGain=false;};
// Binding reference: accepted Tape Biquad plus the unchanged OWN scale and
// shared stereo gain via independent OWN A64 Mono states. Other leaves retain
// their accepted composition reference; no original Stereo is executed.
bool referenceBand(Stereo& a,t::TapeStereoBand& source,unsigned selected,t::TapeProcessingContext& context,Stage& stage){
    for(unsigned channel=0;channel<2;++channel){
        stage={selected,channel,false};auto& block=channel==0?a.left.object:a.right.object;auto& f=source.filters[channel];
        const m::BiquadCoefficients p{f.coefficients[0],f.coefficients[1],f.coefficients[2],f.coefficients[3],f.coefficients[4]};
        m::BiquadHistory h{f.history[0],f.history[1]};
        if(!m::biquadBlock32({block.data(),32},{&p,&h})){t::rejectTapeProcessing(context);return false;}
        f.history[0]=h.z1;f.history[1]=h.z2;
        for(auto& sample:block)sample=f.scale*sample;
    }
    stage={selected,2,true};tape_gain_test::stereo(a.left.object.data(),a.right.object.data(),source.gain);return true;
}
bool referenceTone(Stereo& a,std::array<t::TapeStereoBand,3>& tone,t::TapeProcessingContext& context,Stage& stage,bool reversed=false){
    for(unsigned order=0;order<3;++order){const unsigned selected=reversed?order:2-order;if(!referenceBand(a,tone[selected],selected,context,stage))return false;}return true;
}
void directTwoBlocksAndPositionSelection(){
    for(unsigned selected=0;selected<3;++selected){
        Box<t::TapeStereoBand> band;fixture(band.object,selected);auto expected=band.object;const auto before=band.object;t::TapeProcessingContext context;prepare(context);
        for(unsigned block=0;block<2;++block){auto actual=audio(block);auto wanted=actual;t::TapeProcessingContext ref;prepare(ref);Stage stage;
            check(call([&]{return referenceBand(wanted,expected,selected,ref,stage);}),"Tone reference rejected supplied fields");
            check(call([&]{return t::processTapeMacStereoBandBlock32(actual.left.object.data(),actual.right.object.data(),band.object,context);}),"Tone helper rejected supplied fields");
            sameAudio(actual,wanted);check(image(band.object)==image(expected),"Tone supplied fields/state mapping differs");preserved(band.object,before);
            check(word(band.object.gain.remaining)==word(remaining[selected]-32.f*float(block+1)),"shared Tone gain did not advance once per32-frame pair");
            canaries(actual);canaries(wanted);canaries(band);
        }
        // A fixed mutation independently selects each of the six channel owners.
        for(unsigned channel=0;channel<2;++channel){t::TapeStereoBand baseline;fixture(baseline,selected);auto changed=baseline;changed.filters[channel].coefficients[0]+=.25f;
            auto expectedChanged=changed;auto a=audio(0);auto original=a;auto wanted=a;t::TapeProcessingContext c0,c1,ref;prepare(c0);prepare(c1);prepare(ref);Stage stage;
            check(call([&]{return t::processTapeMacStereoBandBlock32(original.left.object.data(),original.right.object.data(),baseline,c0);}),"baseline position fixture rejected");
            check(call([&]{return referenceBand(wanted,expectedChanged,selected,ref,stage);}),"mutated position reference rejected");
            check(call([&]{return t::processTapeMacStereoBandBlock32(a.left.object.data(),a.right.object.data(),changed,c1);}),"mutated position helper rejected");sameAudio(a,wanted);
            check(image(changed)==image(expectedChanged),"position mutation mapped to wrong history");
            const auto& x=channel==0?a.left.object:a.right.object;const auto& y=channel==0?original.left.object:original.right.object;
            const auto& other=channel==0?a.right.object:a.left.object;const auto& oldOther=channel==0?original.right.object:original.left.object;
            check(image(x)!=image(y),"fixed fixture lost selected-channel discriminator");check(image(other)==image(oldOther),"selected filter mutation reached opposite channel");canaries(a);canaries(original);canaries(wanted);
        }
    }
}

struct Poison {float* field;float saved;void restore(){std::memcpy(field,&saved,4);}};
Poison poison(t::TapeStereoBand& band,unsigned channel){float& field=band.filters[channel].coefficients[2];Poison p{&field,field};field=value(0x7fc55555u);return p;}
void directFailurePrefixes(){
    for(unsigned selected=0;selected<3;++selected)for(unsigned channel=0;channel<2;++channel)for(bool late:{false,true}){
        Box<t::TapeStereoBand> band;fixture(band.object,selected);auto actual=audio(0);
        if(late){auto& f=band.object.filters[channel];f.coefficients={{2.f,0.f,0.f,0.f,0.f}};f.history[0]=0.f;f.history[1]=0.f;(channel==0?actual.left.object:actual.right.object)[31]=value(0x7f7fffffu);}
        else (void)poison(band.object,channel);
        const auto before=band.object;const auto entry=actual;auto expected=band.object;auto wanted=actual;t::TapeProcessingContext c,ref;prepare(c);prepare(ref);Stage stage;
        check(!call([&]{return referenceBand(wanted,expected,selected,ref,stage);})&&stage.band==selected&&stage.channel==channel&&!stage.sharedGain,"reference did not reach named channel refusal");
        check(!call([&]{return t::processTapeMacStereoBandBlock32(actual.left.object.data(),actual.right.object.data(),band.object,c);}),"Tone channel refusal was swallowed");
        check(!c.valid&&c.requiresPrepare,"Tone channel refusal was not latched");sameAudio(actual,wanted);check(image(band.object)==image(expected),"channel failure publication prefix differs");
        check(image(band.object.gain)==image(before.gain),"failed pair advanced shared gain");
        if(channel==0)check(image(actual)==image(entry)&&image(band.object)==image(before),"left failure published a channel or visited right");
        else{
            check(image(actual.right.object)==image(entry.right.object)&&image(band.object.filters[1])==image(before.filters[1]),"failed right channel published audio/history");
            check(image(actual.left.object)!=image(entry.left.object),"right refusal lost completed left filter/scale witness");
            check(image(band.object.filters[0].history)!=image(before.filters[0].history),"right refusal lost left histories");
        }
        fixture(band.object,selected);const auto repaired=image(band.object);const auto frozenAudio=image(actual);
        check(!call([&]{return t::processTapeMacStereoBandBlock32(actual.left.object.data(),actual.right.object.data(),band.object,c);}),"fixture repair cleared Tone epoch");
        check(image(band.object)==repaired&&image(actual)==frozenAudio,"latched Tone helper advanced after repair");canaries(actual);canaries(wanted);canaries(band);
    }
}
void directEnvironmentAndOWNLimits(){
    for(unsigned nullChannel=0;nullChannel<2;++nullChannel){Box<t::TapeStereoBand> band;fixture(band.object,1);auto a=audio(0);const auto before=band.object;const auto beforeAudio=a;t::TapeProcessingContext c;prepare(c);
        float* left=nullChannel==0?nullptr:a.left.object.data();float* right=nullChannel==1?nullptr:a.right.object.data();
        check(!call([&]{return t::processTapeMacStereoBandBlock32(left,right,band.object,c);}),"null Tone channel accepted");check(c.requiresPrepare&&!c.valid,"null channel did not latch");
        if(nullChannel==0)check(image(band.object)==image(before)&&image(a)==image(beforeAudio),"null left reached arithmetic");
        else check(image(a.left.object)!=image(beforeAudio.left.object)&&image(a.right.object)==image(beforeAudio.right.object)&&image(band.object.gain)==image(before.gain),"null right lost exact left-only prefix");canaries(a);canaries(band);
    }
    Box<t::TapeStereoBand> band;fixture(band.object,0);auto a=audio(0);const auto before=image(band.object);const auto input=image(a);t::TapeProcessingContext c;
    check(t::prepareTapeProcessing(Profile::windowsPe,48000.f,c),"PE metadata prepare failed");
    check(!call([&]{return t::processTapeMacStereoBandBlock32(a.left.object.data(),a.right.object.data(),band.object,c);}),"Mac Tone helper fell back on PE context");
    check(c.requiresPrepare&&image(band.object)==before&&image(a)==input,"wrong profile changed numerical entry");
    check(!call([&]{return t::processTapeMacStereoBandBlock32(a.left.object.data(),a.right.object.data(),band.object,c);}),"rejected context accepted");
    prepare(c);{FpScope unsupported(std::uint64_t{1}<<22);check(!call([&]{return t::processTapeMacStereoBandBlock32(a.left.object.data(),a.right.object.data(),band.object,c);}),"unsupported inherited FP accepted");}
    check(image(band.object)==before&&image(a)==input&&c.requiresPrepare,"FP refusal changed numerical entry");
    // This intentional policy witness is NOT a numeric qualification of scale
    // or stereo gain: OWN scale NaN still flows through the unchanged region.
    fixture(band.object,0);band.object.filters[0].scale=value(0x7fc66666u);prepare(c);a=audio(0);
    check(call([&]{return t::processTapeMacStereoBandBlock32(a.left.object.data(),a.right.object.data(),band.object,c);}),"new scale/gain validation changed OWN policy");
    check(std::isnan(a.left.object[0])&&c.valid&&!c.requiresPrepare,"OWN scale-limit witness disappeared");
    check(word(band.object.gain.remaining)==word(remaining[0]-32.f),"OWN scale-limit did not retain shared gain cadence");canaries(a);canaries(band);
}

struct PrefixScratch {Block originalL,originalR,delayedL,delayedR;};
// Unchanged upstream shell, reproduced to locate the real Tone caller seam.
// Core is reused unchanged; no new core arithmetic/reference is authored here.
bool beforeTone(Stereo& a,t::TapeDelayState& s,t::TapeSaturationArena& arena,t::TapeProcessingContext& context,PrefixScratch& scratch){
    scratch.originalL=a.left.object;scratch.originalR=a.right.object;
    tape_gain_test::stereo(a.left.object.data(),a.right.object.data(),s.input);scratch.delayedL=a.left.object;scratch.delayedR=a.right.object;
    for(unsigned i=0;i<32;++i){const auto write=s.latencyIndex;const auto read=(write-static_cast<std::uint32_t>(s.latency))&127u;
        s.latencyRings[2][write]=scratch.originalL[i];s.latencyRings[3][write]=scratch.originalR[i];s.latencyRings[0][write]=scratch.delayedL[i];s.latencyRings[1][write]=scratch.delayedR[i];
        scratch.originalL[i]=s.latencyRings[2][read];scratch.originalR[i]=s.latencyRings[3][read];scratch.delayedL[i]=s.latencyRings[0][read];scratch.delayedR[i]=s.latencyRings[1][read];s.latencyIndex=(write+1u)&127u;
    }
    if(!m::downmixBlock32({a.left.object.data(),32},{a.left.object.data(),32},{a.right.object.data(),32})){t::rejectTapeProcessing(context);return false;}
    if(!t::processTapeMacCoreBandBlock32(a.left.object.data(),s.inputFilters.bands[1],context)||!t::processTapeMacCoreBandBlock32(a.left.object.data(),s.inputFilters.bands[0],context))return false;
    a.right.object=a.left.object;
    return t::processTapeCoreBlock32(a.left.object.data(),a.right.object.data(),s.core,arena,context);
}
void afterTone(Stereo& a,t::TapeDelayState& s,PrefixScratch& scratch){
    tape_gain_test::stereo(a.left.object.data(),a.right.object.data(),s.driveCompensation);
    tape_gain_test::stereo(a.left.object.data(),a.right.object.data(),s.polarity);
    tape_gain_test::stereo(scratch.originalL.data(),scratch.originalR.data(),s.bypassDry);
    tape_gain_test::stereo(scratch.delayedL.data(),scratch.delayedR.data(),s.delayedDry);
    tape_gain_test::stereo(a.left.object.data(),a.right.object.data(),s.wet);
    for(unsigned i=0;i<32;++i){a.left.object[i]=scratch.delayedL[i]+a.left.object[i];a.right.object[i]=scratch.delayedR[i]+a.right.object[i];}
    for(unsigned i=0;i<32;++i){a.left.object[i]=scratch.originalL[i]+a.left.object[i];a.right.object[i]=scratch.originalR[i]+a.right.object[i];}
}
void sameCallerObservables(const t::TapeDelayState& actual,const t::TapeDelayState& expected){
    check(image(actual.tone)==image(expected.tone),"real caller Tone fields/state differ");
    check(actual.latencyIndex==expected.latencyIndex&&image(actual.latencyRings)==image(expected.latencyRings),"real caller latency prefix differs");
    check(image(actual.input)==image(expected.input)&&image(actual.inputFilters)==image(expected.inputFilters),"real caller pre-Tone fields differ");
    check(actual.core.ring.writeIndex==expected.core.ring.writeIndex&&image(actual.core.feedback)==image(expected.core.feedback),"real caller Core prefix observables differ");
    check(image(actual.driveCompensation)==image(expected.driveCompensation)&&image(actual.polarity)==image(expected.polarity)&&image(actual.bypassDry)==image(expected.bypassDry)&&image(actual.delayedDry)==image(expected.delayedDry)&&image(actual.wet)==image(expected.wet),"real caller suffix gain fields differ");
}
void prepareOwner(t::RecoveredTapeDelay& owner){check(owner.prepare(48000.f,settings(),Profile::experimentalMacPrimitives),"OWN Tone owner prepare rejected");}
void callerFamilyAndOrder(){
    auto actualOwner=std::make_unique<t::RecoveredTapeDelay>();auto expectedOwner=std::make_unique<t::RecoveredTapeDelay>();prepareOwner(*actualOwner);prepareOwner(*expectedOwner);
    auto& s=Access::delay(*actualOwner);auto& expected=Access::delay(*expectedOwner);fixture(s.tone);fixture(expected.tone);
    for(unsigned block=0;block<2;++block){auto actual=audio(block);auto wanted=actual;PrefixScratch scratch;Stage stage;auto& ref=Access::context(*expectedOwner);
        check(call([&]{return beforeTone(wanted,expected,Access::arena(*expectedOwner),ref,scratch);}),"unchanged pre-Tone reference rejected");
        auto wrong=wanted;auto wrongTone=expected.tone;t::TapeProcessingContext wrongContext;prepare(wrongContext);Stage wrongStage;
        check(call([&]{return referenceTone(wrong,wrongTone,wrongContext,wrongStage,true);}),"fixed wrong-order composition rejected");
        check(call([&]{return referenceTone(wanted,expected.tone,ref,stage);}),"qualified Tone family reference rejected");
        check(image(wrong.left.object)!=image(wanted.left.object)||image(wrong.right.object)!=image(wanted.right.object),"fixed fixture cannot discriminate Tone band2->1->0");
        afterTone(wanted,expected,scratch);
        check(call([&]{return t::processTapeDelayBlock32(actual.left.object.data(),actual.right.object.data(),s,Access::arena(*actualOwner),Access::context(*actualOwner));}),"real checked Delay rejected supplied Tone family");
        sameAudio(actual,wanted);sameCallerObservables(s,expected);check(image(Access::arena(*actualOwner))==image(Access::arena(*expectedOwner)),"unchanged Core arena differs");
        for(unsigned selected=0;selected<3;++selected)check(word(s.tone[selected].gain.remaining)==word(remaining[selected]-32.f*float(block+1)),"real caller advanced shared Tone gain per channel or missed a band");
        canaries(actual);canaries(wanted);canaries(wrong);
    }
}
void callerFailurePrefixes(){
    for(unsigned selected=0;selected<3;++selected)for(unsigned channel=0;channel<2;++channel){
        auto owner=std::make_unique<t::RecoveredTapeDelay>();auto refOwner=std::make_unique<t::RecoveredTapeDelay>();prepareOwner(*owner);prepareOwner(*refOwner);
        auto& s=Access::delay(*owner);auto& expected=Access::delay(*refOwner);fixture(s.tone);fixture(expected.tone);
        (void)poison(s.tone[selected],channel);(void)poison(expected.tone[selected],channel);
        const auto entryTone=s.tone;const auto entryCursor=s.core.ring.writeIndex;const auto entryDrive=s.driveCompensation;const auto entryWet=s.wet;const auto entryPolarity=s.polarity;const auto entryBypass=s.bypassDry;const auto entryDelayed=s.delayedDry;
        auto actual=audio(0);auto wanted=actual;PrefixScratch scratch;Stage stage;auto& ref=Access::context(*refOwner);
        check(call([&]{return beforeTone(wanted,expected,Access::arena(*refOwner),ref,scratch);}),"failure fixture did not reach Tone");
        check(!call([&]{return referenceTone(wanted,expected.tone,ref,stage);})&&stage.band==selected&&stage.channel==channel&&!stage.sharedGain,"Tone family reference stopped at wrong prefix");
        auto& c=Access::context(*owner);
        check(!call([&]{return t::processTapeDelayBlock32(actual.left.object.data(),actual.right.object.data(),s,Access::arena(*owner),c);}),"checked Delay swallowed Tone refusal");
        sameAudio(actual,wanted);sameCallerObservables(s,expected);check(!c.valid&&c.requiresPrepare,"real Tone caller did not latch context");
        check(s.core.ring.writeIndex==entryCursor+32,"Tone refusal did not retain completed Core write prefix");
        check(image(s.driveCompensation)==image(entryDrive)&&image(s.wet)==image(entryWet)&&image(s.polarity)==image(entryPolarity)&&image(s.bypassDry)==image(entryBypass)&&image(s.delayedDry)==image(entryDelayed),"Tone refusal reached suffix gains");
        for(unsigned band=0;band<3;++band){if(band>selected)check(word(s.tone[band].gain.remaining)==word(entryTone[band].gain.remaining-32.f),"Tone refusal lost completed earlier band gain");else check(image(s.tone[band].gain)==image(entryTone[band].gain),"failed or later Tone band gain advanced");}
        const auto stopped=image(s);const auto stoppedArena=image(Access::arena(*owner));const auto stoppedAudio=image(actual);
        check(!call([&]{return t::processTapeDelayBlock32(actual.left.object.data(),actual.right.object.data(),s,Access::arena(*owner),c);}),"latched Delay reran Tone prefix");
        check(image(s)==stopped&&image(Access::arena(*owner))==stoppedArena&&image(actual)==stoppedAudio,"latched Delay advanced after Tone false");canaries(actual);canaries(wanted);
    }
}
void nativeAndAdapterEpoch(){
    const auto p=parameters();
    for(unsigned selected=0;selected<3;++selected)for(unsigned channel=0;channel<2;++channel){
        auto path=std::make_unique<d::NativeSignalPath>();path->prepare(48000.f,p);auto a=audio(0);
        check(call([&]{return path->processStereoBlock32(a.left.object.data(),a.right.object.data());}),"initial Native quantum rejected");
        auto& owner=Native::owner(*path);auto injection=poison(Access::delay(owner).tone[selected],channel);
        check(!call([&]{return path->processStereoBlock32(a.left.object.data(),a.right.object.data());}),"Native swallowed selected Tone refusal");check(path->tapeRequiresExplicitPrepare(),"Native lost Tone epoch");
        const auto stopped=image(owner.state());const auto stoppedArena=image(owner.saturationArena());const auto stoppedAudio=image(a);
        check(!call([&]{return path->processStereoBlock32(a.left.object.data(),a.right.object.data());}),"Native reran rejected Tone epoch");
        check(image(owner.state())==stopped&&image(owner.saturationArena())==stoppedArena,"rejected Native quantum advanced Tape owner");
        // Native rejection may clear host audio by its existing outer policy;
        // Tape state, rather than outer graph output, is the latch invariant.
        (void)stoppedAudio;path->setParameters(p);path->recoverFromNonFinite();
        check(path->tapeRequiresExplicitPrepare()&&image(owner.state())==stopped,"snapshot/NaN recovery cleared Tone epoch");
        injection.restore();check(path->tapeRequiresExplicitPrepare(),"test poison repair cleared Native latch");
        path->prepare(48000.f,p);check(!path->tapeRequiresExplicitPrepare()&&call([&]{return path->processStereoBlock32(a.left.object.data(),a.right.object.data());}),"declared Native prepare failed after test-owned poison repair");canaries(a);
        auto adapter=std::make_unique<d::NativeAudioAdapter>();check(adapter->prepare(48000.f,p),"Adapter prepare rejected");Native::quantum(*adapter);check(!Native::rejected(*adapter),"initial Adapter quantum rejected");
        auto& ap=Native::path(*adapter);auto& ad=Access::delay(Native::owner(ap));auto adapterInjection=poison(ad.tone[selected],channel);
        const auto from0=image(Native::from(*adapter,0));const auto from1=image(Native::from(*adapter,1));const auto queued=Native::queued(*adapter);
        call([&]{Native::quantum(*adapter);return true;});
        check(Native::rejected(*adapter)&&adapter->graphRejectedBlocks()==1&&ap.tapeRequiresExplicitPrepare(),"Adapter lost Tone rejection");
        check(image(Native::from(*adapter,0))==from0&&image(Native::from(*adapter,1))==from1&&Native::queued(*adapter)==queued,"rejected Tone quantum advanced resampler/FIFO");
        const auto adapterStopped=image(Native::owner(ap).state());adapter->setParameters(p);ap.recoverFromNonFinite();
        check(Native::rejected(*adapter)&&ap.tapeRequiresExplicitPrepare()&&image(Native::owner(ap).state())==adapterStopped,"Adapter snapshot/recovery cleared Tone epoch");
        adapterInjection.restore();check(ap.tapeRequiresExplicitPrepare(),"Adapter test-poison repair cleared epoch");
        check(adapter->prepare(48000.f,p)&&!ap.tapeRequiresExplicitPrepare(),"declared Adapter prepare failed after test-owned poison repair");
        Native::quantum(*adapter);check(!Native::rejected(*adapter),"repaired Adapter did not resume");
    }
}
// V26 analytic OWN witness: U=2^-24, target-current=488U. Native
// delta/32 is >.5U; PE (rounded endpoint-current)/32 is exactly .5U,
// so ties-to-even keeps PE current fixed while Mac coefficients advance.
void selectedStereoGainGraphWitness(){
    Box<t::TapeStereoBand> band;fixture(band.object,0);
    band.object.gain.current=.625f;band.object.gain.target=value(0x3f2001e8u);band.object.gain.remaining=960.f;
    for(auto& filter:band.object.filters){filter.coefficients={{1.f,0.f,0.f,0.f,0.f}};filter.history.fill(0.f);filter.scale=1.f;}
    auto actual=audio(0);auto wanted=actual;auto legacy=actual;auto expected=band.object;auto oldGain=band.object.gain;
    tape_gain_test::stereo(wanted.left.object.data(),wanted.right.object.data(),expected.gain);
    t::applyTapeStereoSourceGain32(legacy.left.object.data(),legacy.right.object.data(),oldGain);
    check(image(wanted.left.object)!=image(legacy.left.object)||image(wanted.right.object)!=image(legacy.right.object),"fixed ramp cannot discriminate Mac from PE stereo gain");
    t::TapeProcessingContext context;prepare(context);
    check(call([&]{return t::processTapeMacStereoBandBlock32(actual.left.object.data(),actual.right.object.data(),band.object,context);}),"selected stereo gain fixture rejected");
    sameAudio(actual,wanted);check(image(band.object)==image(expected),"selected graph state differs");canaries(actual);canaries(wanted);canaries(legacy);canaries(band);
}
std::array<t::SourceGain20*,9> stereoOwners(t::TapeDelayState& s){return {{&s.input,&s.tone[2].gain,&s.tone[1].gain,&s.tone[0].gain,&s.driveCompensation,&s.polarity,&s.bypassDry,&s.delayedDry,&s.wet}};}
void nineSharedGainOwners(){
    auto owner=std::make_unique<t::RecoveredTapeDelay>();auto reference=std::make_unique<t::RecoveredTapeDelay>();prepareOwner(*owner);prepareOwner(*reference);
    auto& s=Access::delay(*owner);auto& expected=Access::delay(*reference);
    for(auto* state:{&s,&expected}){
        fixture(state->tone);state->latency=7;state->latencyIndex=125;
        for(unsigned row=0;row<4;++row)for(unsigned i=0;i<128;++i)state->latencyRings[row][i]=float(1+row*3+i%7)*0x1p-13f;
        auto gains=stereoOwners(*state);
        for(unsigned id=0;id<gains.size();++id)*gains[id]={value(0x7fc40404u+id),value(0x7f800000u),currents[id%3],targets[id%3],160.f+32.f*float(id)};
    }
    const auto entry=s;
    for(unsigned block=0;block<4;++block){
        auto actual=audio(block);auto wanted=actual;PrefixScratch scratch;Stage stage;auto& ref=Access::context(*reference);
        check(call([&]{return beforeTone(wanted,expected,Access::arena(*reference),ref,scratch);}),"nine-gain prefix rejected");
        check(call([&]{return referenceTone(wanted,expected.tone,ref,stage);}),"nine-gain Tone reference rejected");
        afterTone(wanted,expected,scratch);
        check(call([&]{return t::processTapeDelayBlock32(actual.left.object.data(),actual.right.object.data(),s,Access::arena(*owner),Access::context(*owner));}),"nine-gain real caller rejected");
        sameAudio(actual,wanted);sameCallerObservables(s,expected);
        check(image(Access::arena(*owner))==image(Access::arena(*reference)),"nine-gain unchanged Core arena differs");
        auto gains=stereoOwners(s);auto original=entry;auto before=stereoOwners(original);
        for(unsigned id=0;id<gains.size();++id){
            check(word(gains[id]->remaining)==word(before[id]->remaining-32.f*float(block+1)),"stereo owner missed pair or advanced twice");
            check(word(gains[id]->target)==word(before[id]->target)&&word(gains[id]->sampleRate)==word(before[id]->sampleRate)&&word(gains[id]->milliseconds)==word(before[id]->milliseconds),"stereo binding wrote producer fields");
        }
        canaries(actual);canaries(wanted);
    }
}
void legacyPEControls(){
    auto legacy=std::make_unique<t::RecoveredTapeDelay>();auto checked=std::make_unique<t::RecoveredTapeDelay>();
    check(legacy->prepare(48000.f,settings())&&checked->prepare(48000.f,settings(),Profile::windowsPe),"PE owner prepare changed");
    for(unsigned block=0;block<2;++block){auto a=audio(block);auto b=a;
        call([&]{legacy->processBlock32(a.left.object.data(),a.right.object.data());return true;});
        check(call([&]{return checked->processBlock32Checked(b.left.object.data(),b.right.object.data());}),"PE checked route rejected");
        sameAudio(a,b);sameCallerObservables(Access::delay(*legacy),Access::delay(*checked));
        check(legacy->processingProfile()==Profile::windowsPe&&checked->processingProfile()==Profile::windowsPe&&!checked->processingRequiresExplicitPrepare(),"PE default/profile policy changed");canaries(a);canaries(b);
    }
}
}
int main(){try{
    const auto inherited=fpcr();
    for(auto mode:{std::uint64_t{0},std::uint64_t{1}<<24}){FpScope scope(mode);directTwoBlocksAndPositionSelection();directFailurePrefixes();directEnvironmentAndOWNLimits();callerFamilyAndOrder();callerFailurePrefixes();nativeAndAdapterEpoch();selectedStereoGainGraphWitness();nineSharedGainOwners();legacyPEControls();}
    check(fpcr()==inherited,"test FP boundary did not restore entry FPCR");
    std::printf("%u Tape stereo Tone composition/prefix/epoch checks; six Biquads, OWN scales/shared gain; no new oracle/PCM\n",checks);return 0;
}catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
