// Written-only binding/epoch tests. Numerical expectations are the separately
// accepted leaves, not a new oracle, native default or captured PCM.
#include "NativeAudioAdapter.hpp"
#include "timefx/tape/mac/RecoveredMacTapeSaturationAdapter.hpp"
#include "timefx/tape/mac/RecoveredMacTapeOuter.hpp"
#include "amps/mac/RecoveredMacMonoGain.hpp"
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

namespace outer_alloc {std::atomic<std::uint64_t> news{0},deletes{0};}
void* operator new(std::size_t n){outer_alloc::news.fetch_add(1);if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void* operator new(std::size_t n,std::align_val_t a){outer_alloc::news.fetch_add(1);void* p=nullptr;if(!::posix_memalign(&p,static_cast<std::size_t>(a),n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n,std::align_val_t a){return ::operator new(n,a);}
void operator delete(void* p)noexcept{outer_alloc::deletes.fetch_add(1);std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete(void* p,std::align_val_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::align_val_t)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t,std::align_val_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t,std::align_val_t)noexcept{::operator delete(p);}

namespace reloaded::dsp::timefx::tape {
struct MacTapeIntegrationTestAccess {
    static auto& core(RecoveredTapeDelay& owner){return owner.object.dsp.core;}
    static auto& arena(RecoveredTapeDelay& owner){return owner.arena;}
};
}
namespace reloaded::dsp {
struct NativeMacTapeIntegrationTestAccess {
    static auto& owner(NativeSignalPath& path){return *path.tapeDelay;}
    static auto& path(NativeAudioAdapter& adapter){return adapter.path;}
    static const auto& from(const NativeAudioAdapter& adapter,unsigned channel){return adapter.fromInternal[channel];}
    static auto queued(const NativeAudioAdapter& adapter){return adapter.queued;}
    static bool rejected(const NativeAudioAdapter& adapter){return adapter.graphRejected;}
    static void quantum(NativeAudioAdapter& adapter){for(auto& channel:adapter.internal)channel.fill(0.f);adapter.internalCount=32;adapter.processInternalBlock();}
};
}

namespace {
namespace d=reloaded::dsp;namespace t=d::timefx::tape;namespace m=t::mac;
namespace b=m::binding;namespace o=m::outer;
using Block=o::Block32;using Profile=t::TapeProcessingProfile;
using Access=t::MacTapeIntegrationTestAccess;using Native=d::NativeMacTapeIntegrationTestAccess;
#include "../dsp/timefx/tape/RecoveredTapeSaturationLiterals.inc"
unsigned checks=0;
void check(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
float value(std::uint32_t bits){float result;std::memcpy(&result,&bits,4);return result;}
std::uint32_t word(float x){std::uint32_t result;std::memcpy(&result,&x,4);return result;}
template<class T>auto image(const T& object){static_assert(std::is_trivially_copyable_v<T>);std::array<unsigned char,sizeof(T)> bytes;std::memcpy(bytes.data(),&object,sizeof(T));return bytes;}
std::uint64_t fpcr(){std::uint64_t result;asm volatile("mrs %0,fpcr":"=r"(result)::"memory");return result;}
void fpcr(std::uint64_t bits){asm volatile("msr fpcr,%0\nisb"::"r"(bits):"memory");}
struct FpScope {std::uint64_t saved=fpcr();explicit FpScope(std::uint64_t bits){fpcr(bits);}~FpScope(){fpcr(saved);}};
template<class F>bool call(F function){const auto n=outer_alloc::news.load(),del=outer_alloc::deletes.load(),env=fpcr();const bool result=function();check(n==outer_alloc::news.load()&&del==outer_alloc::deletes.load(),"controlled processing allocated/deleted C++ storage");check(env==fpcr(),"processing changed caller FPCR");return result;}
template<class T>struct Guarded {std::array<std::uint32_t,4> before;T object;std::array<std::uint32_t,4> after;};
template<class T>Guarded<T> guarded(){Guarded<T> result{};result.before.fill(0x13579bdfu);result.after.fill(0x2468ace0u);return result;}
template<class T>void canaries(const Guarded<T>& object){for(auto w:object.before)check(w==0x13579bdfu,"prefix canary changed");for(auto w:object.after)check(w==0x2468ace0u,"suffix canary changed");}
auto normalized(t::TapeSaturationState state){state.arenaVector.fill(nullptr);state.weights.fill(nullptr);state.biases=nullptr;state.states.fill(nullptr);return image(state);}
void same(const t::TapeSaturationState& actual,const t::TapeSaturationState& expected){check(normalized(actual)==normalized(expected),"supplied saturation state differs from leaf composition");}
void prepare(t::TapeProcessingContext& context){check(t::prepareTapeProcessing(Profile::experimentalMacPrimitives,48000.f,context),"Mac context prepare rejected");}
void fill(Block& audio,unsigned block){for(unsigned j=0;j<32;++j)audio[j]=float(int((j*7+block*11)%31)-15)*0x1p-11f;}
void fixture(t::TapeSaturationState& state,t::TapeSaturationArena& arena){
    t::resetTapeSaturation(state,arena);t::loadRecoveredTapeSaturationWeights(arena);
    state.dirty=0x31410000u;state.startupBlocks=15;state.parameters.fill(0x5a);state.followerController.fill(0x69);
    state.inputGain=.5f;state.outputGain=.75f;state.drive=1.375f;state.previousDrive=.875f;state.smoothing=.0625f;
    state.dcTarget=.00390625f;state.dcCurrent=-.0078125f;
    state.dcFilter={.015625f,-.03125f,value(0x7fc12345u),.75f,-.25f,.125f};
    state.wet={48000.f,10.f,.625f,.875f,96.f};state.dry={48000.f,10.f,.375f,.25f,128.f};
    state.follower.envelope=.0625f;state.follower.last=value(0x7fc24680u);
    state.follower.attackCoefficient=.25f;state.follower.releaseCoefficient=.5f;
    for(unsigned stage=0;stage<2;++stage)for(unsigned lane=0;lane<4;++lane){
        arena.values[484+8*stage+lane]=float(1+stage*4+lane)*.015625f;
        arena.values[468+8*stage+lane]=-float(1+stage*4+lane)*.03125f;
    }
}
void gain(Block& audio,t::SourceGain20& source){
    d::GainState state{source.current,source.target,source.remaining};
    d::amps::mac::processMonoGainBlock32(audio.data(),state);
    source.current=state.current;source.remaining=state.remainingSamples;
}
enum class Stage {drive,network,dc,filter,wet,dry,follower,complete};
// Explicit semantic binding reference over already accepted numerical leaves.
// Clean/startup15 (unsigned Source count>14) isolates these bindings; dirty/startup
// coverage remains strict in the updated existing MacTapeNeuralBodyTests.
bool compose(Block& audio,t::TapeSaturationState& s,t::TapeSaturationArena& arena,Stage& stage){
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    stage=Stage::drive;o::DriveResult drive;
    if(!o::drive32({s.drive,s.smoothing,s.previousDrive},drive))return false;
    s.previousDrive=drive.current;
    m::NetworkInputs32 input{};input.D=drive.scaled;Block dry;
    for(unsigned j=0;j<32;++j){audio[j]=s.inputGain*audio[j];dry[j]=audio[j];input.X[j]=C145ce1900*audio[j];}
    stage=Stage::network;const auto model=b::gatherModel(arena);auto state=b::gatherState(arena);Block rendered;
    if(!m::processNetwork32(model,input,rendered,state))return false;
    b::scatterState(state,arena);audio=rendered;
    stage=Stage::dc;o::DcResult dc;
    if(!o::dc32({{s.dcTarget,s.smoothing,s.dcCurrent},audio},dc))return false;
    audio=dc.audio;s.dcCurrent=dc.current;
    stage=Stage::filter;o::FilterResult filter;
    if(!o::filter32({s.dcFilter[3],s.dcFilter[4],s.dcFilter[5],s.dcFilter[0],s.dcFilter[1],audio},filter))return false;
    audio=filter.audio;s.dcFilter[0]=filter.h0;s.dcFilter[1]=filter.h1;
    for(float& sample:audio)sample=C145ce1720*sample;
    stage=Stage::wet;gain(audio,s.wet);stage=Stage::dry;gain(dry,s.dry);
    float peak=0;for(unsigned j=0;j<32;++j){audio[j]=dry[j]+audio[j];peak=std::fmax(std::fabs(audio[j]),peak);}
    const float absolute=std::fabs(peak);
    const float selected=absolute<=s.follower.envelope?s.follower.releaseCoefficient:s.follower.attackCoefficient;
    stage=Stage::follower;o::FollowerResult follower;
    if(!o::followerTail({absolute,selected,s.follower.envelope},follower))return false;
    s.follower.envelope=follower.envelope;s.follower.last=follower.last;
    for(float& sample:audio)sample=s.outputGain*sample;
    stage=Stage::complete;return true;
}
void untouched(const t::TapeSaturationState& after,const t::TapeSaturationState& before){
    check(after.parameters==before.parameters&&after.followerController==before.followerController,"opaque control arrays changed");
    check(after.dirty==before.dirty&&after.startupBlocks==before.startupBlocks,"clean fixture changed dirty/startup");
    check(word(after.drive)==word(before.drive)&&word(after.smoothing)==word(before.smoothing)&&word(after.dcTarget)==word(before.dcTarget),"supplied targets changed");
    check(word(after.dcFilter[2])==word(before.dcFilter[2]),"unused dcFilter[2] was changed");
    for(unsigned k:{3u,4u,5u})check(word(after.dcFilter[k])==word(before.dcFilter[k]),"filter coefficient changed");
    check(word(after.follower.attackCoefficient)==word(before.follower.attackCoefficient)&&word(after.follower.releaseCoefficient)==word(before.follower.releaseCoefficient),"selected/unselected coefficients changed");
    check(word(after.follower.rate)==word(before.follower.rate)&&word(after.follower.attackMilliseconds)==word(before.follower.attackMilliseconds)&&word(after.follower.releaseMilliseconds)==word(before.follower.releaseMilliseconds),"follower producer fields changed");
}
void suppliedTwoBlocks(){
    for(unsigned mode=0;mode<3;++mode){
        auto s=guarded<t::TapeSaturationState>();auto arena=guarded<t::TapeSaturationArena>();auto audio=guarded<Block>();
        fixture(s.object,arena.object);
        if(mode==1){s.object.follower.envelope=0x1p80f;s.object.follower.attackCoefficient=value(0x7fc11111u);}
        if(mode==2){s.object.follower.envelope=-0x1p80f;s.object.follower.releaseCoefficient=value(0x7fc22222u);}
        auto expected=s.object;auto expectedArena=arena.object;t::bindTapeSaturationStorage(expected,expectedArena);
        const auto controls=s.object;t::TapeProcessingContext context;prepare(context);
        for(unsigned block=0;block<2;++block){
            fill(audio.object,block);auto expectedAudio=audio.object;const auto prior=s.object;
            Stage stage=Stage::drive;
            check(call([&]{return compose(expectedAudio,expected,expectedArena,stage);})&&stage==Stage::complete,"accepted-leaf composition rejected supplied fixture");
            check(call([&]{return t::processTapeMacSaturationBlock32(audio.object.data(),s.object,arena.object,context);}),"real four-binding body rejected supplied fixture");
            check(image(audio.object)==image(expectedAudio)&&image(arena.object)==image(expectedArena),"supplied audio/arena mapping differs");
            same(s.object,expected);untouched(s.object,controls);
            check(word(s.object.follower.last)==word(s.object.follower.envelope),"prior-last poison consumed or published incorrectly");
            if(block==0){
                check(word(expected.previousDrive)!=word(prior.previousDrive)&&word(expected.dcCurrent)!=word(prior.dcCurrent),"fixture lacks drive/DC history witness");
                check(word(expected.dcFilter[0])!=word(prior.dcFilter[0])||word(expected.dcFilter[1])!=word(prior.dcFilter[1]),"fixture lacks filter history witness");
                check(word(expected.follower.envelope)!=word(prior.follower.envelope),"fixture lacks follower witness");
            }
            check(context.valid&&!context.requiresPrepare,"finite binding rejected epoch");
            canaries(s);canaries(arena);canaries(audio);
        }
    }
}
enum class Failure {drive,dc,filter,follower};
Stage expectedStage(Failure failure){switch(failure){case Failure::drive:return Stage::drive;case Failure::dc:return Stage::dc;case Failure::filter:return Stage::filter;case Failure::follower:return Stage::follower;}return Stage::complete;}
struct Poison {float* field;float saved;void restore(){std::memcpy(field,&saved,4);}};
Poison poison(t::TapeSaturationState& state,Failure failure){
    float* field=nullptr;
    switch(failure){
    case Failure::drive:field=&state.previousDrive;break;
    case Failure::dc:field=&state.dcTarget;break;
    case Failure::filter:field=&state.dcFilter[4];break;
    case Failure::follower:state.follower.envelope=-0x1p80f;field=&state.follower.attackCoefficient;break;
    }
    Poison result{field,*field};*field=value(0x7fc55555u);return result;
}
void localFailurePrefixes(){
    for(auto failure:{Failure::drive,Failure::dc,Failure::filter,Failure::follower}){
        auto s=guarded<t::TapeSaturationState>();auto arena=guarded<t::TapeSaturationArena>();auto audio=guarded<Block>();
        fixture(s.object,arena.object);const auto injected=poison(s.object,failure);(void)injected;
        const auto before=s.object;const auto arenaBefore=image(arena.object);fill(audio.object,3);const auto audioBefore=image(audio.object);
        auto expected=s.object;auto expectedArena=arena.object;t::bindTapeSaturationStorage(expected,expectedArena);auto expectedAudio=audio.object;
        Stage stage=Stage::complete;check(!call([&]{return compose(expectedAudio,expected,expectedArena,stage);})&&stage==expectedStage(failure),"failure fixture did not reach the named leaf");
        t::TapeProcessingContext context;prepare(context);
        check(!call([&]{return t::processTapeMacSaturationBlock32(audio.object.data(),s.object,arena.object,context);}),"outer leaf false was swallowed");
        check(!context.valid&&context.requiresPrepare,"outer leaf false did not latch");
        same(s.object,expected);check(image(arena.object)==image(expectedArena)&&image(audio.object)==image(expectedAudio),"failed leaf published or continued beyond its local prefix");
        if(failure==Failure::drive)check(normalized(s.object)==normalized(before)&&image(arena.object)==arenaBefore&&image(audio.object)==audioBefore,"drive failure changed numerical prefix");
        else{
            check(word(s.object.previousDrive)!=word(before.previousDrive),"later failure did not retain successful drive prefix");
            check(image(arena.object)!=arenaBefore,"later failure did not retain successful NN prefix");
        }
        if(failure==Failure::dc||failure==Failure::filter){
            check(image(s.object.wet)==image(before.wet)&&image(s.object.dry)==image(before.dry)&&image(s.object.follower)==image(before.follower),"DC/filter failure continued to gains/follower");
            check(word(s.object.dcFilter[0])==word(before.dcFilter[0])&&word(s.object.dcFilter[1])==word(before.dcFilter[1]),"failed/unreached filter changed history");
        }
        if(failure==Failure::filter)check(word(s.object.dcCurrent)!=word(before.dcCurrent),"filter failure lost committed DC prefix");
        if(failure==Failure::follower){
            check(word(s.object.wet.remaining)==word(before.wet.remaining-32.f)&&word(s.object.dry.remaining)==word(before.dry.remaining-32.f),"follower failure did not retain both gain calls");
            check(image(s.object.follower)==image(before.follower),"failed follower changed either published field");
            bool outputScaleDistinguishes=false;for(float sample:expectedAudio)outputScaleDistinguishes|=word(sample)!=word(sample*before.outputGain);
            check(outputScaleDistinguishes,"follower fixture cannot detect forbidden output-gain continuation");
        }
        const auto frozen=image(s.object);const auto a=image(arena.object);const auto x=image(audio.object);
        check(!call([&]{return t::processTapeMacSaturationBlock32(audio.object.data(),s.object,arena.object,context);}),"latched body continued");
        check(image(s.object)==frozen&&image(arena.object)==a&&image(audio.object)==x,"latched body changed its prefix");
        canaries(s);canaries(arena);canaries(audio);
    }
}
t::TapeDelaySettings settings(){t::TapeDelaySettings result;result.active=true;result.syncMode=0;result.timeMilliseconds=32.f;return result;}
d::NativeSignalParameters parameters(){d::NativeSignalParameters result;result.tapeProcessingProfile=Profile::experimentalMacPrimitives;result.gateEnabled=result.ampEnabled=result.cabinetEnabled=result.pedalsEnabled=false;result.postEffectsEnabled=true;result.tapeDelay=settings();result.reverb.active=false;return result;}
void actualLatches(){
    const auto p=parameters();
    for(auto failure:{Failure::drive,Failure::dc,Failure::filter,Failure::follower}){
        Block left{},right{};auto path=std::make_unique<d::NativeSignalPath>();path->prepare(48000,p);
        check(call([&]{return path->processStereoBlock32(left.data(),right.data());}),"initial Native block rejected");
        auto& owner=Native::owner(*path);auto& core=Access::core(owner);auto injected=poison(core.saturation,failure);
        const auto cursor=core.ring.writeIndex;const auto bands=image(core.filters);
        check(!call([&]{return path->processStereoBlock32(left.data(),right.data());}),"Native swallowed outer rejection");
        check(path->tapeRequiresExplicitPrepare()&&core.ring.writeIndex==cursor&&image(core.filters)==bands,"outer rejection continued bands/ring or lost Native latch");
        const auto frozen=image(owner.state());const auto arena=image(owner.saturationArena());
        path->setParameters(p);path->recoverFromNonFinite();
        check(path->tapeRequiresExplicitPrepare()&&image(owner.state())==frozen&&image(owner.saturationArena())==arena,"ordinary snapshot/recovery cleared outer epoch or changed owner");
        // Repair only this test's injected used-field poison. A warm prepare
        // is not asserted to sanitize arbitrary numerical owner corruption.
        injected.restore();check(path->tapeRequiresExplicitPrepare(),"repair itself cleared the latch");
        path->prepare(48000,p);check(!path->tapeRequiresExplicitPrepare()&&call([&]{return path->processStereoBlock32(left.data(),right.data());}),"declared Native prepare failed after test poison repair");
        auto adapter=std::make_unique<d::NativeAudioAdapter>();check(adapter->prepare(48000,p),"initial Adapter prepare rejected");
        Native::quantum(*adapter);auto& ap=Native::path(*adapter);auto& ao=Native::owner(ap);
        auto adapterPoison=poison(Access::core(ao).saturation,failure);
        const auto from0=image(Native::from(*adapter,0)),from1=image(Native::from(*adapter,1));const auto queued=Native::queued(*adapter);
        call([&]{Native::quantum(*adapter);return true;});
        check(Native::rejected(*adapter)&&adapter->graphRejectedBlocks()==1&&ap.tapeRequiresExplicitPrepare(),"Adapter lost outer rejection");
        check(image(Native::from(*adapter,0))==from0&&image(Native::from(*adapter,1))==from1&&Native::queued(*adapter)==queued,"rejected outer quantum reached resampler/FIFO");
        adapter->setParameters(p);check(ap.tapeRequiresExplicitPrepare()&&Native::rejected(*adapter),"Adapter snapshot recovered outer latch");
        adapterPoison.restore();check(ap.tapeRequiresExplicitPrepare(),"Adapter poison repair cleared epoch");
        check(adapter->prepare(48000,p)&&!ap.tapeRequiresExplicitPrepare(),"declared Adapter prepare rejected repaired owner");
        Native::quantum(*adapter);check(!Native::rejected(*adapter),"repaired Adapter resumed in rejection");
    }
}
void rejectBeforeArithmetic(){
    t::TapeSaturationState state{};t::TapeSaturationArena arena{};fixture(state,arena);Block audio{};
    const auto s=image(state);const auto a=image(arena);const auto x=image(audio);t::TapeProcessingContext context;prepare(context);
    {FpScope unsupported(std::uint64_t{1}<<22);check(!call([&]{return t::processTapeMacSaturationBlock32(audio.data(),state,arena,context);}),"unsupported FP context used a fallback");}
    check(context.requiresPrepare&&image(state)==s&&image(arena)==a&&image(audio)==x,"FP rejection changed numerical objects");
    t::TapeProcessingContext pe;check(!t::processTapeMacSaturationBlock32(audio.data(),state,arena,pe)&&pe.requiresPrepare,"PE context entered the Mac body");
    check(image(state)==s&&image(arena)==a&&image(audio)==x,"wrong profile changed numerical objects");
}
}

int main(){try{for(auto mode:{std::uint64_t{0},std::uint64_t{1}<<24}){FpScope inherited(mode);suppliedTwoBlocks();localFailurePrefixes();actualLatches();rejectBeforeArithmetic();}std::printf("%u Tape supplied outer binding/prefix/epoch checks; accepted-leaf composition, no new oracle/PCM\n",checks);return 0;}catch(const std::exception& error){std::fprintf(stderr,"%s\n",error.what());return 1;}}
