// WRITTEN_INPUTS/PRE_TEST predate this TU. Shared qualified-leaf composition,
// not an independent arithmetic oracle, native parity test or numeric witness.
#include "NativeAudioAdapter.hpp"
#include "NativeMacDriveComposition.h"
#include "amps/mac/RecoveredMacMonoGain.hpp"
#include "compressor/mac/RecoveredMacCompBiquad.hpp"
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
#if !defined(__APPLE__) || !defined(__aarch64__)
#error "MacDriveWetGainIntegrationTests require Apple ARM64"
#endif

namespace wet_alloc {std::atomic<std::uint64_t> news{0},deletes{0};}
void* operator new(std::size_t n){wet_alloc::news.fetch_add(1);if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void* operator new(std::size_t n,std::align_val_t a){wet_alloc::news.fetch_add(1);void* p=nullptr;if(!::posix_memalign(&p,static_cast<std::size_t>(a),n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n,std::align_val_t a){return ::operator new(n,a);}
void* operator new(std::size_t n,const std::nothrow_t&)noexcept{try{return ::operator new(n);}catch(...){return nullptr;}}
void* operator new[](std::size_t n,const std::nothrow_t&)noexcept{try{return ::operator new[](n);}catch(...){return nullptr;}}
void* operator new(std::size_t n,std::align_val_t a,const std::nothrow_t&)noexcept{try{return ::operator new(n,a);}catch(...){return nullptr;}}
void* operator new[](std::size_t n,std::align_val_t a,const std::nothrow_t&)noexcept{try{return ::operator new(n,a);}catch(...){return nullptr;}}
void operator delete(void* p)noexcept{wet_alloc::deletes.fetch_add(1);std::free(p);}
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
struct NativeExperimentalGainTestAccess {
    static auto& drive(NativeSignalPath& p,unsigned channel){return p.drive1981[channel];}
    static auto& protein(NativeSignalPath& p,unsigned channel){return p.protein[channel];}
    static auto& driveContext(NativeSignalPath& p,unsigned channel){return p.drive1981Backends[channel];}
    static auto& proteinContext(NativeSignalPath& p,unsigned channel){return p.proteinBackends[channel];}
    static auto& path(NativeAudioAdapter& p){return p.path;}
    static const auto& from(const NativeAudioAdapter& p){return p.fromInternal;}
    static auto queued(const NativeAudioAdapter& p){return p.queued;}
    static auto readIndex(const NativeAudioAdapter& p){return p.readIndex;}
    static auto writeIndex(const NativeAudioAdapter& p){return p.writeIndex;}
    static bool rejected(const NativeAudioAdapter& p){return p.graphRejected;}
    static const auto& internal(const NativeAudioAdapter& p){return p.internal;}
    static void quantum(NativeAudioAdapter& p,const std::array<float,32>& left,const std::array<float,32>& right){p.internal[0]=left;p.internal[1]=right;p.internalCount=32;p.processInternalBlock();}
};
}
namespace {
namespace d=reloaded::dsp;
namespace v=d::drives;
namespace a=d::amps::mac;
namespace app=reloaded::app::mac_drives;
using Block=std::array<float,32>;
using Profile=v::DriveNeuralProfile;
using Native=d::NativeExperimentalGainTestAccess;
unsigned checks=0;
void check(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
float value(std::uint32_t bits){float result;std::memcpy(&result,&bits,4);return result;}
std::uint32_t word(const float& x){std::uint32_t result;std::memcpy(&result,&x,4);return result;}
template<class T>auto image(const T& object){static_assert(std::is_trivially_copyable_v<T>);std::array<unsigned char,sizeof(T)> result;std::memcpy(result.data(),&object,sizeof(T));return result;}
std::uint64_t fpcr(){std::uint64_t result;asm volatile("mrs %0,fpcr":"=r"(result)::"memory");return result;}
void fpcr(std::uint64_t mode){asm volatile("msr fpcr,%0\nisb"::"r"(mode):"memory");}
struct FpScope {std::uint64_t saved=fpcr();explicit FpScope(std::uint64_t mode){fpcr(mode);}~FpScope(){fpcr(saved);}};
template<class F>bool call(F function){const auto n=wet_alloc::news.load();const auto del=wet_alloc::deletes.load();const auto mode=fpcr();const bool ok=function();check(n==wet_alloc::news.load()&&del==wet_alloc::deletes.load(),"controlled Gain processing changed C++ new/delete");check(mode==fpcr(),"Gain composition changed inherited FPCR");return ok;}
template<class T>struct Box {std::array<std::uint32_t,4> before{{0x13579bdfu,0x13579bdfu,0x13579bdfu,0x13579bdfu}};T object{};std::array<std::uint32_t,4> after{{0x2468ace0u,0x2468ace0u,0x2468ace0u,0x2468ace0u}};};
template<class T>void canaries(const Box<T>& box){for(auto x:box.before)check(x==0x13579bdfu,"prefix canary changed");for(auto x:box.after)check(x==0x2468ace0u,"suffix canary changed");}
Block audio(unsigned block,unsigned channel=0){Block x;for(unsigned i=0;i<32;++i)x[i]=channel?float(int((i*5+block*3)%19)-9)*0x1p-9f:float(int((i*7+block*5)%23)-11)*0x1p-8f;return x;}
bool zeros(const Block& x){for(float f:x)if(word(f)!=0u)return false;return true;}
v::Drive1981Parameters driveParameters(){return {.4f,.6f,.5f,false};}
v::ProteinParameters proteinParameters(){return {.35f,.65f,.5f,0.f,false};}
void prepare(v::Drive1981MonoState& s,v::Drive1981NeuralContext& c,Profile profile=Profile::experimentalMacNeural){check(v::prepareDrive1981Mono(s,48000.f,driveParameters(),profile,app::drive1981Bindings()[0],c),"1981 supplied fixture prepare failed");}
void prepare(v::ProteinMonoState& s,v::ProteinNeuralContext& c,Profile profile=Profile::experimentalMacNeural){check(v::prepareProteinMono(s,48000.f,proteinParameters(),profile,app::proteinBindings()[0],c),"Protein supplied fixture prepare failed");}
constexpr std::array<std::array<d::GainState,2>,3> gainCases{{
    {{{.5f,1.25f,160.f},{-.75f,-1.25f,192.f}}},
    {{{.75f,.75f,0.f},{-1.f,-.5f,0.f}}},
    {{{-.5f,-1.f,-32.f},{1.f,.25f,0.f}}}
}};
d::GainState& gain(v::Drive1981MonoState& s,unsigned selected){return selected?s.wetPolarity:s.wetMagnitude;}
d::GainState& gain(v::ProteinMonoState& s,unsigned selected){return selected?s.active.volumePolarity:s.active.volumeMagnitude;}
d::GainState& gain(v::ProteinActiveState& s,unsigned selected){return selected?s.volumePolarity:s.volumeMagnitude;}
template<class S>void fixture(S& s,unsigned selectedCase){gain(s,0)=gainCases[selectedCase][0];gain(s,1)=gainCases[selectedCase][1];}
template<class C>bool reject(C& c){c.supported=c.prepared=false;return false;}
void scale(Block& x,float level){for(auto& sample:x)sample=level*sample;}
// Stops are fixed by a test program, not chosen from candidate outputs. No
// invalid gain is passed to the numeric reference and no gain math is copied.
template<class S,class C>bool pair(Block& x,S& s,C& c,unsigned stop){
    if(stop==0)return reject(c);a::processMonoGainBlock32(x.data(),gain(s,0));
    if(stop==1)return reject(c);a::processMonoGainBlock32(x.data(),gain(s,1));return true;
}
bool referenceActive(Block& x,v::ProteinActiveState& s,v::ProteinNeuralContext& c,unsigned stop=2){
    if(!v::updateProteinNeural({s.tone,s.gain},s.recurrent,c)||!v::processProteinNeural(x.data(),s.recurrent,c))return false;
    if(!pair(x,s,c,stop))return false;
    for(unsigned i=3;i--!=0;){auto& f=s.filters[i];if(!d::compressor::mac::processBiquadBlock32(x.data(),f.biquad))return reject(c);scale(x,f.linearGain);d::processGainBlock32(x.data(),f.postGain);}
    scale(x,s.outputGain);return true;
}
bool referenceMono(Block& x,v::Drive1981MonoState& s,v::Drive1981NeuralContext& c,unsigned stop=2){
    auto dry=x;auto wet=x;d::processRingDelayBlock32(dry.data(),s.dryDelay);
    if(s.currentActive==0){d::processGainBlock32(dry.data(),s.dryMagnitude);d::processGainBlock32(dry.data(),s.dryPolarity);}
    if(s.currentActive==1){scale(wet,s.inputGain);if(!v::updateDrive1981Neural({s.drive,s.cut},s.recurrent,c)||!v::processDrive1981Neural(wet.data(),s.recurrent,c))return false;if(!pair(wet,s,c,stop))return false;scale(wet,s.outputGain);}
    d::processGainBlock32(dry.data(),s.dryMix);d::processGainBlock32(wet.data(),s.wetMix);for(unsigned i=0;i<32;++i)x[i]=dry[i]+wet[i];
    // All supplied composition fixtures have equal current/desired selectors;
    // a scheduler/rearm oracle is deliberately outside this test reference.
    return true;
}
bool referenceMono(Block& x,v::ProteinMonoState& s,v::ProteinNeuralContext& c,unsigned stop=2){
    auto dry=x;auto wet=x;d::processRingDelayBlock32(dry.data(),s.dryDelay);
    if(s.currentActive==0){d::processGainBlock32(dry.data(),s.dryMagnitude);d::processGainBlock32(dry.data(),s.dryPolarity);}
    if(s.currentActive==1){scale(wet,s.inputGain);if(!referenceActive(wet,s.active,c,stop))return false;}
    d::processGainBlock32(dry.data(),s.dryMix);d::processGainBlock32(wet.data(),s.wetMix);for(unsigned i=0;i<32;++i)x[i]=dry[i]+wet[i];return true;
}
bool actual(Block& x,v::Drive1981MonoState& s,v::Drive1981NeuralContext& c){return v::processDrive1981MonoBlock32(x.data(),s,c);}
bool actual(Block& x,v::ProteinMonoState& s,v::ProteinNeuralContext& c){return v::processProteinMonoBlock32(x.data(),s,c);}
template<class C>void directCases(C ready){
    for(const auto& cases:gainCases)for(const auto& seed:cases){Box<d::GainState> state;state.object=seed;auto expected=seed;auto context=ready;
        for(unsigned block=0;block<2;++block){Box<Block> x;x.object=audio(block);auto wanted=x.object;
            check(call([&]{a::processMonoGainBlock32(wanted.data(),expected);return true;}),"qualified Gain reference call failed");
            check(call([&]{return v::processDriveWetGainBlock32(x.object.data(),state.object,context);}),"checked Gain rejected finite supplied state");
            check(image(x.object)==image(wanted)&&image(state.object)==image(expected),"Gain overload state/audio differs from qualified leaf");
            check(word(state.object.target)==word(seed.target),"Gain processing rewrote target");canaries(x);canaries(state);
        }
    }
    for(unsigned which=0;which<5;++which){Box<d::GainState> state;state.object=gainCases[0][0];Box<Block> x;x.object=audio(0);auto context=ready;
        if(which==0)state.object.current=value(0x7fc51515u);if(which==1)state.object.target=value(0x7fc51515u);if(which==2)state.object.remainingSamples=value(0x7f800000u);if(which==3)x.object[31]=value(0x7fc51515u);
        if(which==4){const auto maximum=std::numeric_limits<float>::max();state.object={maximum,maximum,0.f};x.object.fill(2.f);}
        const auto beforeState=image(state.object);const auto beforeAudio=image(x.object);
        check(!call([&]{return v::processDriveWetGainBlock32(x.object.data(),state.object,context);}),"invalid Gain entry/output was accepted");
        check(!context.supported&&!context.prepared&&image(state.object)==beforeState&&image(x.object)==beforeAudio,"rejected Gain changed local entry or failed to reject context");canaries(x);canaries(state);
    }
    // Storage guards reject before any pointed-to audio is accessed.
    Box<d::GainState> state;state.object=gainCases[0][0];const auto before=image(state.object);auto context=ready;
    check(!call([&]{return v::processDriveWetGainBlock32(nullptr,state.object,context);}),"null Gain audio accepted");check(image(state.object)==before,"null rejection changed state");
    alignas(float)std::array<unsigned char,132> bytes{};const auto byteBefore=bytes;context=ready;
    auto* misaligned=reinterpret_cast<float*>(bytes.data()+1);
    check(!call([&]{return v::processDriveWetGainBlock32(misaligned,state.object,context);}),"misaligned Gain audio accepted");check(bytes==byteBefore&&image(state.object)==before,"misaligned rejection wrote storage");
    context=ready;auto* overlapping=reinterpret_cast<float*>(&state.object);
    check(!call([&]{return v::processDriveWetGainBlock32(overlapping,state.object,context);}),"Gain/audio overlap accepted");check(image(state.object)==before,"overlap rejection wrote storage");canaries(state);
    for(unsigned variant=0;variant<4;++variant){context=ready;if(variant==0)context={};if(variant==1)context.supported=false;if(variant==2)context.profile=Profile::windowsPe;if(variant==3)context.bindings.model=nullptr;
        auto x=audio(0);const auto frozen=image(x);auto numeric=gainCases[0][0];const auto old=image(numeric);
        check(!call([&]{return v::processDriveWetGainBlock32(x.data(),numeric,context);}),"unsupported Gain context fell back");check(!context.supported&&!context.prepared&&image(x)==frozen&&image(numeric)==old,"unsupported context mutated numeric entry");
    }
    context=ready;auto x=audio(0);auto numeric=gainCases[0][0];const auto old=image(numeric);const auto frozen=image(x);
    {FpScope bad(std::uint64_t{1}<<22);check(!call([&]{return v::processDriveWetGainBlock32(x.data(),numeric,context);}),"unsupported FPCR accepted");}
    check(!context.supported&&!context.prepared&&image(x)==frozen&&image(numeric)==old,"unsupported FPCR advanced gain");
}
template<class S,class C>void compositionCases(){
    for(unsigned selectedCase=0;selectedCase<gainCases.size();++selectedCase){Box<S> state;Box<C> context;prepare(state.object,context.object);fixture(state.object,selectedCase);auto expected=state.object;auto ref=context.object;
        for(unsigned block=0;block<2;++block){Box<Block> x;x.object=audio(block);auto wanted=x.object;
            check(call([&]{return referenceMono(wanted,expected,ref);}),"Mono binding reference rejected");check(call([&]{return actual(x.object,state.object,context.object);}),"Mono wet pair rejected");
            check(image(x.object)==image(wanted)&&image(state.object)==image(expected)&&image(context.object)==image(ref),"Mono wet pair/order/owner state differs from composition");canaries(x);canaries(state);canaries(context);
        }
    }
    for(unsigned stop:{0u,1u}){Box<S> state;Box<C> context;prepare(state.object,context.object);fixture(state.object,0);gain(state.object,stop).target=value(0x7fc51515u);auto expected=state.object;auto ref=context.object;const auto dryBefore=image(state.object.dryDelay);Box<Block> x;x.object=audio(1);const auto entry=image(x.object);auto wanted=x.object;
        check(!call([&]{return referenceMono(wanted,expected,ref,stop);}),"fixed-stop Mono reference should reject");check(!call([&]{return actual(x.object,state.object,context.object);}),"Mono ignored selected Gain rejection");
        check(image(x.object)==image(wanted)&&image(x.object)==entry&&image(state.object)==image(expected)&&image(context.object)==image(ref),"Mono failure lost required local/prefix boundary");
        check(image(state.object.dryDelay)!=dryBefore,"Mono rejected gain rolled back prior ring");check(!context.object.supported&&!context.object.prepared,"Mono Gain failure did not reject existing context");
        const auto ownerFrozen=image(state.object);auto retry=audio(2);const auto retryBefore=image(retry);check(!call([&]{return actual(retry,state.object,context.object);}),"same rejected context retried via fallback");check(image(retry)==retryBefore&&image(state.object)==ownerFrozen,"rejected retry advanced state");canaries(x);canaries(state);canaries(context);
    }
    // Only unvisited wet gains are poisoned: no eager whole-owner validation.
    S state;C context;prepare(state,context);state.currentActive=state.desiredActive=0;state.dryMix={1.f,1.f,0.f};state.wetMix={0.f,0.f,0.f};gain(state,0)={value(0x7fc51515u),value(0x7f800000u),value(0xff800000u)};gain(state,1)=gain(state,0);auto expected=state;auto ref=context;auto x=audio(0);auto wanted=x;
    check(call([&]{return referenceMono(wanted,expected,ref);}),"inactive reference rejected");check(call([&]{return actual(x,state,context);}),"inactive wet gain was inspected");check(image(x)==image(wanted)&&image(state)==image(expected),"inactive wet owner advanced");
    // Existing explicit PE route is a strict control against its void API.
    prepare(state,context,Profile::windowsPe);fixture(state,0);expected=state;
    for(unsigned block=0;block<2;++block){x=audio(block);wanted=x;check(call([&]{return actual(x,state,context);}),"explicit PE Mono rejected");
        if constexpr(std::is_same_v<S,v::Drive1981MonoState>)v::processDrive1981MonoBlock32(wanted.data(),expected);else v::processProteinMonoBlock32(wanted.data(),expected);
        check(image(x)==image(wanted)&&image(state)==image(expected),"legacy/PE Mono changed");
    }
}
void activeCases(){
    for(unsigned selectedCase=0;selectedCase<gainCases.size();++selectedCase){v::ProteinMonoState owner;v::ProteinNeuralContext context;prepare(owner,context);Box<v::ProteinActiveState> state;state.object=owner.active;fixture(state.object,selectedCase);auto expected=state.object;auto ref=context;
        for(unsigned block=0;block<2;++block){Box<Block> x;x.object=audio(block);auto wanted=x.object;check(call([&]{return referenceActive(wanted,expected,ref);}),"Active reference rejected");check(call([&]{return v::processProteinActiveBlock32(x.object.data(),state.object,context);}),"raw Active Gain rejected");check(image(x.object)==image(wanted)&&image(state.object)==image(expected)&&image(context)==image(ref),"raw Active pair/filter order differs");canaries(x);canaries(state);}
    }
    for(unsigned stop:{0u,1u}){v::ProteinMonoState owner;v::ProteinNeuralContext context;prepare(owner,context);Box<v::ProteinActiveState> state;state.object=owner.active;fixture(state.object,0);gain(state.object,stop).target=value(0x7fc51515u);auto expected=state.object;auto ref=context;const auto filters=image(state.object.filters);Box<Block> x;x.object=audio(1);auto wanted=x.object;
        check(!call([&]{return referenceActive(wanted,expected,ref,stop);}),"Active fixed stop should reject");check(!call([&]{return v::processProteinActiveBlock32(x.object.data(),state.object,context);}),"raw Active ignored Gain failure");check(image(x.object)==image(wanted)&&image(state.object)==image(expected)&&image(context)==image(ref),"raw Active failure prefix differs");check(image(state.object.filters)==filters,"Active rejection reached later filters");canaries(x);canaries(state);
    }
}
void directPEAndDistinctContexts(){
    v::Drive1981MonoState one;v::Drive1981NeuralContext c1;prepare(one,c1,Profile::windowsPe);
    v::ProteinMonoState two;v::ProteinNeuralContext c2;prepare(two,c2,Profile::windowsPe);
    for(unsigned selected=0;selected<2;++selected){auto state=gainCases[0][selected];auto expected=state;
        for(unsigned block=0;block<2;++block){auto x=audio(block);auto wanted=x;d::processGainBlock32(wanted.data(),expected);
            const bool ok=selected?v::processDriveWetGainBlock32(x.data(),state,c2):v::processDriveWetGainBlock32(x.data(),state,c1);check(ok&&image(x)==image(wanted)&&image(state)==image(expected),"PE overload failed legacy Gain control");}}
    prepare(one,c1);prepare(two,c2);const auto intact=image(c1);auto state=gainCases[0][0];state.target=value(0x7fc51515u);auto x=audio(0);
    check(!call([&]{return v::processDriveWetGainBlock32(x.data(),state,c2);}),"distinct context fixture should reject");check(image(c1)==intact&&v::driveNeuralSupported(c1)&&!v::driveNeuralSupported(c2),"one Gain failure changed sibling context");
}
d::NativeSignalParameters parameters(){d::NativeSignalParameters p;p.drive1981Profile=p.proteinProfile=Profile::experimentalMacNeural;p.drive1981NeuralBindings=app::drive1981Bindings();p.proteinNeuralBindings=app::proteinBindings();p.drive1981=driveParameters();p.protein=proteinParameters();p.gateEnabled=p.ampEnabled=p.cabinetEnabled=false;p.postEffectsEnabled=false;p.pedalsEnabled=true;p.reverb.active=false;return p;}
d::GainState& nativeGain(d::NativeSignalPath& p,bool protein,unsigned channel,unsigned selected){return protein?gain(Native::protein(p,channel),selected):gain(Native::drive(p,channel),selected);}
void nativeFixture(d::NativeSignalPath& p,bool protein,unsigned channel,unsigned stop){
    if(protein)fixture(Native::protein(p,channel),0);else fixture(Native::drive(p,channel),0);nativeGain(p,protein,channel,stop).target=value(0x7fc51515u);
}
bool rejected(const d::NativeSignalPath& p){return !p.drivesProfileSupported();}
void nativeLifecycles(){
    auto path=std::make_unique<d::NativeSignalPath>();const auto p=parameters();
    for(bool protein:{false,true})for(unsigned channel:{0u,1u})for(unsigned stop:{0u,1u}){
        path->prepare(48000.f,p);auto l=audio(0);auto right=audio(0,1);check(call([&]{return path->processStereoBlock32(l.data(),right.data());}),"Native primer failed");nativeFixture(*path,protein,channel,stop);
        const auto selectedBefore=image(nativeGain(*path,protein,channel,stop));const auto laterDrive=image(Native::drive(*path,channel));const auto otherDrive=image(Native::drive(*path,1-channel));const auto otherProtein=image(Native::protein(*path,1-channel));
        auto magnitude=nativeGain(*path,protein,channel,0);Block scratch{};if(stop==1)a::processMonoGainBlock32(scratch.data(),magnitude);
        l=audio(1);right=audio(1,1);check(!call([&]{return path->processStereoBlock32(l.data(),right.data());}),"Native did not propagate wet Gain failure");
        check(rejected(*path)&&zeros(l)&&zeros(right),"Native Gain failure did not zero both outputs/reject");check(image(nativeGain(*path,protein,channel,stop))==selectedBefore,"Native rejected Gain modified its entry");
        check(image(nativeGain(*path,protein,channel,0))==image(magnitude),"Native first-Gain successful prefix differs");
        if(protein){check(!Native::proteinContext(*path,channel).supported&&!Native::proteinContext(*path,channel).prepared,"Protein context was not rejected");check(image(Native::drive(*path,channel))==laterDrive,"Protein failure advanced later1981");}
        else check(!Native::driveContext(*path,channel).supported&&!Native::driveContext(*path,channel).prepared,"1981 context was not rejected");
        if(channel==0)check(image(Native::drive(*path,1))==otherDrive&&image(Native::protein(*path,1))==otherProtein,"failure advanced later channel");
        else check(image(Native::drive(*path,0))!=otherDrive&&image(Native::protein(*path,0))!=otherProtein,"failure erased prior channel work");
        const auto frozenDrive=image(Native::drive(*path,channel));const auto frozenProtein=image(Native::protein(*path,channel));
        check(call([&]{path->setParameters(p);return true;}),"Native matching snapshot failed");auto changed=p;changed.sourceInitialModulation=true;check(call([&]{path->setParameters(changed);return true;}),"Native other-profile snapshot failed");
        check(rejected(*path)&&!path->parameters().sourceInitialModulation&&image(Native::drive(*path,channel))==frozenDrive&&image(Native::protein(*path,channel))==frozenProtein,"snapshot silently rebuilt rejected Drive");
        l=audio(2);right=audio(2,1);check(!call([&]{return path->processStereoBlock32(l.data(),right.data());}),"Native retry recovered without prepare");check(zeros(l)&&zeros(right)&&image(Native::drive(*path,channel))==frozenDrive&&image(Native::protein(*path,channel))==frozenProtein,"Native retry advanced rejected graph");
        nativeGain(*path,protein,channel,stop)=gainCases[0][stop];check(rejected(*path),"poison repair itself recovered Native");path->prepare(48000.f,p);l=audio(3);right=audio(3,1);check(call([&]{return path->processStereoBlock32(l.data(),right.data());}),"Native explicit prepare did not recover");
    }
    path->prepare(48000.f,p);auto l=audio(0);auto right=audio(0,1);check(path->processStereoBlock32(l.data(),right.data()),"generic recovery primer failed");nativeFixture(*path,false,0,1);check(!path->processStereoBlock32(l.data(),right.data()),"generic recovery fixture did not fail");nativeGain(*path,false,0,1)=gainCases[0][1];path->recoverFromNonFinite();l=audio(1);right=audio(1,1);check(path->drivesProfileSupported()&&call([&]{return path->processStereoBlock32(l.data(),right.data());}),"new Drive veto blocked baseline generic prepare recovery");
}
void adapterLifecycles(){
    auto adapter=std::make_unique<d::NativeAudioAdapter>();const auto p=parameters();
    for(bool protein:{false,true})for(unsigned channel:{0u,1u})for(unsigned stop:{0u,1u}){
        check(adapter->prepare(48000.f,p),"Adapter Mac prepare failed");auto l=audio(0);auto right=audio(0,1);Native::quantum(*adapter,l,right);check(adapter->supported(),"Adapter primer rejected");auto& path=Native::path(*adapter);nativeFixture(path,protein,channel,stop);
        const auto from=image(Native::from(*adapter));const auto queued=Native::queued(*adapter);const auto read=Native::readIndex(*adapter);const auto write=Native::writeIndex(*adapter);
        l=audio(1);right=audio(1,1);check(call([&]{Native::quantum(*adapter,l,right);return true;}),"Adapter Gain rejection call failed");check(!adapter->supported()&&Native::rejected(*adapter)&&adapter->graphRejectedBlocks()==1,"Adapter did not latch graph rejection");
        check(image(Native::from(*adapter))==from&&Native::queued(*adapter)==queued&&Native::readIndex(*adapter)==read&&Native::writeIndex(*adapter)==write,"rejected Gain quantum reached From48k/FIFO");check(zeros(Native::internal(*adapter)[0])&&zeros(Native::internal(*adapter)[1]),"Adapter retained rejected quantum");
        const auto ownerDrive=image(Native::drive(path,channel));const auto ownerProtein=image(Native::protein(path,channel));check(call([&]{adapter->setParameters(p);return true;}),"Adapter pending snapshot failed");
        for(unsigned i=0;i<64;++i){float outL=9.f,outR=9.f;check(call([&]{adapter->processStereoSample(.03125f,-.015625f,outL,outR);return true;}),"blocked Adapter sample call failed");check(word(outL)==0u&&word(outR)==0u,"rejected Adapter emitted queued output");}
        check(image(Native::drive(path,channel))==ownerDrive&&image(Native::protein(path,channel))==ownerProtein&&image(Native::from(*adapter))==from&&Native::queued(*adapter)==queued&&adapter->graphRejectedBlocks()==1,"blocked Adapter advanced/recovered rejected state");
        nativeGain(path,protein,channel,stop)=gainCases[0][stop];check(Native::rejected(*adapter),"test poison repair cleared Adapter latch");check(adapter->prepare(48000.f,p)&&!Native::rejected(*adapter)&&adapter->graphRejectedBlocks()==0,"explicit Adapter prepare failed");Native::quantum(*adapter,l,right);check(adapter->supported(),"Adapter recovered graph rejected");
    }
    check(adapter->prepare(48000.f,p),"resampling recovery setup failed");auto l=audio(0);auto right=audio(0,1);Native::quantum(*adapter,l,right);auto& path=Native::path(*adapter);nativeFixture(path,true,0,0);Native::quantum(*adapter,l,right);check(Native::rejected(*adapter),"resampling recovery fixture did not reject");nativeGain(path,true,0,0)=gainCases[0][0];auto changed=p;changed.resamplingProfile=d::NativeResamplingProfile::macArm64;adapter->setParameters(changed);check(adapter->supported()&&!Native::rejected(*adapter)&&adapter->graphRejectedBlocks()==0,"new Drive veto blocked baseline resampling prepare");check(call([&]{Native::quantum(*adapter,l,right);return true;})&&adapter->supported(),"resampling prepare recovery unusable");
}
}
int main(){try{
    // Existing models/provider/seeds are initialized outside marked audio calls.
    (void)app::drive1981Bindings();(void)app::proteinBindings();
    for(auto mode:{std::uint64_t{0},std::uint64_t{1}<<24}){FpScope scope(mode);v::Drive1981MonoState one;v::Drive1981NeuralContext c1;prepare(one,c1);v::ProteinMonoState two;v::ProteinNeuralContext c2;prepare(two,c2);directCases(c1);directCases(c2);compositionCases<v::Drive1981MonoState,v::Drive1981NeuralContext>();compositionCases<v::ProteinMonoState,v::ProteinNeuralContext>();activeCases();directPEAndDistinctContexts();nativeLifecycles();adapterLifecycles();check(fpcr()==mode,"test leaked FPCR mode");}
    std::printf("MacDriveWetGainIntegrationTests: %u checks passed; four wet Gain sites; FPCR0/FZ1; shared-leaf composition only\n",checks);return 0;
}catch(const std::exception& error){std::fprintf(stderr,"MacDriveWetGainIntegrationTests failed after %u checks: %s\n",checks,error.what());return 1;}}
