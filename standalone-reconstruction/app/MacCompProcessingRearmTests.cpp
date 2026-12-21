// Supplied-field binding tests. WRITTEN_INPUTS/PRE_TEST_INPUT_FREEZE predate
// this TU. The reference composes existing qualified leaves and the same
// qualified target helper; it is NOT an independent arithmetic oracle.
#include "NativeAudioAdapter.hpp"
#include "amps/mac/RecoveredMacGainControls.hpp"
#include "compressor/RecoveredCompMono.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <memory>
#include <new>
#include <stdexcept>
#include <type_traits>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error "MacCompProcessingRearmTests require Apple ARM64"
#endif

namespace rearm_alloc {std::atomic<std::uint64_t> news{0},deletes{0};}
void* operator new(std::size_t n){rearm_alloc::news.fetch_add(1);if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void* operator new(std::size_t n,std::align_val_t a){rearm_alloc::news.fetch_add(1);void* p=nullptr;if(!::posix_memalign(&p,static_cast<std::size_t>(a),n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n,std::align_val_t a){return ::operator new(n,a);}
void* operator new(std::size_t n,const std::nothrow_t&)noexcept{try{return ::operator new(n);}catch(...){return nullptr;}}
void* operator new[](std::size_t n,const std::nothrow_t&)noexcept{try{return ::operator new[](n);}catch(...){return nullptr;}}
void* operator new(std::size_t n,std::align_val_t a,const std::nothrow_t&)noexcept{try{return ::operator new(n,a);}catch(...){return nullptr;}}
void* operator new[](std::size_t n,std::align_val_t a,const std::nothrow_t&)noexcept{try{return ::operator new[](n,a);}catch(...){return nullptr;}}
void operator delete(void* p)noexcept{rearm_alloc::deletes.fetch_add(1);std::free(p);}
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

namespace reloaded::dsp {
// Existing test seams only. No production hooks, state fields or friend edits.
struct NativeMacCompIntegrationTestAccess {
    static auto& state(NativeSignalPath& p,unsigned channel){return p.compressors[channel];}
    static auto& backend(NativeSignalPath& p,unsigned channel){return p.compressorBackends[channel];}
};
struct NativeExperimentalGainTestAccess {
    static auto& path(NativeAudioAdapter& p){return p.path;}
    static const auto& from(const NativeAudioAdapter& p){return p.fromInternal;}
    static auto queued(const NativeAudioAdapter& p){return p.queued;}
    static auto readIndex(const NativeAudioAdapter& p){return p.readIndex;}
    static auto writeIndex(const NativeAudioAdapter& p){return p.writeIndex;}
    static bool rejected(const NativeAudioAdapter& p){return p.graphRejected;}
    static const auto& internal(const NativeAudioAdapter& p){return p.internal;}
    static void quantum(NativeAudioAdapter& p,const std::array<float,32>& l,const std::array<float,32>& r){
        p.internal[0]=l;p.internal[1]=r;p.internalCount=32;p.processInternalBlock();
    }
};
}
namespace {
namespace d=reloaded::dsp;
namespace c=d::compressor;
namespace a=d::amps::mac;
using Block=std::array<float,32>;
using Profile=c::CompNeuralProfile;
using Update=a::GainControlUpdate;
using Native=d::NativeMacCompIntegrationTestAccess;
using Host=d::NativeExperimentalGainTestAccess;
enum class Route {eqFiltered,eqDry,monoBypass,monoCompressed};
enum class Mode {updated,unchanged,rejected};
constexpr std::array<Route,4> routes{{Route::eqFiltered,Route::eqDry,Route::monoBypass,Route::monoCompressed}};
unsigned checks=0;
void check(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
float value(std::uint32_t bits){float result;std::memcpy(&result,&bits,4);return result;}
std::uint32_t word(const float& x){std::uint32_t result;std::memcpy(&result,&x,4);return result;}
template<class T>auto image(const T& object){static_assert(std::is_trivially_copyable_v<T>);std::array<unsigned char,sizeof(T)> result;std::memcpy(result.data(),&object,sizeof(T));return result;}
std::uint64_t fpcr(){std::uint64_t result;asm volatile("mrs %0,fpcr":"=r"(result)::"memory");return result;}
void fpcr(std::uint64_t mode){asm volatile("msr fpcr,%0\nisb"::"r"(mode):"memory");}
struct FpScope {std::uint64_t saved=fpcr();explicit FpScope(std::uint64_t mode){fpcr(mode);}~FpScope(){fpcr(saved);}};
template<class F>bool call(F function){
    const auto n=rearm_alloc::news.load();const auto del=rearm_alloc::deletes.load();const auto mode=fpcr();
    const bool ok=function();
    check(n==rearm_alloc::news.load()&&del==rearm_alloc::deletes.load(),"rearm call changed controlled C++ new/delete");
    check(mode==fpcr(),"rearm call changed inherited FPCR");return ok;
}
template<class T>struct Box {
    std::array<std::uint32_t,4> before{{0x13579bdfu,0x13579bdfu,0x13579bdfu,0x13579bdfu}};
    T object{};
    std::array<std::uint32_t,4> after{{0x2468ace0u,0x2468ace0u,0x2468ace0u,0x2468ace0u}};
};
template<class T>void canaries(const Box<T>& x){for(auto v:x.before)check(v==0x13579bdfu,"prefix canary changed");for(auto v:x.after)check(v==0x2468ace0u,"suffix canary changed");}
Block audio(unsigned block,unsigned channel=0){Block x;for(unsigned i=0;i<32;++i)x[i]=channel?float(int((i*7+block*5)%19)-9)*0x1p-9f:float(int((i*5+block*3)%17)-8)*0x1p-8f;return x;}
bool zeros(const Block& x){for(float v:x)if(word(v)!=0u)return false;return true;}
bool isEq(Route r){return r==Route::eqFiltered||r==Route::eqDry;}
d::GainState& destination(c::CompMonoState& s,Route r){
    switch(r){case Route::eqFiltered:return s.wet.filteredFade;case Route::eqDry:return s.wet.dryFade;
        case Route::monoBypass:return s.bypassFade;case Route::monoCompressed:return s.compressedFade;}
    return s.bypassFade;
}
d::GainTiming& timing(c::CompMonoState& s,Route r){return isEq(r)?s.wet.eqFadeTiming:s.fadeTiming;}
c::CompMonoControls controls(){return {.5f,.5f,.5f,.5f,0.f};}
void prepare(c::CompMonoState& s,c::CompNeuralBackendContext& context,Profile profile=Profile::experimentalMacNeural){
    check(c::prepareCompMono(48000.f,controls(),s,profile,context),"fixture prepare rejected");
    const auto expectedA1=profile==Profile::experimentalMacNeural?0xbf7f54a6u:0xbf7f54a7u;
    check(word(s.wet.highpass.a1)==expectedA1,"20 Hz compressor highpass a1 profile differs");
}
void fixture(c::CompMonoState& s,Route r,Mode mode,unsigned pending,bool maskUnused){
    // Deliberate supplied state, not public delivery or native constructor data.
    s.currentPath=s.requestedPath=1;s.pending=pending;
    s.wet.eqBypassCurrent=s.wet.eqBypassRequested=0;s.wet.eqBypassPending=pending;
    s.bypassFade={.25f,.25f,0.f};s.compressedFade={.5f,.5f,0.f};
    s.wet.filteredFade={.5f,.5f,0.f};s.wet.dryFade={.25f,.25f,0.f};
    if(r==Route::eqFiltered){s.wet.eqBypassCurrent=1;s.wet.eqBypassRequested=0;s.wet.dryFade={.5f,.5f,0.f};}
    if(r==Route::eqDry){s.wet.eqBypassCurrent=0;s.wet.eqBypassRequested=1;s.wet.filteredFade={.5f,.5f,0.f};}
    if(r==Route::monoBypass){s.currentPath=1;s.requestedPath=0;s.compressedFade={.5f,.5f,0.f};}
    if(r==Route::monoCompressed){s.currentPath=0;s.requestedPath=1;s.bypassFade={.5f,.5f,0.f};}
    destination(s,r)=mode==Mode::unchanged?d::GainState{1.f,1.f,0.f}:d::GainState{.25f,.25f,0.f};
    timing(s,r)={48000.f,mode==Mode::updated?50.f:value(0x7fc51515u)};
    if(maskUnused){
        s.controls.volume=value(0x7fc61616u);s.upperGainDb=value(0x7fc71717u);s.lowerGainDb=value(0xff800000u);
        s.wet.shelfTiming={value(0x7fc81818u),value(0x7f800000u)};
        s.wet.tone.opaquePrefix.fill(0xa5u);s.wet.tone.opaqueMiddle.fill(0x5au);
    }
}
void flags(const c::CompMonoState& s,Route r){
    if(r==Route::eqFiltered)check(s.wet.eqBypassCurrent==0&&s.wet.eqBypassRequested==0&&s.wet.eqBypassPending==0,"filtered rearm flags/order differ");
    if(r==Route::eqDry)check(s.wet.eqBypassCurrent==1&&s.wet.eqBypassRequested==1&&s.wet.eqBypassPending==0,"dry rearm flags/order differ");
    if(r==Route::monoBypass)check(s.currentPath==0&&s.requestedPath==0&&s.pending==0,"bypass rearm flags/order differ");
    if(r==Route::monoCompressed)check(s.currentPath==1&&s.requestedPath==1&&s.pending==0,"compressed rearm flags/order differ");
}
void unused(const c::CompMonoState& now,const c::CompMonoState& old){
    check(word(now.controls.volume)==word(old.controls.volume)&&word(now.upperGainDb)==word(old.upperGainDb)&&word(now.lowerGainDb)==word(old.lowerGainDb),"raw Audio API consumed unrelated public/cache fields");
    check(image(now.wet.shelfTiming)==image(old.wet.shelfTiming),"unused shelf timing changed");
    check(now.wet.tone.opaquePrefix==old.wet.tone.opaquePrefix&&now.wet.tone.opaqueMiddle==old.wet.tone.opaqueMiddle,"unused Tone carriers changed");
}
struct Schedule {bool eq=false,mono=false;Route eqRoute=Route::eqFiltered,monoRoute=Route::monoBypass;};
Schedule event(Route r){Schedule s;if(isEq(r)){s.eq=true;s.eqRoute=r;}else{s.mono=true;s.monoRoute=r;}return s;}
struct Trace {
    unsigned events=0;std::array<Update,2> status{};std::array<d::GainState,2> before{},after{};
    std::array<d::GainTiming,2> timings{};std::array<Block,2> audio{};
    bool reachedTone=false,monoPublished=false;
};
// The schedule is fixed by the fixture. No copied finished()/epsilon predicate
// and no candidate output chooses which helper or expected value is used.
bool target(d::GainState& gain,const d::GainTiming& t,const Block& x,c::CompNeuralBackendContext& context,Trace& trace){
    const auto i=trace.events++;check(i<trace.status.size(),"reference trace capacity");
    trace.before[i]=gain;trace.timings[i]=t;trace.audio[i]=x;
    trace.status[i]=a::setMacGainLinearTarget(gain,t,1.f);trace.after[i]=gain;
    if(trace.status[i]==Update::rejected){context.supported=false;return false;}return true;
}
void scale(Block& x,float gain){for(auto& v:x)v=gain*v;}
bool referenceWet(Block& x,c::CompWetState& s,c::CompNeuralBackendContext& b,const Schedule& schedule,Trace& trace){
    if(!c::updateCompConditionWithBackend(s.compression,s.neural,b)||!c::processCompNeuralWithBackend(x.data(),x.data(),s.neural,b))return false;
    if(!c::processCompBiquadWithBackend(x.data(),s.highpass,b))return false;
    scale(x,s.highpassScale);scale(x,s.highpassAfterScale);
    if(!c::processCompBiquadWithBackend(x.data(),s.upperShelf,b))return false;
    scale(x,s.upperScale);if(!c::processCompGainWithBackend(x.data(),s.upperLevel,b))return false;
    if(!c::processCompBiquadWithBackend(x.data(),s.lowerShelf,b))return false;
    scale(x,s.lowerScale);if(!c::processCompGainWithBackend(x.data(),s.lowerLevel,b))return false;
    auto dry=x;
    if(!c::processCompBiquadWithBackend(x.data(),s.lowpass,b))return false;
    scale(x,s.lowpassScale);scale(x,s.lowpassAfterScale);
    d::processRingDelayBlock32(dry.data(),s.eqAlignment);
    if(!c::processCompGainWithBackend(dry.data(),s.dryFade,b)||!c::processCompGainWithBackend(x.data(),s.filteredFade,b))return false;
    for(unsigned i=0;i<32;++i)x[i]=dry[i]+x[i];
    if(schedule.eq){
        if(schedule.eqRoute==Route::eqFiltered){s.eqBypassCurrent=0;s.eqBypassPending=0;if(!target(s.filteredFade,s.eqFadeTiming,x,b,trace))return false;}
        else{s.eqBypassCurrent=s.eqBypassRequested;s.eqBypassPending=0;if(!target(s.dryFade,s.eqFadeTiming,x,b,trace))return false;}
    }
    trace.reachedTone=true;
    if(!c::processCompToneWithBackend(x.data(),x.data(),s.tone,b))return false;
    scale(x,s.fixedLevel);return true;
}
bool referenceMono(Block& x,c::CompMonoState& s,c::CompNeuralBackendContext& b,const Schedule& schedule,Trace& trace){
    std::array<Block,2> paths{{x,x}};
    d::processRingDelayBlock32(paths[s.alignmentPath].data(),s.alignment);
    if(s.currentPath==0){
        if(!c::processCompGainWithBackend(paths[0].data(),s.bypassMagnitude,b)||!c::processCompGainWithBackend(paths[0].data(),s.bypassPolarity,b))return false;
    }
    if(s.currentPath==1){
        auto dry=paths[1];d::processRingDelayBlock32(dry.data(),s.blendAlignment);scale(paths[1],s.wetInputLevel);
        if(!referenceWet(paths[1],s.wet,b,schedule,trace))return false;
        if(!c::processCompGainWithBackend(dry.data(),s.blendDry,b)||!c::processCompGainWithBackend(paths[1].data(),s.blendWet,b))return false;
        for(unsigned i=0;i<32;++i)paths[1][i]=dry[i]+paths[1][i];
    }
    if(!c::processCompGainWithBackend(paths[0].data(),s.bypassFade,b)||!c::processCompGainWithBackend(paths[1].data(),s.compressedFade,b))return false;
    for(unsigned i=0;i<32;++i)x[i]=paths[0][i]+paths[1][i];trace.monoPublished=true;
    if(schedule.mono){
        if(schedule.monoRoute==Route::monoCompressed){s.currentPath=1;s.pending=0;if(!target(s.compressedFade,s.fadeTiming,x,b,trace))return false;}
        else{s.currentPath=0;s.pending=0;if(!target(s.bypassFade,s.fadeTiming,x,b,trace))return false;}
    }
    return true;
}
bool process(Block& x,c::CompMonoState& s,c::CompNeuralBackendContext& b,bool wetOnly){
    return wetOnly?c::processCompWetBlock32(x.data(),s.wet,b):c::processCompMonoAudioBlock32(x.data(),s,b);
}
void composedCases(){
    for(auto r:routes)for(auto mode:{Mode::updated,Mode::unchanged,Mode::rejected})for(unsigned pending:{0u,1u})for(bool wetOnly:{false,true}){
        if(wetOnly&&!isEq(r))continue;
        Box<c::CompMonoState> actual;Box<c::CompNeuralBackendContext> context;prepare(actual.object,context.object);fixture(actual.object,r,mode,pending,true);
        auto expected=actual.object;auto referenceContext=context.object;const auto start=actual.object;const auto oldTiming=image(timing(actual.object,r));
        const unsigned blocks=mode==Mode::rejected?1u:2u;
        for(unsigned block=0;block<blocks;++block){
            Box<Block> x;x.object=audio(block);auto wanted=x.object;Trace trace;const auto schedule=block==0?event(r):Schedule{};
            const bool expectedOk=call([&]{return wetOnly?referenceWet(wanted,expected.wet,referenceContext,schedule,trace):referenceMono(wanted,expected,referenceContext,schedule,trace);});
            const bool ok=call([&]{return process(x.object,actual.object,context.object,wetOnly);});
            check(ok==expectedOk&&ok==(mode!=Mode::rejected),"rearm route status differs from fixed composition program");
            check(image(x.object)==image(wanted),"rearm audio prefix/final bytes differ from composition");
            check(image(actual.object)==image(expected),"rearm complete state mapping/order differs from composition");
            check(image(context.object)==image(referenceContext),"rearm context support differs");
            flags(actual.object,r);unused(actual.object,start);check(image(timing(actual.object,r))==oldTiming,"rearm changed shared timing");
            check(trace.events==(block==0?1u:0u),"reference program did not retain planned event count");
            if(block==0){
                const auto wantedStatus=mode==Mode::updated?Update::updated:mode==Mode::unchanged?Update::unchanged:Update::rejected;
                check(trace.status[0]==wantedStatus,"fixed helper status fixture is not discriminated");
                check(word(destination(actual.object,r).current)==word(trace.before[0].current),"rearm advanced current after audio");
                if(mode==Mode::updated)check(word(destination(actual.object,r).target)==word(1.f)&&image(trace.before[0])!=image(trace.after[0]),"updated rearm failed to publish target/count");
                else check(image(trace.before[0])==image(trace.after[0]),"unchanged/rejected helper changed destination triple");
                if(mode==Mode::rejected){
                    check(!context.object.supported,"rejected helper did not invalidate existing context");
                    if(isEq(r))check(!trace.reachedTone&&!trace.monoPublished,"EQ rejection crossed later Tone/mono publication");
                    else check(trace.monoPublished,"mono rejection lost already published audio prefix");
                }
            }
            canaries(x);canaries(actual);canaries(context);
        }
        if(mode==Mode::rejected){
            // Repair only the test-owned poison. This alone cannot recover the
            // existing rejected backend; explicit prepare is the boundary.
            timing(actual.object,r)={48000.f,50.f};const auto frozen=image(actual.object);auto x=audio(2);const auto before=image(x);
            check(!call([&]{return process(x,actual.object,context.object,wetOnly);}),"repaired timing silently recovered context");
            check(image(actual.object)==frozen&&image(x)==before,"rejected context advanced on retry");
            prepare(actual.object,context.object);auto healthy=audio(3);
            check(call([&]{return c::processCompMonoAudioBlock32(healthy.data(),actual.object,context.object);}),"explicit baseline prepare did not recover compressor");
        }
    }
}
void unvisitedAndPriorCommit(){
    Box<c::CompMonoState> state;c::CompNeuralBackendContext b;prepare(state.object,b);
    state.object.pending=state.object.wet.eqBypassPending=1;
    state.object.fadeTiming={value(0x7fc51515u),value(0x7f800000u)};state.object.wet.eqFadeTiming=state.object.fadeTiming;
    auto expected=state.object;auto ref=b;const auto fade=image(state.object.fadeTiming);const auto eq=image(state.object.wet.eqFadeTiming);
    for(unsigned block=0;block<2;++block){auto x=audio(block);auto wanted=x;Trace trace;
        check(call([&]{return referenceMono(wanted,expected,ref,{},trace);}),"unvisited reference rejected");
        check(call([&]{return c::processCompMonoAudioBlock32(x.data(),state.object,b);}),"unvisited timing was eagerly validated");
        check(trace.events==0&&image(x)==image(wanted)&&image(state.object)==image(expected),"unvisited schedule changed state/audio");
        check(image(state.object.fadeTiming)==fade&&image(state.object.wet.eqFadeTiming)==eq,"unvisited timing bytes changed");
    }
    // First EQ target succeeds, then the mono target rejects. No graph-wide
    // transaction may erase the already accepted earlier target or flags.
    prepare(state.object,b);fixture(state.object,Route::eqFiltered,Mode::updated,1,false);
    state.object.currentPath=1;state.object.requestedPath=0;state.object.pending=1;state.object.compressedFade={.5f,.5f,0.f};
    state.object.bypassFade={.25f,.25f,0.f};state.object.fadeTiming={48000.f,value(0x7fc51515u)};
    expected=state.object;ref=b;auto x=audio(4);auto wanted=x;Trace trace;Schedule both;both.eq=both.mono=true;
    check(!call([&]{return referenceMono(wanted,expected,ref,both,trace);}),"combined reference should reject last target");
    check(!call([&]{return c::processCompMonoAudioBlock32(x.data(),state.object,b);}),"combined target rejection was ignored");
    check(trace.events==2&&trace.status[0]==Update::updated&&trace.status[1]==Update::rejected,"combined failure did not preserve ordered statuses");
    check(image(x)==image(wanted)&&image(state.object)==image(expected),"combined failure erased earlier state/audio prefix");
    check(word(state.object.wet.filteredFade.target)==word(1.f)&&state.object.wet.eqBypassCurrent==0&&state.object.currentPath==0,"combined failure rolled back prior commits");canaries(state);
}
void peNullAndUnsupported(){
    for(auto r:routes)for(unsigned pending:{0u,1u}){
        c::CompMonoState actual;c::CompNeuralBackendContext b;prepare(actual,b,Profile::windowsPe);fixture(actual,r,Mode::updated,pending,false);auto legacy=actual;
        for(unsigned block=0;block<2;++block){auto x=audio(block);auto wanted=x;
            check(call([&]{return c::processCompMonoAudioBlock32(x.data(),actual,b);}),"supported explicit PE path rejected");
            check(call([&]{c::processCompMonoAudioBlock32(wanted.data(),legacy);return true;}),"null PE control failed");
            check(image(x)==image(wanted)&&image(actual)==image(legacy),"PE backend/null legacy processing changed");
        }
    }
    c::CompMonoState seed;c::CompNeuralBackendContext ready;prepare(seed,ready);fixture(seed,Route::monoCompressed,Mode::updated,1,false);
    for(unsigned variant=0;variant<3;++variant){auto state=seed;auto b=ready;
        if(variant==0)b={};if(variant==1)b.profile=Profile::windowsPe;if(variant==2)b.supported=false;
        const auto before=image(state);auto x=audio(0);const auto beforeAudio=image(x);
        check(!call([&]{return c::processCompMonoAudioBlock32(x.data(),state,b);}),"unsupported backend fell back to PE");
        check(!b.supported&&image(state)==before&&image(x)==beforeAudio,"unsupported entry changed numeric state/audio");
    }
    auto state=seed;auto b=ready;auto x=audio(0);const auto before=image(state);const auto beforeAudio=image(x);
    {FpScope bad(std::uint64_t{1}<<22);check(!call([&]{return c::processCompMonoAudioBlock32(x.data(),state,b);}),"unsupported FPCR was accepted");}
    check(!b.supported&&image(state)==before&&image(x)==beforeAudio,"unsupported FPCR advanced state or fell back");
}
d::NativeSignalParameters parameters(){
    d::NativeSignalParameters p;p.compressorProfile=Profile::experimentalMacNeural;p.compressor=controls();
    p.gateEnabled=p.ampEnabled=p.cabinetEnabled=false;p.pedalsEnabled=true;p.postEffectsEnabled=false;p.reverb.active=false;
    p.drive1981.bypassed=p.protein.bypassed=true;return p;
}
void nativeFailureAndRecovery(){
    auto path=std::make_unique<d::NativeSignalPath>();const auto p=parameters();
    for(auto r:routes)for(unsigned channel:{0u,1u}){
        path->prepare(48000.f,p);check(path->compressorProfileSupported(),"Native Mac prepare rejected");auto l=audio(0);auto right=audio(0,1);
        check(call([&]{return path->processStereoBlock32(l.data(),right.data());}),"Native primer failed");
        auto& s=Native::state(*path,channel);fixture(s,r,Mode::rejected,1,false);const auto oldGain=image(destination(s,r));const auto other=image(Native::state(*path,1-channel));
        l=audio(1);right=audio(1,1);check(!call([&]{return path->processStereoBlock32(l.data(),right.data());}),"Native ignored rejected post-audio rearm");
        check(zeros(l)&&zeros(right)&&!path->compressorProfileSupported()&&!Native::backend(*path,channel).supported,"Native did not apply existing reject/zero policy");
        flags(s,r);check(image(destination(s,r))==oldGain,"Native rejected helper changed local destination");
        if(channel==0)check(image(Native::state(*path,1))==other,"Native failure advanced later compressor channel");
        else check(image(Native::state(*path,0))!=other,"Native failure erased earlier channel work");
        const auto frozen=image(s);
        check(call([&]{path->setParameters(p);return true;}),"matching snapshot call failed");
        auto changed=p;changed.sourceInitialModulation=true;
        check(call([&]{path->setParameters(changed);return true;}),"other-profile snapshot call failed");
        check(!path->compressorProfileSupported()&&image(s)==frozen&&!path->parameters().sourceInitialModulation,"snapshot/auto-prepare branch recovered rejected compressor");
        l=audio(2);right=audio(2,1);check(!call([&]{return path->processStereoBlock32(l.data(),right.data());}),"Native retry silently recovered");
        check(zeros(l)&&zeros(right)&&image(s)==frozen,"Native retry advanced rejected numeric state");
        timing(s,r)={48000.f,50.f};check(!path->compressorProfileSupported(),"test poison repair itself recovered Native");
        path->prepare(48000.f,p);l=audio(3);right=audio(3,1);
        check(path->compressorProfileSupported()&&call([&]{return path->processStereoBlock32(l.data(),right.data());}),"Native explicit prepare failed to recover baseline");
    }
    // Existing generic recovery is itself a prepare path when healthy Tape /
    // Transpose guards allow it. There is deliberately no new Comp epoch veto.
    path->prepare(48000.f,p);auto l=audio(0);auto right=audio(0,1);check(path->processStereoBlock32(l.data(),right.data()),"Native recovery primer failed");
    auto& s=Native::state(*path,0);fixture(s,Route::monoCompressed,Mode::rejected,1,false);l=audio(1);right=audio(1,1);
    check(!path->processStereoBlock32(l.data(),right.data()),"Native recovery fixture did not reject");timing(s,Route::monoCompressed)={48000.f,50.f};
    path->recoverFromNonFinite();check(path->compressorProfileSupported(),"baseline generic prepare recovery was vetoed");l=audio(2);right=audio(2,1);
    check(call([&]{return path->processStereoBlock32(l.data(),right.data());}),"baseline generic recovery did not rebuild compressor");
}
void adapterFailureAndRecovery(){
    auto adapter=std::make_unique<d::NativeAudioAdapter>();const auto p=parameters();
    for(auto r:routes)for(unsigned channel:{0u,1u}){
        check(adapter->prepare(48000.f,p),"Adapter Mac prepare rejected");auto l=audio(0);auto right=audio(0,1);
        check(call([&]{Host::quantum(*adapter,l,right);return true;}),"Adapter primer call failed");check(adapter->supported(),"Adapter primer graph rejected");
        auto& path=Host::path(*adapter);auto& s=Native::state(path,channel);fixture(s,r,Mode::rejected,1,false);
        const auto from=image(Host::from(*adapter));const auto queued=Host::queued(*adapter);const auto read=Host::readIndex(*adapter);const auto write=Host::writeIndex(*adapter);
        l=audio(1);right=audio(1,1);check(call([&]{Host::quantum(*adapter,l,right);return true;}),"Adapter rejection call failed");
        check(!adapter->supported()&&Host::rejected(*adapter)&&adapter->graphRejectedBlocks()==1&&!Native::backend(path,channel).supported,"Adapter did not latch real graph rejection");
        flags(s,r);check(image(Host::from(*adapter))==from&&Host::queued(*adapter)==queued&&Host::readIndex(*adapter)==read&&Host::writeIndex(*adapter)==write,"rejected quantum advanced From48k/FIFO");
        check(zeros(Host::internal(*adapter)[0])&&zeros(Host::internal(*adapter)[1]),"Adapter retained rejected internal audio");
        const auto frozen=image(s);check(call([&]{adapter->setParameters(p);return true;}),"Adapter pending snapshot failed");
        for(unsigned frame=0;frame<64;++frame){float outL=9.f,outR=9.f;check(call([&]{adapter->processStereoSample(.03125f,-.015625f,outL,outR);return true;}),"Adapter blocked host call failed");check(word(outL)==0u&&word(outR)==0u,"Adapter emitted queued audio after rejection");}
        check(image(s)==frozen&&image(Host::from(*adapter))==from&&Host::queued(*adapter)==queued&&adapter->graphRejectedBlocks()==1,"pending snapshot/blocked host samples advanced rejected graph");
        timing(s,r)={48000.f,50.f};check(Host::rejected(*adapter),"test-owned poison repair cleared Adapter reject");
        check(adapter->prepare(48000.f,p)&&!Host::rejected(*adapter)&&adapter->graphRejectedBlocks()==0,"declared Adapter prepare did not restore baseline");
        l=audio(2);right=audio(2,1);check(call([&]{Host::quantum(*adapter,l,right);return true;}),"Adapter recovery call failed");check(adapter->supported(),"Adapter explicit recovery failed");
    }
    // Resampling-profile change remains the existing declared Adapter prepare
    // policy. It is not made subject to a new compressor-specific latch guard.
    check(adapter->prepare(48000.f,p),"resampling recovery prepare failed");auto l=audio(0);auto right=audio(0,1);Host::quantum(*adapter,l,right);
    auto& s=Native::state(Host::path(*adapter),0);fixture(s,Route::eqFiltered,Mode::rejected,1,false);Host::quantum(*adapter,l,right);check(Host::rejected(*adapter),"resampling recovery fixture did not reject");
    timing(s,Route::eqFiltered)={48000.f,50.f};auto changed=p;changed.resamplingProfile=d::NativeResamplingProfile::macArm64;
    adapter->setParameters(changed);check(adapter->supported()&&!Host::rejected(*adapter)&&adapter->graphRejectedBlocks()==0,"baseline resampling prepare recovery was vetoed");
    check(call([&]{Host::quantum(*adapter,l,right);return true;})&&adapter->supported(),"resampling prepare rebuilt an unusable graph");
}
}
int main(){
    try{
        for(auto mode:{std::uint64_t{0},std::uint64_t{1}<<24}){
            FpScope scope(mode);composedCases();unvisitedAndPriorCommit();peNullAndUnsupported();nativeFailureAndRecovery();adapterFailureAndRecovery();check(fpcr()==mode,"test did not preserve current FPCR");
        }
        std::printf("MacCompProcessingRearmTests: %u checks passed; four conditional bindings; FPCR0/FZ1; shared-leaf composition only\n",checks);return 0;
    }catch(const std::exception& error){std::fprintf(stderr,"MacCompProcessingRearmTests failed after %u checks: %s\n",checks,error.what());return 1;}
}
