// Written-only composition tests. No captured/new expected PCM or Source run.
#include "NativeAudioAdapter.hpp"
#include "timefx/tape/mac/RecoveredMacTapeSaturationAdapter.hpp"
#include "timefx/tape/mac/RecoveredMacTapeOuter.hpp"
#include "timefx/tape/RecoveredTapeCore.hpp"
#include "timefx/tape/RecoveredTapeLifecycle.hpp"
#include "amps/mac/RecoveredMacMonoGain.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>
#include <type_traits>

namespace body_alloc {std::atomic<std::uint64_t> calls{0};}
void* operator new(std::size_t n){body_alloc::calls.fetch_add(1);if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void* operator new(std::size_t n,std::align_val_t a){body_alloc::calls.fetch_add(1);void* p=nullptr;if(!::posix_memalign(&p,static_cast<std::size_t>(a),n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n,std::align_val_t a){return ::operator new(n,a);}
void operator delete(void* p)noexcept{std::free(p);}void operator delete[](void* p)noexcept{std::free(p);}
void operator delete(void* p,std::size_t)noexcept{std::free(p);}void operator delete[](void* p,std::size_t)noexcept{std::free(p);}
void operator delete(void* p,std::align_val_t)noexcept{std::free(p);}void operator delete[](void* p,std::align_val_t)noexcept{std::free(p);}
void operator delete(void* p,std::size_t,std::align_val_t)noexcept{std::free(p);}void operator delete[](void* p,std::size_t,std::align_val_t)noexcept{std::free(p);}

namespace reloaded::dsp::timefx::tape {
struct MacTapeIntegrationTestAccess {
    static auto& core(RecoveredTapeDelay& p){return p.object.dsp.core;}
    static auto& arena(RecoveredTapeDelay& p){return p.arena;}
    static auto& context(RecoveredTapeDelay& p){return p.processing;}
};
}
namespace reloaded::dsp {
struct NativeMacTapeIntegrationTestAccess {
    static auto& owner(NativeSignalPath& p){return *p.tapeDelay;}
    static auto& path(NativeAudioAdapter& p){return p.path;}
    static const auto& from(const NativeAudioAdapter& p,unsigned c){return p.fromInternal[c];}
    static bool rejected(const NativeAudioAdapter& p){return p.graphRejected;}
    static std::size_t queued(const NativeAudioAdapter& p){return p.queued;}
    static void quantum(NativeAudioAdapter& p){for(auto& c:p.internal)c.fill(0.f);p.internalCount=32;p.processInternalBlock();}
};
}
namespace {
namespace d=reloaded::dsp;namespace t=d::timefx::tape;namespace m=t::mac;namespace b=m::binding;
using Profile=t::TapeProcessingProfile;using Access=t::MacTapeIntegrationTestAccess;using Native=d::NativeMacTapeIntegrationTestAccess;using Block=std::array<float,32>;
#include "../dsp/timefx/tape/RecoveredTapeSaturationLiterals.inc"
unsigned checks=0;
void check(bool ok,const char* label){++checks;if(!ok)throw std::runtime_error(label);}
float value(std::uint32_t w){float x;std::memcpy(&x,&w,4);return x;}
std::uint32_t word(float x){std::uint32_t w;std::memcpy(&w,&x,4);return w;}
std::uint64_t fpcr(){std::uint64_t x;asm volatile("mrs %0, fpcr":"=r"(x)::"memory");return x;}
void fpcr(std::uint64_t x){asm volatile("msr fpcr, %0\nisb"::"r"(x):"memory");}
struct FpScope {std::uint64_t saved=fpcr();explicit FpScope(std::uint64_t x){fpcr(x);}~FpScope(){fpcr(saved);}};
template<class T>auto image(const T& x){static_assert(std::is_trivially_copyable_v<T>);std::array<unsigned char,sizeof(T)> r;std::memcpy(r.data(),&x,sizeof(T));return r;}
template<class F>bool call(F f){const auto count=body_alloc::calls.load(),env=fpcr();const bool ok=f();check(count==body_alloc::calls.load(),"controlled processing allocated C++ storage");check(env==fpcr(),"processing changed caller FPCR");return ok;}
auto normalized(t::TapeSaturationState s){s.arenaVector.fill(nullptr);s.weights.fill(nullptr);s.biases=nullptr;s.states.fill(nullptr);return image(s);}
auto bindings(const t::TapeSaturationState& s){std::array<float*,17> out{};unsigned i=0;for(auto p:s.arenaVector)out[i++]=p;for(auto p:s.weights)out[i++]=p;out[i++]=s.biases;for(auto p:s.states)out[i++]=p;return out;}
void sameSat(const t::TapeSaturationState& x,const t::TapeSaturationState& y){check(normalized(x)==normalized(y),"declared saturation state differs");}
void same(const Block& x,const Block& y){check(image(x)==image(y),"audio bits differ");}
void fill(Block& x,unsigned block){for(unsigned i=0;i<32;++i)x[i]=float(int((i*3+block*7)%29)-14)*0x1p-12f;}
void sameArena(const t::TapeSaturationArena& x,const t::TapeSaturationArena& y){check(image(x)==image(y),"arena bits differ");}
void prepareContext(t::TapeProcessingContext& c){check(t::prepareTapeProcessing(Profile::experimentalMacPrimitives,48000,c),"Mac context prepare rejected");}

void referenceMacGain(float* audio,t::SourceGain20& s){
    d::GainState gain{s.current,s.target,s.remaining};
    d::amps::mac::processMonoGainBlock32(audio,gain);
    s.current=gain.current;s.remaining=gain.remainingSamples;
}


// Frozen TEST_DESIGN tables, not a predicate copied from the candidate.
struct StartupExpectation {std::uint32_t next;bool targets;};
struct StartupCase {std::uint32_t entry;StartupExpectation expected;};
constexpr std::array<StartupCase,8> startupCases{{
    {0u,{1u,false}},{12u,{13u,false}},{13u,{14u,false}},{14u,{15u,true}},
    {15u,{15u,false}},{16u,{16u,false}},{0x80000000u,{0x80000000u,false}},
    {0xffffffffu,{0xffffffffu,false}}
}};
constexpr std::array<StartupCase,2> failureCases{{{13u,{14u,false}},{14u,{15u,true}}}};
constexpr std::array<std::uint32_t,4> continuityStarts{{0u,12u,13u,14u}};
constexpr std::array<std::array<StartupExpectation,18>,4> continuity{{
    {{{1u,false},{2u,false},{3u,false},{4u,false},{5u,false},{6u,false},{7u,false},{8u,false},{9u,false},{10u,false},{11u,false},{12u,false},{13u,false},{14u,false},{15u,true},{15u,false},{15u,false},{15u,false}}},
    {{{13u,false},{14u,false},{15u,true},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false}}},
    {{{14u,false},{15u,true},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false}}},
    {{{15u,true},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false},{15u,false}}}
}};
struct EpsilonCase {
    std::uint32_t wetBefore,dryBefore,wetAfter,dryAfter,wetRemaining,dryRemaining;
};
constexpr std::array<EpsilonCase,8> epsilonCases{{
    {0x3f000000u,0x3f000000u,0x3f800000u,0x00000000u,0x43f00000u,0x43f00000u},
    {0x3f800000u,0x00000000u,0x3f800000u,0x00000000u,0x42c00000u,0x43200000u},
    {0x3f800001u,0x35800000u,0x3f800001u,0x35800000u,0x42c00000u,0x43200000u},
    {0x3f7fffffu,0xb5800000u,0x3f7fffffu,0xb5800000u,0x42c00000u,0x43200000u},
    {0x3f800000u,0x3727c5acu,0x3f800000u,0x3727c5acu,0x42c00000u,0x43200000u},
    {0x3f800000u,0x3727c5adu,0x3f800000u,0x00000000u,0x42c00000u,0x43f00000u},
    {0x3f800000u,0x3727c5abu,0x3f800000u,0x3727c5abu,0x42c00000u,0x43200000u},
    {0x3f800000u,0x80000000u,0x3f800000u,0x80000000u,0x42c00000u,0x43200000u}
}};
unsigned focusedEntries=0;
bool focused(Block& audio,t::TapeSaturationState& s,t::TapeSaturationArena& a,
             t::TapeProcessingContext& c){
    ++focusedEntries;
    return call([&]{return t::processTapeMacSaturationBlock32(audio.data(),s,a,c);});
}
template<class T>struct Guarded {
    std::array<std::uint32_t,4> before{{0x13579bdfu,0x13579bdfu,0x13579bdfu,0x13579bdfu}};
    T object{};
    std::array<std::uint32_t,4> after{{0x2468ace0u,0x2468ace0u,0x2468ace0u,0x2468ace0u}};
};
template<class T>void canaries(const Guarded<T>& g){
    for(auto x:g.before)check(x==0x13579bdfu,"startup prefix canary changed");
    for(auto x:g.after)check(x==0x2468ace0u,"startup suffix canary changed");
}
void rejected(const t::TapeProcessingContext& c){
    check(!c.valid&&c.requiresPrepare,"startup failure did not latch");
}
// Only used for frozen far-target rows. 480 is the unchanged OWN setter's
// 48000Hz/10ms result, not qualification of the opaque native timer provider.
void farStartupExpectation(t::TapeSaturationState& s,StartupExpectation e){
    if(e.targets){
        s.wet.target=value(0x3f800000u);s.wet.remaining=value(0x43f00000u);
        s.dry.target=value(0x00000000u);s.dry.remaining=value(0x43f00000u);
    }
    s.startupBlocks=e.next;
}
void cleanFarFixture(t::TapeSaturationState& s,t::TapeSaturationArena& a){
    t::resetTapeSaturation(s,a);t::loadRecoveredTapeSaturationWeights(a);s.dirty=0;
    s.wet={48000.f,10.f,.25f,.5f,96.f};s.dry={48000.f,10.f,.75f,.5f,160.f};
    s.inputGain=.5f;s.outputGain=.75f;s.drive=1.375f;s.previousDrive=.875f;s.smoothing=.0625f;
}
void counterPrefix(const StartupCase& row){
    Guarded<t::TapeSaturationState> gs;Guarded<t::TapeSaturationArena> ga;
    Guarded<Block> audio;Guarded<t::TapeProcessingContext> context;
    auto& s=gs.object;auto& a=ga.object;cleanFarFixture(s,a);s.startupBlocks=row.entry;
    s.smoothing=value(0x7fc12345u);fill(audio.object,1);prepareContext(context.object);
    auto expected=s;farStartupExpectation(expected,row.expected);
    const auto before=audio.object;const auto arenaBefore=image(a);const auto pointers=bindings(s);
    check(!focused(audio.object,s,a,context.object),"counter prefix did not stop before NN");
    rejected(context.object);sameSat(s,expected);same(audio.object,before);
    check(image(a)==arenaBefore&&bindings(s)==pointers,"counter prefix changed arena/bindings");
    canaries(gs);canaries(ga);canaries(audio);canaries(context);
}
void isolatedCounterPrefixes(){for(const auto& row:startupCases)counterPrefix(row);}
void epsilonTargetPrefixes(){
    for(const auto& row:epsilonCases){
        Guarded<t::TapeSaturationState> gs;Guarded<t::TapeSaturationArena> ga;
        Guarded<Block> audio;Guarded<t::TapeProcessingContext> context;
        auto& s=gs.object;auto& a=ga.object;cleanFarFixture(s,a);s.startupBlocks=14u;
        s.wet.target=value(row.wetBefore);s.dry.target=value(row.dryBefore);
        s.smoothing=value(0x7fc54321u);fill(audio.object,2);prepareContext(context.object);
        auto expected=s;expected.startupBlocks=15u;
        expected.wet.target=value(row.wetAfter);expected.dry.target=value(row.dryAfter);
        expected.wet.remaining=value(row.wetRemaining);expected.dry.remaining=value(row.dryRemaining);
        const auto before=audio.object;const auto arenaBefore=image(a);const auto pointers=bindings(s);
        check(!focused(audio.object,s,a,context.object),"epsilon prefix did not stop before NN");
        rejected(context.object);sameSat(s,expected);same(audio.object,before);
        check(image(a)==arenaBefore&&bindings(s)==pointers,"epsilon prefix changed arena/bindings");
        canaries(gs);canaries(ga);canaries(audio);canaries(context);
    }
}

// The reference uses qualified leaves directly, not the adapter/arena/gain view.
// Wet/dry and the four supplied outer graphs use their qualified Mac leaves;
// the reference checks binding/order, not an independent numerical oracle.
// Packing itself has its separate independent all32-case binding test.
bool referenceBody(Block& audio,t::TapeSaturationState& s,t::TapeSaturationArena& a,StartupExpectation startup,bool forceDirty=false){
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    if((s.dirty&255u)!=0||forceDirty){s.dirty&=~255u;t::loadRecoveredTapeSaturationWeights(a);
        m::ConditionerValues v{};if(!m::conditionDrive(s.drive,b::endpoints(),v))return false;
        m::NetworkState seed{};seed.A[0]=v.A0;seed.A[1]=v.A1;seed.B[0]=v.B0;seed.B[1]=v.B1;b::scatterState(seed,a);
        s.previousDrive=v.previousDrive;s.dcTarget=v.dcTarget;s.dcCurrent=v.dcCurrent;
        s.dcCurrent=s.dcTarget;s.follower.rate=60;s.follower.envelope=0;
        t::setTapeSaturationFollowerTimes(s.follower,s.follower.attackMilliseconds,s.follower.releaseMilliseconds);
    }
    farStartupExpectation(s,startup); // Literal test-driver action; no candidate/PE predicate.
    m::outer::DriveResult drive;
    if(!m::outer::drive32({s.drive,s.smoothing,s.previousDrive},drive))return false;
    s.previousDrive=drive.current;Block input,zero{},dry;
    for(unsigned i=0;i<32;++i){audio[i]=s.inputGain*audio[i];input[i]=C145ce1900*audio[i];dry[i]=audio[i];}
    const auto model=b::gatherModel(a);auto state=b::gatherState(a);m::NetworkInputs32 inputs{};inputs.X=input;inputs.D=drive.scaled;inputs.Z=zero;Block output{};
    if(!m::processNetwork32(model,inputs,output,state))return false;b::scatterState(state,a);audio=output;
    m::outer::DcResult dc;
    if(!m::outer::dc32({{s.dcTarget,s.smoothing,s.dcCurrent},audio},dc))return false;
    s.dcCurrent=dc.current;audio=dc.audio;
    m::outer::FilterResult filter;
    if(!m::outer::filter32({s.dcFilter[3],s.dcFilter[4],s.dcFilter[5],s.dcFilter[0],s.dcFilter[1],audio},filter))return false;
    s.dcFilter[0]=filter.h0;s.dcFilter[1]=filter.h1;audio=filter.audio;
    for(unsigned i=0;i<32;++i)audio[i]=C145ce1720*audio[i];
    referenceMacGain(audio.data(),s.wet);referenceMacGain(dry.data(),s.dry);
    float peak=0;for(unsigned i=0;i<32;++i){audio[i]=dry[i]+audio[i];peak=std::fmax(std::fabs(audio[i]),peak);}
    const float absolute=std::fabs(peak);const float c=absolute<=s.follower.envelope?s.follower.releaseCoefficient:s.follower.attackCoefficient;
    m::outer::FollowerResult follower;
    if(!m::outer::followerTail({absolute,c,s.follower.envelope},follower))return false;
    s.follower.envelope=follower.envelope;s.follower.last=follower.last;
    for(unsigned i=0;i<32;++i)audio[i]=s.outputGain*audio[i];return true;
}

void bodyContinuityAndStartup(){
    for(unsigned seed=0;seed<4;++seed){t::TapeSaturationState actual{},expected{};t::TapeSaturationArena a{},e{};
        t::resetTapeSaturation(actual,a,48000.f,float(seed)*2.5f);actual.dirty=0x12340001u;actual.startupBlocks=continuityStarts[seed];
        actual.parameters.fill(0x5a);actual.followerController.fill(0x69);actual.opaqueC0=0x12345678u;actual.opaque188=0x1122334455667788ull;actual.padding16c=0x87654321u;
        actual.inputGain=.5f+float(seed)*.125f;actual.outputGain=.75f;
        for(unsigned i=468;i<596;++i)a.values[i]=value(0x7fc02000u+i);
        expected=actual;e=a;t::bindTapeSaturationStorage(expected,e);t::TapeProcessingContext context;prepareContext(context);
        for(unsigned block=0;block<18;++block){if(block==3){check(t::setTapeSaturationDrive(actual,.37f)&&t::setTapeSaturationDrive(expected,.37f),"private shape delivery rejected");check((actual.dirty&255u)==0,"drive setter invented dirty");}
            Block x,y;fill(x,block+seed);y=x;const auto startup=continuity[seed][block];const auto pointers=bindings(actual);
            check(focused(x,actual,a,context),"checked body rejected finite fixture");
            check(call([&]{return referenceBody(y,expected,e,startup);}),"explicit leaf composition rejected");same(x,y);sameSat(actual,expected);sameArena(a,e);
            check(bindings(actual)==pointers,"body changed bound OWN pointer fields");
            check(actual.dirty==0x12340000u,"dirty high bits or clear changed");
            check(actual.startupBlocks==startup.next,"literal startup counter differs");
            if(startup.targets)check(word(actual.wet.target)==0x3f800000u&&word(actual.dry.target)==0u,"literal 14->15 gain scheduling omitted");
            for(unsigned i=500;i<596;++i)check(word(a.values[i])==0x7fc02000u+i,"body consumed/wrote neural scratch");
            for(unsigned i:{472u,473u,474u,475u,480u,481u,482u,483u,488u,489u,490u,491u,496u,497u,498u,499u})check(word(a.values[i])==0,"dirty32 clear/padding preservation changed");
        }
    }
}
void cleanNeverReconditions(){
    t::TapeSaturationState s{},reference{},wrong{};t::TapeSaturationArena a{},e{},w{};
    t::resetTapeSaturation(s,a);s.dirty=0;s.startupBlocks=15;a.values.fill(0.f);a.values[356]=1.f;a.values[476]=1.f;
    s.previousDrive=1.f;s.drive=7.5f;reference=s;wrong=s;e=a;w=a;t::bindTapeSaturationStorage(reference,e);t::bindTapeSaturationStorage(wrong,w);
    t::TapeProcessingContext c;prepareContext(c);Block x{},y{},z{};
    check(call([&]{return t::processTapeMacSaturationBlock32(x.data(),s,a,c);}),"clean fixture rejected");
    check(referenceBody(y,reference,e,{15u,false}),"clean reference rejected");check(referenceBody(z,wrong,w,{15u,false},true),"wrong-order witness rejected");same(x,y);sameSat(s,reference);sameArena(a,e);
    check(image(b::gatherState(a))!=image(b::gatherState(w)),"fixture did not distinguish spurious clean conditioning");
}
void conditionerFailurePrefix(){
    for(const auto& row:failureCases){
        Guarded<t::TapeSaturationState> gs;Guarded<t::TapeSaturationArena> ga;
        Guarded<Block> audio;Guarded<t::TapeProcessingContext> context;
        auto& s=gs.object;auto& a=ga.object;t::resetTapeSaturation(s,a);
        s.dirty=0x76540001u;s.startupBlocks=row.entry;s.drive=value(0x7fc12345u);
        s.previousDrive=.25f;s.dcTarget=.125f;s.dcCurrent=-.25f;
        for(unsigned i=468;i<596;++i)a.values[i]=value(0x7fc03000u+i);
        auto expected=s;expected.dirty&=~255u;auto expectedArena=a;
        t::loadRecoveredTapeSaturationWeights(expectedArena);fill(audio.object,1);
        const auto before=audio.object;prepareContext(context.object);
        check(!focused(audio.object,s,a,context.object),"Conditioner false swallowed");
        rejected(context.object);same(audio.object,before);sameSat(s,expected);sameArena(a,expectedArena);
        const auto frozen=image(s);const auto frozenArena=image(a);
        check(!call([&]{return t::processTapeMacSaturationBlock32(audio.object.data(),s,a,context.object);}),"latched body continued");
        check(image(s)==frozen&&image(a)==frozenArena,"latched body changed owner");
        canaries(gs);canaries(ga);canaries(audio);canaries(context);
    }
}
void driveFailurePrefixes(){for(const auto& row:failureCases)counterPrefix(row);}
void networkFailurePrefix(){
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    for(const auto& row:failureCases){
        Guarded<t::TapeSaturationState> gs;Guarded<t::TapeSaturationArena> ga;
        Guarded<Block> audio;Guarded<t::TapeProcessingContext> context;
        auto& s=gs.object;auto& a=ga.object;cleanFarFixture(s,a);s.startupBlocks=row.entry;
        s.inputGain=2.f;s.previousDrive=1.f;s.drive=7.5f;a.values[0]=value(0x7fc12345u);
        auto expected=s;farStartupExpectation(expected,row.expected);
        m::outer::DriveResult drive;
        check(m::outer::drive32({expected.drive,expected.smoothing,expected.previousDrive},drive),"qualified drive prefix rejected");
        expected.previousDrive=drive.current;fill(audio.object,2);auto expectedAudio=audio.object;
        for(float& x:expectedAudio)x=expected.inputGain*x;
        const auto beforeArena=image(a);prepareContext(context.object);
        check(!focused(audio.object,s,a,context.object),"NN false swallowed");
        rejected(context.object);sameSat(s,expected);same(audio.object,expectedAudio);
        check(image(a)==beforeArena,"NN false scattered state or changed model");
        canaries(gs);canaries(ga);canaries(audio);canaries(context);
    }
}
void afterNetworkFailurePrefix(){
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    for(const auto& row:failureCases){
        Guarded<t::TapeSaturationState> gs;Guarded<t::TapeSaturationArena> ga;
        Guarded<Block> audio;Guarded<t::TapeProcessingContext> context;
        auto& s=gs.object;auto& a=ga.object;cleanFarFixture(s,a);s.startupBlocks=row.entry;
        s.dcTarget=value(0x7fc76543u);s.dcCurrent=.125f;
        auto expected=s;auto expectedArena=a;farStartupExpectation(expected,row.expected);
        m::outer::DriveResult drive;
        check(m::outer::drive32({expected.drive,expected.smoothing,expected.previousDrive},drive),"post-NN drive fixture rejected");
        expected.previousDrive=drive.current;fill(audio.object,3);
        m::NetworkInputs32 inputs{};
        for(unsigned i=0;i<32;++i){const float scaled=expected.inputGain*audio.object[i];inputs.X[i]=C145ce1900*scaled;}
        inputs.D=drive.scaled; // Z remains the explicitly initialized zero block.
        const auto model=b::gatherModel(expectedArena);auto state=b::gatherState(expectedArena);Block expectedAudio{};
        check(m::processNetwork32(model,inputs,expectedAudio,state),"post-NN supplied network fixture rejected");
        b::scatterState(state,expectedArena);prepareContext(context.object);
        check(!focused(audio.object,s,a,context.object),"DC false after NN swallowed");
        rejected(context.object);sameSat(s,expected);same(audio.object,expectedAudio);sameArena(a,expectedArena);
        canaries(gs);canaries(ga);canaries(audio);canaries(context);
    }
}
t::TapeDelaySettings settings(){t::TapeDelaySettings x;x.active=true;x.syncMode=0;x.timeMilliseconds=32.f;return x;}
d::NativeSignalParameters parameters(){d::NativeSignalParameters p;p.tapeProcessingProfile=Profile::experimentalMacPrimitives;p.gateEnabled=false;p.ampEnabled=false;p.cabinetEnabled=false;p.pedalsEnabled=false;p.postEffectsEnabled=true;p.tapeDelay=settings();p.reverb.active=false;return p;}
void resetAndPrepareMasks(){
    auto owner=std::make_unique<t::RecoveredTapeDelay>();check(owner->prepare(48000,settings(),Profile::experimentalMacPrimitives),"owner prepare rejected");auto& core=Access::core(*owner);auto& a=Access::arena(*owner);Block l{},r{};
    check(call([&]{return owner->processBlock32Checked(l.data(),r.data());}),"owner first dirty block rejected");const auto before=image(a);const auto previous=word(core.saturation.previousDrive),startup=core.saturation.startupBlocks,dirty=core.saturation.dirty;
    t::resetTapeCoreSource(core,a);check(image(a)==before&&word(core.saturation.previousDrive)==previous&&core.saturation.startupBlocks==startup&&core.saturation.dirty==dirty,"common reset touched neural state/epoch");
    check(t::prepareTapeCoreNoAllocation(core,a,48000.f),"reused prepare rejected");check(image(a)==before&&(core.saturation.dirty&255u)==1&&core.saturation.startupBlocks==0,"prepare conditioned before dirty audio");
}
void nativeAndAdapterLatch(){
    auto path=std::make_unique<d::NativeSignalPath>();const auto p=parameters();path->prepare(48000,p);Block l{},r{};
    check(call([&]{return path->processStereoBlock32(l.data(),r.data());}),"initial Native quantum rejected");auto& owner=Native::owner(*path);auto& core=Access::core(owner);Access::arena(owner).values[0]=value(0x7fc12345u);const auto cursor=core.ring.writeIndex;const auto bands0=image(core.filters.bands[0].filter.history);const auto bands1=image(core.filters.bands[1].filter.history);const auto startup=core.saturation.startupBlocks;
    check(!call([&]{return path->processStereoBlock32(l.data(),r.data());}),"Native lost neural false");check(path->tapeRequiresExplicitPrepare()&&core.ring.writeIndex==cursor,"neural failure reached ring or lost latch");check(core.saturation.startupBlocks==startup+1,"Native fixture did not reach saturation prefix");check(image(core.filters.bands[0].filter.history)==bands0&&image(core.filters.bands[1].filter.history)==bands1,"neural failure continued later bands");
    const auto frozen=image(owner.state());const auto arena=image(owner.saturationArena());auto next=p;next.inputDecibels=1.f;path->setParameters(next);path->recoverFromNonFinite();check(image(owner.state())==frozen&&image(owner.saturationArena())==arena&&path->tapeRequiresExplicitPrepare(),"snapshot/NaN recovery cleared Tape latch");
    path->prepare(48000,p);check(!path->tapeRequiresExplicitPrepare()&&call([&]{return path->processStereoBlock32(l.data(),r.data());}),"explicit Native prepare did not recover");
    auto adapter=std::make_unique<d::NativeAudioAdapter>();check(adapter->prepare(48000,p),"Adapter prepare rejected");Native::quantum(*adapter);auto& ap=Native::path(*adapter);auto& ao=Native::owner(ap);Access::arena(ao).values[0]=value(0x7fc12345u);const auto from0=image(Native::from(*adapter,0)),from1=image(Native::from(*adapter,1));const auto queued=Native::queued(*adapter);
    Native::quantum(*adapter);check(Native::rejected(*adapter)&&ap.tapeRequiresExplicitPrepare()&&adapter->graphRejectedBlocks()==1,"Adapter did not latch neural rejection");check(image(Native::from(*adapter,0))==from0&&image(Native::from(*adapter,1))==from1&&Native::queued(*adapter)==queued,"rejected neural quantum was resampled/enqueued");
    adapter->setParameters(next);check(ap.tapeRequiresExplicitPrepare()&&Native::rejected(*adapter),"ordinary Adapter snapshot recovered latch");check(adapter->prepare(48000,p)&&!ap.tapeRequiresExplicitPrepare(),"explicit Adapter prepare did not recover");
}
void wrongContextAndPE(){
    t::TapeSaturationState s{};t::TapeSaturationArena a{};t::resetTapeSaturation(s,a);Block audio{};const auto ss=image(s);const auto aa=image(a);const auto xx=image(audio);t::TapeProcessingContext c;
    check(!t::processTapeMacSaturationBlock32(audio.data(),s,a,c),"Mac adapter silently used PE profile");check(c.requiresPrepare&&image(s)==ss&&image(a)==aa&&image(audio)==xx,"wrong profile mutated numerical objects");
    auto old=std::make_unique<t::RecoveredTapeDelay>();auto checked=std::make_unique<t::RecoveredTapeDelay>();check(old->prepare(44100,settings())&&checked->prepare(44100,settings(),Profile::windowsPe),"PE rate/default prepare changed");
    for(unsigned block=0;block<8;++block){Block l,r,cl,cr;fill(l,block);fill(r,block+4);cl=l;cr=r;
        const auto n=body_alloc::calls.load(),env=fpcr();t::processTapeCoreBlock32(l.data(),r.data(),Access::core(*old),Access::arena(*old));check(n==body_alloc::calls.load()&&env==fpcr(),"PE void processing allocated/changed FP");
        check(call([&]{return t::processTapeCoreBlock32(cl.data(),cr.data(),Access::core(*checked),Access::arena(*checked),Access::context(*checked));}),"PE checked route rejected");same(l,cl);same(r,cr);sameArena(Access::arena(*old),Access::arena(*checked));sameSat(Access::core(*old).saturation,Access::core(*checked).saturation);
    }
}
}
int main(){try{for(auto mode:{std::uint64_t{0},std::uint64_t{1}<<24}){FpScope inherited(mode);const auto focusedBefore=focusedEntries;isolatedCounterPrefixes();epsilonTargetPrefixes();bodyContinuityAndStartup();conditionerFailurePrefix();driveFailurePrefixes();networkFailurePrefix();afterNetworkFailurePrefix();check(focusedEntries-focusedBefore==96u,"focused startup entry count changed");cleanNeverReconditions();resetAndPrepareMasks();nativeAndAdapterLatch();wrongContextAndPE();}std::printf("%u Tape neural body/lifecycle integration checks; no Source/PCM\n",checks);return 0;}catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
