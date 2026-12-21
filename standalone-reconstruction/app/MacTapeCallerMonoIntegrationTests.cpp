// Written-only caller binding/prefix tests. Expected values are compositions
// of existing qualified helpers; no new oracle, Source runtime or PCM.
#include "NativeAudioAdapter.hpp"
#include "MacTapeStereoGainReference.hpp"
#include "timefx/tape/mac/RecoveredMacTapeProcessing.hpp"
#include "timefx/tape/mac/RecoveredMacTapeSaturationAdapter.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <stdexcept>
#include <type_traits>

namespace caller_alloc {std::atomic<std::uint64_t> news{0},deletes{0};}
void* operator new(std::size_t n){caller_alloc::news.fetch_add(1);if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void* operator new(std::size_t n,std::align_val_t a){caller_alloc::news.fetch_add(1);void* p=nullptr;if(!::posix_memalign(&p,static_cast<std::size_t>(a),n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n,std::align_val_t a){return ::operator new(n,a);}
void operator delete(void* p)noexcept{caller_alloc::deletes.fetch_add(1);std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete(void* p,std::align_val_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::align_val_t)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t,std::align_val_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t,std::align_val_t)noexcept{::operator delete(p);}

namespace reloaded::dsp::timefx::tape {
struct MacTapeIntegrationTestAccess {
    static auto& delay(RecoveredTapeDelay& p){return p.object.dsp;}
    static auto& core(RecoveredTapeDelay& p){return p.object.dsp.core;}
    static auto& arena(RecoveredTapeDelay& p){return p.arena;}
};
}
namespace reloaded::dsp {
struct NativeMacTapeIntegrationTestAccess {
    static auto& owner(NativeSignalPath& p){return *p.tapeDelay;}
    static auto& path(NativeAudioAdapter& p){return p.path;}
    static const auto& from(const NativeAudioAdapter& p,unsigned c){return p.fromInternal[c];}
    static auto queued(const NativeAudioAdapter& p){return p.queued;}
    static bool rejected(const NativeAudioAdapter& p){return p.graphRejected;}
    static void quantum(NativeAudioAdapter& p){for(auto& c:p.internal)c.fill(0.f);p.internalCount=32;p.processInternalBlock();}
};
}
namespace {
namespace d=reloaded::dsp;namespace t=d::timefx::tape;namespace m=t::mac;namespace b=m::binding;
using Block=std::array<float,32>;using Profile=t::TapeProcessingProfile;
using Access=t::MacTapeIntegrationTestAccess;using Native=d::NativeMacTapeIntegrationTestAccess;
unsigned checks=0;
void check(bool ok,const char* text){++checks;if(!ok)throw std::runtime_error(text);}
float value(std::uint32_t bits){float out;std::memcpy(&out,&bits,4);return out;}
std::uint32_t word(float x){std::uint32_t out;std::memcpy(&out,&x,4);return out;}
template<class T>auto image(const T& object){static_assert(std::is_trivially_copyable_v<T>);std::array<unsigned char,sizeof(T)> bytes;std::memcpy(bytes.data(),&object,sizeof(T));return bytes;}
std::uint64_t fpcr(){std::uint64_t out;asm volatile("mrs %0,fpcr":"=r"(out)::"memory");return out;}
void fpcr(std::uint64_t bits){asm volatile("msr fpcr,%0\nisb"::"r"(bits):"memory");}
struct FpScope {std::uint64_t saved=fpcr();explicit FpScope(std::uint64_t bits){fpcr(bits);}~FpScope(){fpcr(saved);}};
template<class F>bool call(F function){const auto n=caller_alloc::news.load(),del=caller_alloc::deletes.load(),env=fpcr();const bool ok=function();check(n==caller_alloc::news.load()&&del==caller_alloc::deletes.load(),"controlled caller/helper allocated or deleted C++ storage");check(env==fpcr(),"caller/helper changed FPCR");return ok;}
struct Audio {std::array<std::uint32_t,4> before;Block left;std::array<std::uint32_t,4> between;Block right;std::array<std::uint32_t,4> after;};
Audio audio(unsigned block){Audio result{};result.before.fill(0x13579bdfu);result.between.fill(0x55aa33ccu);result.after.fill(0x2468ace0u);for(unsigned i=0;i<32;++i){result.left[i]=float(int((i*7+block*3)%31)-15)*0x1p-9f;result.right[i]=float(int((i*11+block*5)%23)-11)*0x1p-10f;}return result;}
void canaries(const Audio& a){for(auto w:a.before)check(w==0x13579bdfu,"caller prefix canary changed");for(auto w:a.between)check(w==0x55aa33ccu,"caller middle canary changed");for(auto w:a.after)check(w==0x2468ace0u,"caller suffix canary changed");}
void prepare(t::TapeProcessingContext& context){check(t::prepareTapeProcessing(Profile::experimentalMacPrimitives,48000.f,context),"Mac context prepare rejected");}
t::TapeDelaySettings settings(){t::TapeDelaySettings s;s.active=true;s.syncMode=0;s.timeMilliseconds=32.f;return s;}
d::NativeSignalParameters parameters(){d::NativeSignalParameters p;p.tapeProcessingProfile=Profile::experimentalMacPrimitives;p.gateEnabled=p.ampEnabled=p.cabinetEnabled=p.pedalsEnabled=false;p.postEffectsEnabled=true;p.tapeDelay=settings();p.reverb.active=false;return p;}

// This is an OWN test STOP, not a production hook. Successful caller input
// bands must reach the deliberately invalid core gate and return false. Zero
// feedback/snap leaves its core state unchanged in the prefix-observation case.
void stopAtCore(t::TapeDelayState& s,bool watchCoreAdvance){
    s.core.gate.fastCoefficient=value(0x7fc07070u);
    s.core.feedback.fill(watchCoreAdvance?.0078125f:0.f);
    s.core.feedbackGain.current=watchCoreAdvance?.5f:0.f;
    s.core.feedbackGain.target=watchCoreAdvance?1.f:0.f;
    s.core.feedbackGain.remaining=watchCoreAdvance?96.f:0.f;
}
void fixture(t::TapeDelayState& s){
    s.input={48000.f,10.f,1.f,1.f,0.f};s.latency=7;s.latencyIndex=125;
    for(unsigned row=0;row<4;++row)for(unsigned i=0;i<128;++i)s.latencyRings[row][i]=float(1+row*3+i%7)*0x1p-13f;
    for(unsigned k=0;k<2;++k){
        auto& band=s.inputFilters.bands[k];band.parameters.fill(static_cast<std::uint8_t>(0x40+k));band.tail.fill(static_cast<std::uint8_t>(0x60+k));
        band.filter.sampleRate=value(0x7fc10101u+k);band.filter.frequency=value(0xff800000u);band.filter.q=value(0x7fc20202u+k);band.filter.gain=value(0x7f800000u);band.filter.type=0xface0000u+k;
        band.filter.history={k?-.015625f:.03125f,k?.0078125f:-.00390625f,value(0x7fc30303u+k),value(0xff800000u)};
        band.filter.coefficients=k?std::array<float,5>{.75f,.25f,-.125f,.125f,-.0625f}:std::array<float,5>{1.25f,-.375f,.0625f,-.25f,.125f};
        band.filter.scale=k?.5f:.75f;
        band.gain={value(0x7fc40404u+k),value(0x7f800000u),k?.75f:.625f,k?1.25f:.875f,k?96.f:128.f};
    }
    stopAtCore(s,false);
}
enum class Stage {filter1,gain1,filter0,gain0,copy,complete};
bool referenceBand(Block& audio,t::TapeSourceBand& source,t::TapeProcessingContext& context,unsigned selected,Stage& stage){
    auto& f=source.filter;const auto& c=f.coefficients;
    const m::BiquadCoefficients parameters{c[0],c[1],c[2],c[3],c[4]};m::BiquadHistory history{f.history[0],f.history[1]};
    stage=selected?Stage::filter1:Stage::filter0;
    if(!m::biquadBlock32({audio.data(),32},{&parameters,&history})){t::rejectTapeProcessing(context);return false;}
    f.history[0]=history.z1;f.history[1]=history.z2;
    for(float& sample:audio)sample=f.scale*sample;
    stage=selected?Stage::gain1:Stage::gain0;
    return b::processSourceGain32(audio.data(),source.gain,context);
}
// The upstream stereo Mac gain (OWN A64 clones)/latency exchange is reproduced
// to locate the new seam. Numerical band references call accepted leaves.
// reverse is a fixed wrong-order discriminator, never an alternative backend.
bool prefix(Audio& a,t::TapeDelayState& s,t::TapeProcessingContext& context,Stage& stage,bool reverse=false){
    Block originalL=a.left,originalR=a.right,delayedL,delayedR;
    tape_gain_test::stereo(a.left.data(),a.right.data(),s.input);delayedL=a.left;delayedR=a.right;
    for(unsigned i=0;i<32;++i){const auto write=s.latencyIndex,read=(write-static_cast<std::uint32_t>(s.latency))&127u;
        s.latencyRings[2][write]=originalL[i];s.latencyRings[3][write]=originalR[i];s.latencyRings[0][write]=delayedL[i];s.latencyRings[1][write]=delayedR[i];
        originalL[i]=s.latencyRings[2][read];originalR[i]=s.latencyRings[3][read];delayedL[i]=s.latencyRings[0][read];delayedR[i]=s.latencyRings[1][read];s.latencyIndex=(write+1u)&127u;
    }
    if(!m::downmixBlock32({a.left.data(),32},{a.left.data(),32},{a.right.data(),32})){t::rejectTapeProcessing(context);return false;}
    for(unsigned order=0;order<2;++order){const unsigned selected=reverse?order:1-order;if(!referenceBand(a.left,s.inputFilters.bands[selected],context,selected,stage))return false;}
    stage=Stage::copy;a.right=a.left;stage=Stage::complete;return true;
}
void preserved(const t::TapeSourceBand& now,const t::TapeSourceBand& before){
    check(now.parameters==before.parameters&&now.tail==before.tail,"band parameter/tail bytes changed");
    check(image(now.filter.coefficients)==image(before.filter.coefficients)&&word(now.filter.scale)==word(before.filter.scale),"band coefficient/scale changed");
    check(word(now.filter.history[2])==word(before.filter.history[2])&&word(now.filter.history[3])==word(before.filter.history[3]),"unused filter histories consumed or written");
    check(word(now.filter.sampleRate)==word(before.filter.sampleRate)&&word(now.filter.frequency)==word(before.filter.frequency)&&word(now.filter.q)==word(before.filter.q)&&word(now.filter.gain)==word(before.filter.gain)&&now.filter.type==before.filter.type,"unused filter metadata changed");
    check(word(now.gain.sampleRate)==word(before.gain.sampleRate)&&word(now.gain.milliseconds)==word(before.gain.milliseconds)&&word(now.gain.target)==word(before.gain.target),"unused gain timing or target changed");
}
void suppliedHistoryAndOrder(){
    auto owner=std::make_unique<t::RecoveredTapeDelay>();check(owner->prepare(48000,settings(),Profile::experimentalMacPrimitives),"fixture owner prepare rejected");
    auto& s=Access::delay(*owner);fixture(s);auto expected=s;const auto controls=s.inputFilters;const auto core=image(s.core);const auto arena=image(Access::arena(*owner));
    for(unsigned block=0;block<2;++block){
        auto actual=audio(block);auto wanted=actual;auto wrong=actual;auto wrongState=expected;
        t::TapeProcessingContext referenceContext;prepare(referenceContext);t::TapeProcessingContext wrongContext;prepare(wrongContext);Stage stage=Stage::complete,wrongStage=Stage::complete;
        check(call([&]{return prefix(wanted,expected,referenceContext,stage);})&&stage==Stage::complete,"reference input bands rejected supplied fields");
        check(call([&]{return prefix(wrong,wrongState,wrongContext,wrongStage,true);}),"wrong-order witness rejected");
        check(image(wanted.left)!=image(wrong.left),"fixture cannot discriminate band1->0 from band0->1");
        t::TapeProcessingContext actualContext;prepare(actualContext);
        // Each observation is a separate explicitly prepared metadata epoch.
        // Input-band numerical histories are intentionally carried between them.
        check(!call([&]{return t::processTapeDelayBlock32(actual.left.data(),actual.right.data(),s,Access::arena(*owner),actualContext);}),"test core-gate STOP was not propagated");
        check(actualContext.requiresPrepare&&!actualContext.valid,"expected core STOP did not latch");
        check(image(actual.left)==image(wanted.left)&&image(actual.right)==image(wanted.right),"real caller did not publish both mono bands before core");
        check(image(s)==image(expected)&&image(s.core)==core&&image(Access::arena(*owner))==arena,"caller prefix touched core/tone/later state or mapped fields incorrectly");
        for(unsigned k=0;k<2;++k){preserved(s.inputFilters.bands[k],controls.bands[k]);
            const float remaining=(k?96.f:128.f)-32.f*float(block+1);
            check(word(s.inputFilters.bands[k].gain.remaining)==word(remaining),"mono gain did not advance exactly once per band/block");
        }
        canaries(actual);canaries(wanted);canaries(wrong);
    }
}
struct Failure {unsigned selected;bool gain;};
Stage failureStage(Failure f){return f.selected?(f.gain?Stage::gain1:Stage::filter1):(f.gain?Stage::gain0:Stage::filter0);}
struct Poison {float* field;float saved;void restore(){std::memcpy(field,&saved,4);}};
Poison poison(t::TapeDelayState& state,Failure f){auto& band=state.inputFilters.bands[f.selected];float* field=f.gain?&band.gain.remaining:&band.filter.coefficients[2];Poison p{field,*field};*field=value(0x7fc55555u);return p;}
void failurePrefixes(){
    for(auto f:{Failure{1,false},Failure{1,true},Failure{0,false},Failure{0,true}}){
        auto owner=std::make_unique<t::RecoveredTapeDelay>();check(owner->prepare(48000,settings(),Profile::experimentalMacPrimitives),"failure owner prepare rejected");auto& s=Access::delay(*owner);fixture(s);stopAtCore(s,true);auto injection=poison(s,f);
        const auto before=s;auto expected=s;auto actual=audio(4);const auto beforeRight=image(actual.right);auto wanted=actual;
        t::TapeProcessingContext ref;prepare(ref);Stage stage=Stage::complete;
        check(!call([&]{return prefix(wanted,expected,ref,stage);})&&stage==failureStage(f),"named band filter/gain failure was not reached");
        t::TapeProcessingContext context;prepare(context);const auto core=image(s.core);const auto arena=image(Access::arena(*owner));
        check(!call([&]{return t::processTapeDelayBlock32(actual.left.data(),actual.right.data(),s,Access::arena(*owner),context);}),"caller swallowed input-band false");
        check(context.requiresPrepare&&!context.valid,"input-band false did not latch");
        check(image(s)==image(expected)&&image(actual.left)==image(wanted.left)&&image(actual.right)==image(wanted.right),"input-band failure prefix differs");
        check(image(actual.right)==beforeRight&&image(actual.left)!=image(actual.right),"failed caller performed L->R copy or fixture lost asymmetric witness");
        check(image(s.core)==core&&image(Access::arena(*owner))==arena,"input-band failure advanced feedback/core state");
        if(f.selected==1)check(image(s.inputFilters.bands[0])==image(before.inputFilters.bands[0]),"first-band failure visited band0");
        else check(word(s.inputFilters.bands[1].gain.remaining)==word(before.inputFilters.bands[1].gain.remaining-32.f),"band0 failure lost completed band1 gain");
        const auto& failed=s.inputFilters.bands[f.selected];const auto& original=before.inputFilters.bands[f.selected];
        if(f.gain){check(image(failed.gain)==image(original.gain),"failed gain published its state");check(word(failed.filter.history[0])!=word(original.filter.history[0])||word(failed.filter.history[1])!=word(original.filter.history[1]),"gain failure did not retain Biquad prefix");}
        else check(image(failed.filter.history)==image(original.filter.history)&&image(failed.gain)==image(original.gain),"failed filter published history or visited gain");
        injection.restore();const auto repaired=image(s);const auto frozenAudio=image(actual);
        check(!call([&]{return t::processTapeDelayBlock32(actual.left.data(),actual.right.data(),s,Access::arena(*owner),context);}),"poison repair cleared metadata epoch");
        check(image(s)==repaired&&image(actual)==frozenAudio&&context.requiresPrepare,"latched caller changed repaired owner/audio");
        canaries(actual);canaries(wanted);
    }
}
void armCoreEntryWitness(t::TapeDelayState& state){state.core.feedback.fill(.0078125f);state.core.feedbackGain.current=.5f;state.core.feedbackGain.target=1.f;state.core.feedbackGain.remaining=96.f;}
void nativeAndAdapterEpoch(){
    const auto p=parameters();
    for(auto f:{Failure{1,false},Failure{1,true},Failure{0,false},Failure{0,true}}){
        auto path=std::make_unique<d::NativeSignalPath>();path->prepare(48000,p);Block left{},right{};
        check(call([&]{return path->processStereoBlock32(left.data(),right.data());}),"initial Native quantum rejected");
        auto& owner=Native::owner(*path);auto& state=Access::delay(owner);armCoreEntryWitness(state);auto injection=poison(state,f);const auto core=image(state.core);const auto arena=image(Access::arena(owner));
        check(!call([&]{return path->processStereoBlock32(left.data(),right.data());}),"Native swallowed caller mono false");
        check(path->tapeRequiresExplicitPrepare()&&image(state.core)==core&&image(Access::arena(owner))==arena,"Native advanced core or lost caller epoch");
        const auto frozen=image(owner.state());path->setParameters(p);path->recoverFromNonFinite();check(path->tapeRequiresExplicitPrepare()&&image(owner.state())==frozen,"snapshot/recovery cleared caller latch");
        // Repair only this test's injected used field, before declared prepare.
        injection.restore();check(path->tapeRequiresExplicitPrepare(),"repair alone cleared Native caller epoch");
        path->prepare(48000,p);check(!path->tapeRequiresExplicitPrepare()&&call([&]{return path->processStereoBlock32(left.data(),right.data());}),"declared Native prepare failed after test-poison repair");
        auto adapter=std::make_unique<d::NativeAudioAdapter>();check(adapter->prepare(48000,p),"Adapter prepare rejected");Native::quantum(*adapter);auto& ap=Native::path(*adapter);auto& ad=Access::delay(Native::owner(ap));armCoreEntryWitness(ad);auto adapterPoison=poison(ad,f);
        const auto acore=image(ad.core);const auto from0=image(Native::from(*adapter,0)),from1=image(Native::from(*adapter,1));const auto queued=Native::queued(*adapter);
        call([&]{Native::quantum(*adapter);return true;});
        check(Native::rejected(*adapter)&&adapter->graphRejectedBlocks()==1&&ap.tapeRequiresExplicitPrepare(),"Adapter lost caller mono rejection");
        check(image(ad.core)==acore&&image(Native::from(*adapter,0))==from0&&image(Native::from(*adapter,1))==from1&&Native::queued(*adapter)==queued,"rejected caller quantum reached core/resampler/FIFO");
        adapter->setParameters(p);check(Native::rejected(*adapter)&&ap.tapeRequiresExplicitPrepare(),"Adapter snapshot cleared caller epoch");
        adapterPoison.restore();check(ap.tapeRequiresExplicitPrepare(),"Adapter repair cleared epoch");
        check(adapter->prepare(48000,p)&&!ap.tapeRequiresExplicitPrepare(),"declared Adapter prepare failed after test-poison repair");
        Native::quantum(*adapter);check(!Native::rejected(*adapter),"repaired Adapter did not resume");
    }
}
}
int main(){try{for(auto mode:{std::uint64_t{0},std::uint64_t{1}<<24}){FpScope inherited(mode);suppliedHistoryAndOrder();failurePrefixes();nativeAndAdapterEpoch();}std::printf("%u Tape caller mono binding/prefix/epoch checks; expected core STOP, no new oracle/PCM\n",checks);return 0;}catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
