// Historical nine-owner cohort: shared qualified-leaf composition.
// V33 new1981dry cohort: existing OWN A64 transcription and frozen rational
// witness. Neither cohort establishes native full-product parity.
#include "NativeAudioAdapter.hpp"
#include "NativeMacDriveComposition.h"
#include "amps/mac/RecoveredMacMonoGain.hpp"
#include "amps/mac/MacMonoGainOwnedA64.hpp"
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
#error "MacDriveRemainingGainIntegrationTests require Apple ARM64"
#endif

namespace remaining_alloc {std::atomic<std::uint64_t> news{0},deletes{0};}
void* operator new(std::size_t n){remaining_alloc::news.fetch_add(1);if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void* operator new(std::size_t n,std::align_val_t a){remaining_alloc::news.fetch_add(1);void* p=nullptr;if(!::posix_memalign(&p,static_cast<std::size_t>(a),n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n,std::align_val_t a){return ::operator new(n,a);}
void* operator new(std::size_t n,const std::nothrow_t&)noexcept{try{return ::operator new(n);}catch(...){return nullptr;}}
void* operator new[](std::size_t n,const std::nothrow_t&)noexcept{try{return ::operator new[](n);}catch(...){return nullptr;}}
void* operator new(std::size_t n,std::align_val_t a,const std::nothrow_t&)noexcept{try{return ::operator new(n,a);}catch(...){return nullptr;}}
void* operator new[](std::size_t n,std::align_val_t a,const std::nothrow_t&)noexcept{try{return ::operator new(n,a);}catch(...){return nullptr;}}
void operator delete(void* p)noexcept{remaining_alloc::deletes.fetch_add(1);std::free(p);}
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
    static const auto& to(const NativeAudioAdapter& p){return p.toInternal;}
    static auto count(const NativeAudioAdapter& p){return p.internalCount;}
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
template<class F>bool call(F function){const auto n=remaining_alloc::news.load();const auto del=remaining_alloc::deletes.load();const auto mode=fpcr();const bool ok=function();check(n==remaining_alloc::news.load()&&del==remaining_alloc::deletes.load(),"controlled Gain processing changed C++ new/delete");check(mode==fpcr(),"Gain composition changed inherited FPCR");return ok;}
template<class T>struct Box {std::array<std::uint32_t,4> before{{0x13579bdfu,0x13579bdfu,0x13579bdfu,0x13579bdfu}};T object{};std::array<std::uint32_t,4> after{{0x2468ace0u,0x2468ace0u,0x2468ace0u,0x2468ace0u}};};
template<class T>void canaries(const Box<T>& box){for(auto x:box.before)check(x==0x13579bdfu,"prefix canary changed");for(auto x:box.after)check(x==0x2468ace0u,"suffix canary changed");}

// All supplied values below were fixed in WRITTEN_INPUTS.json before this TU.
constexpr d::GainState program[3][9]={
 {{.25f,.75f,160.f},{.875f,.375f,192.f},{.5f,1.25f,224.f},{-.75f,-1.25f,256.f},{.625f,1.125f,288.f},{1.25f,.75f,320.f},{.875f,.25f,352.f},{.25f,.625f,384.f},{.75f,.375f,416.f}},
 {{.75f,.75f,160.f},{.375f,.375f,0.f},{1.25f,1.25f,224.f},{-1.25f,-1.25f,0.f},{1.125f,1.125f,288.f},{.75f,.75f,0.f},{.25f,.25f,352.f},{.625f,.625f,0.f},{.375f,.375f,416.f}},
 {{.25f,.75f,0.f},{.875f,.375f,-32.f},{.5f,1.25f,0.f},{-.75f,-1.25f,-32.f},{.625f,1.125f,0.f},{1.25f,.75f,-64.f},{.875f,.25f,0.f},{.25f,.625f,-32.f},{.75f,.375f,-64.f}}
};
constexpr Block writtenAudio[2]={
 {.03125f,-.015625f,.046875f,-.0234375f,.0078125f,-.0390625f,.0546875f,-.0625f,.04296875f,-.01171875f,.02734375f,-.05078125f,.01953125f,-.03515625f,.05859375f,-.00390625f,.025390625f,-.044921875f,.013671875f,-.060546875f,.052734375f,-.005859375f,.037109375f,-.021484375f,.0498046875f,-.0302734375f,.0107421875f,-.0576171875f,.0341796875f,-.0029296875f,.0634765625f,-.0166015625f},
 {-.0205078125f,.0419921875f,-.0087890625f,.0556640625f,-.033203125f,.0126953125f,-.0615234375f,.0283203125f,-.0478515625f,.0068359375f,-.025390625f,.0595703125f,-.0146484375f,.0361328125f,-.052734375f,.0185546875f,-.0048828125f,.0458984375f,-.0302734375f,.009765625f,-.05859375f,.0224609375f,-.0390625f,.05078125f,-.017578125f,.0029296875f,-.0634765625f,.0322265625f,-.01171875f,.048828125f,-.02734375f,.015625f}
};
Block audio(unsigned block,unsigned channel=0){return writtenAudio[(block+channel)%2];}
bool zeros(const Block& x){for(float sample:x)if(word(sample)!=0u)return false;return true;}
v::Drive1981Parameters driveParameters(){return {.4f,.6f,.5f,false};}
v::ProteinParameters proteinParameters(){return {.35f,.65f,.5f,0.f,false};}
void prepare(v::Drive1981MonoState& s,v::Drive1981NeuralContext& c,Profile profile=Profile::experimentalMacNeural){check(v::prepareDrive1981Mono(s,48000.f,driveParameters(),profile,app::drive1981Bindings()[0],c),"1981 fixture prepare rejected");}
void prepare(v::ProteinMonoState& s,v::ProteinNeuralContext& c,Profile profile=Profile::experimentalMacNeural){check(v::prepareProteinMono(s,48000.f,proteinParameters(),profile,app::proteinBindings()[0],c),"Protein fixture prepare rejected");}
template<class C>void preparedContext(C& c,Profile profile=Profile::experimentalMacNeural){
 if constexpr(std::is_same_v<C,v::Drive1981NeuralContext>){v::Drive1981MonoState s;prepare(s,c,profile);}else{v::ProteinMonoState s;prepare(s,c,profile);}
}
using DriveAlias=bool(*)(float*,d::GainState&,v::Drive1981NeuralContext&)noexcept;
using ProteinAlias=bool(*)(float*,d::GainState&,v::ProteinNeuralContext&)noexcept;
static_assert(std::is_same_v<decltype(static_cast<DriveAlias>(&v::processDriveGainBlock32)),DriveAlias>);
static_assert(std::is_same_v<decltype(static_cast<ProteinAlias>(&v::processDriveGainBlock32)),ProteinAlias>);
static_assert(!std::is_same_v<v::Drive1981NeuralContext,v::ProteinNeuralContext>);
template<class T>void clone(T& to,const T& from){static_assert(std::is_trivially_copyable_v<T>);std::memcpy(&to,&from,sizeof(T));}
template<class C>bool reject(C& c){c.supported=c.prepared=false;return false;}
void scale(Block& x,float level){for(auto& sample:x)sample=level*sample;}
d::GainState& site(v::Drive1981MonoState& s,unsigned id){check(id<2,"bad1981 site");return id?s.wetMix:s.dryMix;}
d::GainState& site(v::ProteinActiveState& s,unsigned id){check(id>=4&&id<=6,"bad Active post site");return s.filters[6-id].postGain;}
d::GainState& site(v::ProteinMonoState& s,unsigned id){
 if(id==2)return s.dryMagnitude;if(id==3)return s.dryPolarity;if(id>=4&&id<=6)return site(s.active,id);if(id==7)return s.dryMix;check(id==8,"bad Protein site");return s.wetMix;
}
template<class S>constexpr unsigned firstSite(){if constexpr(std::is_same_v<S,v::Drive1981MonoState>)return 0;else if constexpr(std::is_same_v<S,v::ProteinMonoState>)return 2;else return 4;}
template<class S>constexpr unsigned pastSite(){if constexpr(std::is_same_v<S,v::Drive1981MonoState>)return 2;else if constexpr(std::is_same_v<S,v::ProteinMonoState>)return 9;else return 7;}
template<class S>void fixture(S& s,unsigned which){for(unsigned id=firstSite<S>();id<pastSite<S>();++id)site(s,id)=program[which][id];}
template<class S>void mode(S& s,unsigned selected){s.currentActive=s.desiredActive=selected;s.transitioning=0;}
template<class S>auto targetWords(S& s){std::array<std::uint32_t,9> result{};for(unsigned id=firstSite<S>();id<pastSite<S>();++id)result[id]=word(site(s,id).target);return result;}
template<class S>auto timings(const S& s){return std::array<d::GainTiming,3>{{s.magnitudeTiming,s.polarityTiming,s.mixTiming}};}
constexpr unsigned noStop=9;
struct Trace{unsigned visited=0,stopped=noStop;};
// This is fixed control flow, not a numeric oracle. Never send the poisoned
// entry to a numerical leaf. Expected finite gain arithmetic is shared directly.
template<class C>bool referenceGain(Block& x,d::GainState& gain,unsigned id,C& c,Trace& trace,unsigned stop){
 if(id==stop){trace.stopped=id;return reject(c);}a::processMonoGainBlock32(x.data(),gain);trace.visited|=1u<<id;return true;
}
bool referenceActive(Block& x,v::ProteinActiveState& s,v::ProteinNeuralContext& c,Trace& trace,unsigned stop=noStop){
 if(!v::updateProteinNeural({s.tone,s.gain},s.recurrent,c)||!v::processProteinNeural(x.data(),s.recurrent,c))return false;
 a::processMonoGainBlock32(x.data(),s.volumeMagnitude);a::processMonoGainBlock32(x.data(),s.volumePolarity);
 for(unsigned index=3;index--!=0;){auto& f=s.filters[index];if(!d::compressor::mac::processBiquadBlock32(x.data(),f.biquad))return reject(c);scale(x,f.linearGain);if(!referenceGain(x,f.postGain,6-index,c,trace,stop))return false;}
 scale(x,s.outputGain);return true;
}
bool referenceMono(Block& x,v::Drive1981MonoState& s,v::Drive1981NeuralContext& c,Trace& trace,unsigned stop=noStop){
 auto dry=x;auto wet=x;d::processRingDelayBlock32(dry.data(),s.dryDelay);
 if(s.currentActive==0){a::processMonoGainBlock32(dry.data(),s.dryMagnitude);a::processMonoGainBlock32(dry.data(),s.dryPolarity);}
 if(s.currentActive==1){scale(wet,s.inputGain);if(!v::updateDrive1981Neural({s.drive,s.cut},s.recurrent,c)||!v::processDrive1981Neural(wet.data(),s.recurrent,c))return false;a::processMonoGainBlock32(wet.data(),s.wetMagnitude);a::processMonoGainBlock32(wet.data(),s.wetPolarity);scale(wet,s.outputGain);}
 if(!referenceGain(dry,s.dryMix,0,c,trace,stop)||!referenceGain(wet,s.wetMix,1,c,trace,stop))return false;
 for(unsigned i=0;i<32;++i)x[i]=dry[i]+wet[i];return true;
}
bool referenceMono(Block& x,v::ProteinMonoState& s,v::ProteinNeuralContext& c,Trace& trace,unsigned stop=noStop){
 auto dry=x;auto wet=x;d::processRingDelayBlock32(dry.data(),s.dryDelay);
 if(s.currentActive==0){if(!referenceGain(dry,s.dryMagnitude,2,c,trace,stop)||!referenceGain(dry,s.dryPolarity,3,c,trace,stop))return false;}
 if(s.currentActive==1){scale(wet,s.inputGain);if(!referenceActive(wet,s.active,c,trace,stop))return false;}
 if(!referenceGain(dry,s.dryMix,7,c,trace,stop)||!referenceGain(wet,s.wetMix,8,c,trace,stop))return false;
 for(unsigned i=0;i<32;++i)x[i]=dry[i]+wet[i];return true;
}
bool actual(Block& x,v::Drive1981MonoState& s,v::Drive1981NeuralContext& c){return v::processDrive1981MonoBlock32(x.data(),s,c);}
bool actual(Block& x,v::ProteinMonoState& s,v::ProteinNeuralContext& c){return v::processProteinMonoBlock32(x.data(),s,c);}
template<class S>unsigned reachedMask(unsigned selected){if constexpr(std::is_same_v<S,v::Drive1981MonoState>)return (1u<<0)|(1u<<1);else return ((1u<<7)|(1u<<8))|(selected?((1u<<4)|(1u<<5)|(1u<<6)):((1u<<2)|(1u<<3)));}

template<class C>void directAliases(){
 C context;preparedContext(context);
 for(unsigned which=0;which<3;++which)for(unsigned id=0;id<9;++id){Box<d::GainState> state;state.object=program[which][id];auto expected=state.object;const auto beforeContext=image(context);const auto target=word(state.object.target);
  for(unsigned block=0;block<2;++block){Box<Block> x;x.object=audio(block);auto wanted=x.object;
   check(call([&]{a::processMonoGainBlock32(wanted.data(),expected);return true;}),"shared gain reference rejected");
   check(call([&]{return v::processDriveGainBlock32(x.object.data(),state.object,context);}),"generic alias rejected finite entry");
   check(image(x.object)==image(wanted)&&image(state.object)==image(expected),"generic alias changed dispatch/cadence");check(word(state.object.target)==target&&image(context)==beforeContext,"generic alias changed target/context");canaries(x);canaries(state);
  }
 }
 // Direct PE compatibility has exactly the legacy conforming domain.
 preparedContext(context,Profile::windowsPe);
 for(unsigned which=0;which<3;++which)for(unsigned id=0;id<9;++id){auto state=program[which][id];auto expected=state;
  for(unsigned block=0;block<2;++block){auto x=audio(block);auto wanted=x;d::processGainBlock32(wanted.data(),expected);check(call([&]{return v::processDriveGainBlock32(x.data(),state,context);}),"PE alias rejected legacy domain");check(image(x)==image(wanted)&&image(state)==image(expected),"PE alias altered legacy gain");}
 }
}
template<class C>void directGuards(){
 for(unsigned field=0;field<3;++field){C context;preparedContext(context);Box<d::GainState> state;state.object=program[0][0];if(field==0)state.object.current=value(0x7fc51515u);else if(field==1)state.object.target=value(0x7fc51515u);else state.object.remainingSamples=value(0x7fc51515u);Box<Block> x;x.object=audio(0);const auto before=image(state.object);const auto input=image(x.object);
  check(!call([&]{return v::processDriveGainBlock32(x.object.data(),state.object,context);}),"nonfinite gain accepted");check(image(x.object)==input&&image(state.object)==before&&!context.supported&&!context.prepared,"bad gain changed entry/failure flags");canaries(state);canaries(x);
 }
 {C c;preparedContext(c);auto state=program[0][0];auto x=audio(0);x[0]=value(0x7fc61616u);const auto before=image(x);const auto numeric=image(state);check(!call([&]{return v::processDriveGainBlock32(x.data(),state,c);}),"nonfinite audio accepted");check(image(x)==before&&image(state)==numeric,"audio guard wrote entry");}
 {C c;preparedContext(c);auto state=program[0][0];const auto numeric=image(state);check(!call([&]{return v::processDriveGainBlock32(nullptr,state,c);}),"null Mac audio accepted");check(image(state)==numeric,"null guard changed state");}
 {C c;preparedContext(c);auto state=program[0][0];alignas(float)std::array<unsigned char,sizeof(Block)+1> bytes{};const auto before=bytes;const auto numeric=image(state);auto* x=reinterpret_cast<float*>(bytes.data()+1);check(!call([&]{return v::processDriveGainBlock32(x,state,c);}),"misaligned Mac audio accepted");check(bytes==before&&image(state)==numeric,"misalignment guard wrote entry");}
 {C c;preparedContext(c);Box<d::GainState> state;state.object=program[0][0];const auto numeric=image(state.object);auto* x=reinterpret_cast<float*>(&state.object);check(!call([&]{return v::processDriveGainBlock32(x,state.object,c);}),"overlap Mac audio/gain accepted");check(image(state.object)==numeric,"overlap guard wrote entry");canaries(state);}
 for(unsigned invalid=0;invalid<3;++invalid){C c;preparedContext(c);if(invalid==0)c.prepared=false;else if(invalid==1)c.sampleRate=44100.f;else c.profile=Profile::windowsPe;auto state=program[0][0];auto x=audio(0);const auto input=image(x);const auto numeric=image(state);check(!call([&]{return v::processDriveGainBlock32(x.data(),state,c);}),"invalid context fell back");check(image(x)==input&&image(state)==numeric&&!c.supported&&!c.prepared,"context guard changed numeric entry");}
 {C c;preparedContext(c);auto state=program[0][0];auto x=audio(0);const auto input=image(x);const auto numeric=image(state);{FpScope bad(std::uint64_t{1}<<22);check(!call([&]{return v::processDriveGainBlock32(x.data(),state,c);}),"unsupported FPCR accepted");}check(image(x)==input&&image(state)==numeric&&!c.supported&&!c.prepared,"FPCR guard changed entry");}
}
void distinctContexts(){v::Drive1981NeuralContext one;v::ProteinNeuralContext two;preparedContext(one);preparedContext(two);const auto intact=image(one);auto aState=program[0][0];auto bState=program[0][2];bState.target=value(0x7fc51515u);auto x=audio(0);check(!call([&]{return v::processDriveGainBlock32(x.data(),bState,two);}),"Protein alias poison should reject");check(image(one)==intact&&v::driveNeuralSupported(one)&&!v::driveNeuralSupported(two),"context identities shared rejection");auto expected=aState;auto wanted=x;a::processMonoGainBlock32(wanted.data(),expected);check(call([&]{return v::processDriveGainBlock32(x.data(),aState,one);}),"sibling context rejected");check(image(x)==image(wanted)&&image(aState)==image(expected),"sibling context dispatch differs");}

template<class S,class C>void monoSuccesses(){
 for(unsigned selected:{0u,1u})for(unsigned which=0;which<3;++which){Box<S> state;Box<C> context;prepare(state.object,context.object);mode(state.object,selected);fixture(state.object,which);S expected;C ref;clone(expected,state.object);clone(ref,context.object);
  for(unsigned block=0;block<2;++block){Box<Block> x;x.object=audio(block);auto wanted=x.object;const auto targets=targetWords(state.object);const auto timing=image(timings(state.object));Trace trace;
   check(call([&]{return referenceMono(wanted,expected,ref,trace);}),"finite Mono composition reference rejected");check(trace.stopped==noStop&&trace.visited==reachedMask<S>(selected),"reference visited wrong owner set");check(call([&]{return actual(x.object,state.object,context.object);}),"finite Mono binding rejected");
   check(image(x.object)==image(wanted)&&image(state.object)==image(expected)&&image(context.object)==image(ref),"Mono owner/order/history differs");check(targetWords(state.object)==targets&&image(timings(state.object))==timing,"Mono gain changed targets/timing");canaries(x);canaries(state);canaries(context);
  }
 }
 // Exact checked PE versus its own unchanged void API; no Mac==PE assertion.
 for(unsigned selected:{0u,1u})for(unsigned which=0;which<3;++which){S state;C context;prepare(state,context,Profile::windowsPe);mode(state,selected);fixture(state,which);S expected;clone(expected,state);
  for(unsigned block=0;block<2;++block){auto x=audio(block);auto wanted=x;if constexpr(std::is_same_v<S,v::Drive1981MonoState>)v::processDrive1981MonoBlock32(wanted.data(),expected);else v::processProteinMonoBlock32(wanted.data(),expected);check(call([&]{return actual(x,state,context);}),"checked PE Mono rejected");check(image(x)==image(wanted)&&image(state)==image(expected),"checked PE Mono changed");}
 }
}
template<class S,class C>void monoFailures(){
 for(unsigned stop=firstSite<S>();stop<pastSite<S>();++stop)for(unsigned selected:{0u,1u}){
  if constexpr(std::is_same_v<S,v::ProteinMonoState>){if((stop==2||stop==3)&&selected!=0)continue;if(stop>=4&&stop<=6&&selected!=1)continue;}
  Box<S> state;Box<C> context;prepare(state.object,context.object);mode(state.object,selected);fixture(state.object,0);site(state.object,stop).target=value(0x7fc51515u);S expected;C ref;clone(expected,state.object);clone(ref,context.object);const auto ring=image(state.object.dryDelay);const auto targets=targetWords(state.object);const auto timing=image(timings(state.object));Box<Block> x;x.object=audio(0);const auto input=image(x.object);auto wanted=x.object;Trace trace;
  check(!call([&]{return referenceMono(wanted,expected,ref,trace,stop);}),"fixed-stop reference should reject");check(trace.stopped==stop,"reference failed before predeclared invalid stage");check(!call([&]{return actual(x.object,state.object,context.object);}),"Mono ignored selected gain failure");
  check(image(x.object)==input&&image(x.object)==image(wanted),"Mono false published local paths");check(image(state.object)==image(expected)&&image(context.object)==image(ref),"Mono false lost stage prefix or advanced suffix");check(targetWords(state.object)==targets&&image(timings(state.object))==timing,"Mono false changed target/timing");check(image(state.object.dryDelay)!=ring,"Mono false rolled back ring prefix");check(!context.object.supported&&!context.object.prepared,"Mono false did not reject context");
  const auto frozen=image(state.object);auto retry=audio(1);const auto retryInput=image(retry);check(!call([&]{return actual(retry,state.object,context.object);}),"Mono retry recovered without prepare");check(image(state.object)==frozen&&image(retry)==retryInput,"Mono retry advanced rejected state");canaries(x);canaries(state);canaries(context);
 }
}
void activeCases(){
 for(unsigned which=0;which<3;++which){v::ProteinMonoState owner;v::ProteinNeuralContext c;prepare(owner,c);Box<v::ProteinActiveState> state;clone(state.object,owner.active);fixture(state.object,which);v::ProteinActiveState expected;v::ProteinNeuralContext ref;clone(expected,state.object);clone(ref,c);
  for(unsigned block=0;block<2;++block){Box<Block> x;x.object=audio(block);auto wanted=x.object;const auto targets=targetWords(state.object);Trace trace;check(call([&]{return referenceActive(wanted,expected,ref,trace);}),"finite Active reference rejected");check(trace.visited==((1u<<4)|(1u<<5)|(1u<<6))&&trace.stopped==noStop,"Active reference order set differs");check(call([&]{return v::processProteinActiveBlock32(x.object.data(),state.object,c);}),"finite Active rejected");check(image(x.object)==image(wanted)&&image(state.object)==image(expected)&&image(c)==image(ref),"Active post order/state differs");check(targetWords(state.object)==targets,"Active changed target bits");canaries(x);canaries(state);}
 }
 for(unsigned stop=4;stop<=6;++stop){v::ProteinMonoState owner;v::ProteinNeuralContext c;prepare(owner,c);Box<v::ProteinActiveState> state;clone(state.object,owner.active);fixture(state.object,0);site(state.object,stop).target=value(0x7fc51515u);v::ProteinActiveState expected;v::ProteinNeuralContext ref;clone(expected,state.object);clone(ref,c);Box<Block> x;x.object=audio(0);auto wanted=x.object;Trace trace;
  check(!call([&]{return referenceActive(wanted,expected,ref,trace,stop);}),"Active fixed-stop reference should reject");check(trace.stopped==stop,"Active reference failed before selected post");check(!call([&]{return v::processProteinActiveBlock32(x.object.data(),state.object,c);}),"Active ignored selected post failure");check(image(x.object)==image(wanted)&&image(state.object)==image(expected)&&image(c)==image(ref),"raw Active false lost published prefix");check(!c.supported&&!c.prepared,"Active failure flags differ");const auto frozen=image(state.object);auto retry=audio(1);const auto input=image(retry);check(!call([&]{return v::processProteinActiveBlock32(retry.data(),state.object,c);}),"raw Active retry fell back");check(image(retry)==input&&image(state.object)==frozen,"raw Active retry advanced");canaries(x);canaries(state);
 }
 // Raw Active PE remains a strict separate legacy control.
 v::ProteinMonoState owner;v::ProteinNeuralContext c;prepare(owner,c,Profile::windowsPe);fixture(owner,0);auto state=owner.active;auto expected=state;for(unsigned block=0;block<2;++block){auto x=audio(block);auto wanted=x;v::processProteinActiveBlock32(wanted.data(),expected);check(call([&]{return v::processProteinActiveBlock32(x.data(),state,c);}),"PE Active rejected");check(image(x)==image(wanted)&&image(state)==image(expected),"PE Active changed");}
}
template<class S>void poisonWet(S& s){if constexpr(std::is_same_v<S,v::Drive1981MonoState>){s.wetMagnitude={value(0x7fc51515u),value(0x7f800000u),value(0xff800000u)};s.wetPolarity=s.wetMagnitude;}else{s.active.volumeMagnitude={value(0x7fc51515u),value(0x7f800000u),value(0xff800000u)};s.active.volumePolarity=s.active.volumeMagnitude;for(auto& f:s.active.filters)f.postGain=s.active.volumeMagnitude;}}
template<class S,class C>void unvisitedOwners(){
 for(unsigned selected:{0u,1u}){S state;C context;prepare(state,context);mode(state,selected);fixture(state,0);if(selected==0)poisonWet(state);else{state.dryMagnitude={value(0x7fc51515u),value(0x7f800000u),value(0xff800000u)};state.dryPolarity=state.dryMagnitude;}S expected;C ref;clone(expected,state);clone(ref,context);auto x=audio(0);auto wanted=x;Trace trace;check(call([&]{return referenceMono(wanted,expected,ref,trace);}),"unvisited reference rejected");check(call([&]{return actual(x,state,context);}),"unvisited gain was eagerly inspected");check(image(x)==image(wanted)&&image(state)==image(expected)&&image(context)==image(ref),"unvisited state advanced");}
}

d::NativeSignalParameters parameters(){d::NativeSignalParameters p;p.drive1981Profile=p.proteinProfile=Profile::experimentalMacNeural;p.drive1981NeuralBindings=app::drive1981Bindings();p.proteinNeuralBindings=app::proteinBindings();p.drive1981=driveParameters();p.protein=proteinParameters();p.gateEnabled=p.ampEnabled=p.cabinetEnabled=false;p.postEffectsEnabled=false;p.pedalsEnabled=true;p.reverb.active=false;return p;}
d::GainState& nativeSite(d::NativeSignalPath& p,unsigned id,unsigned channel){return id<2?site(Native::drive(p,channel),id):site(Native::protein(p,channel),id);}
void nativeFixture(d::NativeSignalPath& p,unsigned stop,unsigned badChannel){for(unsigned ch=0;ch<2;++ch){fixture(Native::drive(p,ch),0);fixture(Native::protein(p,ch),0);mode(Native::drive(p,ch),1);mode(Native::protein(p,ch),(stop==2||stop==3)?0u:1u);}nativeSite(p,stop,badChannel).target=value(0x7fc51515u);}
using NativeGains=std::array<std::array<d::GainState,9>,2>;
NativeGains nativeGains(d::NativeSignalPath& p){NativeGains out;for(unsigned ch=0;ch<2;++ch)for(unsigned id=0;id<9;++id)out[ch][id]=nativeSite(p,id,ch);return out;}
using DriveImage=std::array<unsigned char,sizeof(v::Drive1981MonoState)>;
using ProteinImage=std::array<unsigned char,sizeof(v::ProteinMonoState)>;
struct FrozenOwners{std::array<DriveImage,2> drive;std::array<ProteinImage,2> protein;};
FrozenOwners owners(d::NativeSignalPath& p){FrozenOwners f;for(unsigned ch=0;ch<2;++ch){f.drive[ch]=image(Native::drive(p,ch));f.protein[ch]=image(Native::protein(p,ch));}return f;}
bool sameOwners(const FrozenOwners& a,const FrozenOwners& b){return a.drive==b.drive&&a.protein==b.protein;}
void referenceNativePrefix(NativeGains& expected,unsigned stop,unsigned badChannel){
 for(unsigned ch=0;ch<2;++ch){if(stop==2||stop==3){for(unsigned id:{2u,3u,7u,8u}){if(ch==badChannel&&id==stop)return;auto scratch=audio(0);a::processMonoGainBlock32(scratch.data(),expected[ch][id]);}}else{for(unsigned id:{4u,5u,6u,7u,8u}){if(ch==badChannel&&id==stop)return;auto scratch=audio(0);a::processMonoGainBlock32(scratch.data(),expected[ch][id]);}}
  for(unsigned id:{0u,1u}){if(ch==badChannel&&id==stop)return;auto scratch=audio(0);a::processMonoGainBlock32(scratch.data(),expected[ch][id]);}
 }
}
void checkNativePrefix(d::NativeSignalPath& p,const NativeGains& expected,const FrozenOwners& before,unsigned stop,unsigned channel){
 for(unsigned ch=0;ch<2;++ch)for(unsigned id=0;id<9;++id)check(image(nativeSite(p,id,ch))==image(expected[ch][id]),"Native gain prefix/target/owner differs");
 if(stop>=2)check(image(Native::drive(p,channel))==before.drive[channel],"Protein failure advanced later1981");
 if(channel==0)check(image(Native::drive(p,1))==before.drive[1]&&image(Native::protein(p,1))==before.protein[1],"failure advanced later channel");
 else check(image(Native::drive(p,0))!=before.drive[0]&&image(Native::protein(p,0))!=before.protein[0],"failure erased prior channel prefix");
 if(stop<2)check(!Native::driveContext(p,channel).supported&&!Native::driveContext(p,channel).prepared,"1981 context not rejected");else check(!Native::proteinContext(p,channel).supported&&!Native::proteinContext(p,channel).prepared,"Protein context not rejected");
}
void nativeLifecycles(){
 auto path=std::make_unique<d::NativeSignalPath>();const auto p=parameters();
 for(unsigned stop=0;stop<9;++stop)for(unsigned channel:{0u,1u}){path->prepare(48000.f,p);auto l=audio(0);auto r=audio(0,1);check(call([&]{return path->processStereoBlock32(l.data(),r.data());}),"Native primer failed");nativeFixture(*path,stop,channel);auto expected=nativeGains(*path);referenceNativePrefix(expected,stop,channel);const auto before=owners(*path);const auto driveTiming0=image(timings(Native::drive(*path,0)));const auto driveTiming1=image(timings(Native::drive(*path,1)));const auto proteinTiming0=image(timings(Native::protein(*path,0)));const auto proteinTiming1=image(timings(Native::protein(*path,1)));
  l=audio(1);r=audio(1,1);check(!call([&]{return path->processStereoBlock32(l.data(),r.data());}),"Native ignored remaining gain failure");check(!path->drivesProfileSupported()&&zeros(l)&&zeros(r),"Native false did not reject/zero both");checkNativePrefix(*path,expected,before,stop,channel);check(image(timings(Native::drive(*path,0)))==driveTiming0&&image(timings(Native::drive(*path,1)))==driveTiming1&&image(timings(Native::protein(*path,0)))==proteinTiming0&&image(timings(Native::protein(*path,1)))==proteinTiming1,"Native gain failure changed timing");
  const auto frozen=owners(*path);path->setParameters(p);auto changed=p;changed.sourceInitialModulation=true;path->setParameters(changed);check(!path->drivesProfileSupported()&&!path->parameters().sourceInitialModulation&&sameOwners(owners(*path),frozen),"snapshot rebuilt rejected drives");l=audio(0);r=audio(0,1);check(!call([&]{return path->processStereoBlock32(l.data(),r.data());}),"Native retry recovered");check(zeros(l)&&zeros(r)&&sameOwners(owners(*path),frozen),"Native rejected retry advanced");
  nativeSite(*path,stop,channel)=program[0][stop];check(!path->drivesProfileSupported(),"poison repair recovered validity");path->prepare(48000.f,p);l=audio(1);r=audio(1,1);check(call([&]{return path->processStereoBlock32(l.data(),r.data());}),"Native explicit prepare did not recover");
 }
 // Baseline generic recovery is allowed when existing Tape/Transpose gates allow.
 for(unsigned stop=0;stop<9;++stop){path->prepare(48000.f,p);nativeFixture(*path,stop,0);auto l=audio(0);auto r=audio(0,1);check(!path->processStereoBlock32(l.data(),r.data()),"generic recovery fixture did not reject");nativeSite(*path,stop,0)=program[0][stop];path->recoverFromNonFinite();l=audio(1);r=audio(1,1);check(path->drivesProfileSupported()&&call([&]{return path->processStereoBlock32(l.data(),r.data());}),"new veto blocked baseline generic prepare");}
}
void adapterLifecycles(){
 auto adapter=std::make_unique<d::NativeAudioAdapter>();const auto p=parameters();
 for(unsigned stop=0;stop<9;++stop)for(unsigned channel:{0u,1u}){check(adapter->prepare(48000.f,p),"Adapter prepare failed");auto l=audio(0);auto r=audio(0,1);Native::quantum(*adapter,l,r);check(adapter->supported(),"Adapter primer failed");auto& path=Native::path(*adapter);nativeFixture(path,stop,channel);auto expected=nativeGains(path);referenceNativePrefix(expected,stop,channel);const auto before=owners(path);const auto from=image(Native::from(*adapter));const auto queued=Native::queued(*adapter);const auto read=Native::readIndex(*adapter);const auto write=Native::writeIndex(*adapter);
  l=audio(1);r=audio(1,1);check(call([&]{Native::quantum(*adapter,l,r);return true;}),"Adapter quantum call failed");check(!adapter->supported()&&Native::rejected(*adapter)&&adapter->graphRejectedBlocks()==1,"Adapter did not reject quantum");checkNativePrefix(path,expected,before,stop,channel);check(image(Native::from(*adapter))==from&&Native::queued(*adapter)==queued&&Native::readIndex(*adapter)==read&&Native::writeIndex(*adapter)==write,"false reached From48k/FIFO");check(zeros(Native::internal(*adapter)[0])&&zeros(Native::internal(*adapter)[1]),"false retained quantum audio");
  const auto frozen=owners(path);const auto to=image(Native::to(*adapter));const auto count=Native::count(*adapter);adapter->setParameters(p);
  for(unsigned i=0;i<64;++i){float left=1.f,right=1.f;check(call([&]{adapter->processStereoSample(audio(0)[i%32],audio(0,1)[i%32],left,right);return true;}),"blocked Adapter sample call failed");check(word(left)==0u&&word(right)==0u,"rejected Adapter emitted queued output");}
  check(sameOwners(owners(path),frozen)&&image(Native::to(*adapter))==to&&image(Native::from(*adapter))==from&&Native::count(*adapter)==count&&Native::queued(*adapter)==queued&&Native::readIndex(*adapter)==read&&Native::writeIndex(*adapter)==write&&adapter->graphRejectedBlocks()==1,"blocked Adapter advanced/recovered");
  nativeSite(path,stop,channel)=program[0][stop];check(Native::rejected(*adapter),"poison repair cleared Adapter rejection");check(adapter->prepare(48000.f,p)&&!Native::rejected(*adapter)&&adapter->graphRejectedBlocks()==0,"Adapter explicit prepare did not recover");Native::quantum(*adapter,l,r);check(adapter->supported(),"recovered Adapter unusable");
 }
 // A declared resampling-policy prepare remains an allowed separate recovery.
 for(unsigned stop=0;stop<9;++stop){check(adapter->prepare(48000.f,p),"resampling recovery setup failed");auto& path=Native::path(*adapter);nativeFixture(path,stop,0);auto l=audio(0);auto r=audio(0,1);Native::quantum(*adapter,l,r);check(Native::rejected(*adapter),"resampling fixture did not reject");nativeSite(path,stop,0)=program[0][stop];auto changed=p;changed.resamplingProfile=d::NativeResamplingProfile::macArm64;adapter->setParameters(changed);check(adapter->supported()&&!Native::rejected(*adapter)&&adapter->graphRejectedBlocks()==0,"new Drive veto blocked resampling prepare");check(call([&]{Native::quantum(*adapter,l,r);return true;})&&adapter->supported(),"resampling prepare recovery unusable");}
}

// V33: two additional1981dry owners; inputs/design/addendum predate this code.
// The new owner arithmetic uses the existing independent OWN A64 transcription.
// The historical nine-owner cohort above is retained without renumbering.
unsigned dryFocusedSuccesses=0;
d::GainState& dryOwner(v::Drive1981MonoState& s,unsigned id){check(id<2,"bad new dry owner");return id?s.dryPolarity:s.dryMagnitude;}
void dryFixture(v::Drive1981MonoState& s){mode(s,0);s.dryMagnitude=s.dryPolarity={1,1,0};s.dryMix={1,1,0};s.wetMix={0,0,0};s.dryDelay.delaySamples=0;}
void dryA64(Block& x,d::GainState& gain){float semantic[3]{gain.current,gain.target,gain.remainingSamples};ownedMacMonoGain::process(x.data(),semantic);gain.current=semantic[0];gain.remainingSamples=semantic[2];}
void dryReference(Block& x,v::Drive1981MonoState& s){auto wet=x;d::processRingDelayBlock32(x.data(),s.dryDelay);dryA64(x,s.dryMagnitude);dryA64(x,s.dryPolarity);a::processMonoGainBlock32(x.data(),s.dryMix);a::processMonoGainBlock32(wet.data(),s.wetMix);for(unsigned i=0;i<32;++i)x[i]=x[i]+wet[i];}
void drySuccesses(){
 constexpr d::GainState seeds[]{{.25f,.75f,-32},{.25f,.75f,0},{.25f,.75f,1},{.25f,.75f,31},{.25f,.75f,32},{.25f,.75f,33},{.25f,.75f,64},{.25f,.75f,.5f},{.25f,.75f,32.5f},{.75f,.75f,33}};
 for(unsigned id=0;id<2;++id)for(const auto& seed:seeds){Box<v::Drive1981MonoState> s;Box<v::Drive1981NeuralContext> c;prepare(s.object,c.object);dryFixture(s.object);dryOwner(s.object,id)=seed;v::Drive1981MonoState expected;clone(expected,s.object);const auto context=image(c.object);const auto timing=image(timings(s.object));
  for(unsigned block=0;block<3;++block){Box<Block> x;x.object=audio(block);auto wanted=x.object;dryReference(wanted,expected);check(call([&]{return actual(x.object,s.object,c.object);}),"new dry single owner rejected");++dryFocusedSuccesses;check(image(x.object)==image(wanted)&&image(s.object)==image(expected),"new dry single owner A64/history differs");check(image(c.object)==context&&image(timings(s.object))==timing,"new dry owner changed context/timing");canaries(x);canaries(s);canaries(c);}
 }
 {Box<v::Drive1981MonoState> s;Box<v::Drive1981NeuralContext> c;prepare(s.object,c.object);dryFixture(s.object);s.object.dryMagnitude={.25f,.75f,33};s.object.dryPolarity={.875f,.375f,32.5f};v::Drive1981MonoState expected;clone(expected,s.object);const auto context=image(c.object);
  for(unsigned block=0;block<3;++block){Box<Block> x;x.object=audio(block);auto wanted=x.object;dryReference(wanted,expected);check(call([&]{return actual(x.object,s.object,c.object);}),"new dry pair rejected");++dryFocusedSuccesses;check(image(x.object)==image(wanted)&&image(s.object)==image(expected)&&image(c.object)==context,"new dry pair order/history differs");canaries(x);canaries(s);canaries(c);}
 }
 for(unsigned id=0;id<2;++id){Box<v::Drive1981MonoState> s;Box<v::Drive1981NeuralContext> c;prepare(s.object,c.object);dryFixture(s.object);dryOwner(s.object,id)={value(0x3f800001u),value(0x40000020u),128.f};v::Drive1981MonoState expected,pe;clone(expected,s.object);clone(pe,s.object);Box<Block> x;x.object.fill(1.f);auto wanted=x.object;auto legacy=x.object;const auto context=image(c.object);dryReference(wanted,expected);v::processDrive1981MonoBlock32(legacy.data(),pe);check(call([&]{return actual(x.object,s.object,c.object);}),"new dry fixed rational witness rejected");++dryFocusedSuccesses;
  check(image(x.object)==image(wanted)&&image(s.object)==image(expected)&&image(c.object)==context,"new dry rational witness A64/owner/context differs");check(word(x.object[0])==0x3f800001u&&word(x.object[1])==0x3f810001u&&word(legacy[1])==0x3f810002u,"new dry Mac/PE literal witness lost");const auto& gain=dryOwner(s.object,id);check(word(gain.current)==0x3fa00011u&&word(gain.target)==0x40000020u&&word(gain.remainingSamples)==0x42c00000u,"new dry literal endpoint/target/remaining differs");canaries(x);canaries(s);canaries(c);
 }
 // PE compatibility uses the same supplied finite dry states, not Mac outputs.
 for(unsigned id=0;id<2;++id)for(const auto& seed:seeds){v::Drive1981MonoState s;v::Drive1981NeuralContext c;prepare(s,c,Profile::windowsPe);dryFixture(s);dryOwner(s,id)=seed;v::Drive1981MonoState expected;clone(expected,s);const auto context=image(c);
  for(unsigned block=0;block<3;++block){auto x=audio(block);auto wanted=x;v::processDrive1981MonoBlock32(wanted.data(),expected);check(call([&]{return actual(x,s,c);}),"new dry checked PE rejected");check(image(x)==image(wanted)&&image(s)==image(expected)&&image(c)==context,"new dry checked PE changed legacy branch");}
 }
}
void dryFailures(){
 for(unsigned stop=0;stop<2;++stop)for(unsigned field=0;field<4;++field){Box<v::Drive1981MonoState> s;Box<v::Drive1981NeuralContext> c;prepare(s.object,c.object);dryFixture(s.object);s.object.dryMagnitude={.25f,.75f,33};s.object.dryPolarity={.875f,.375f,32.5f};auto& bad=dryOwner(s.object,stop);if(field==0)bad.current=value(0x7fc51515u);else if(field==1)bad.target=value(0x7fc51515u);else if(field==2)bad.remainingSamples=value(0x7fc51515u);else bad={std::numeric_limits<float>::max(),-std::numeric_limits<float>::max(),1};
  v::Drive1981MonoState expected;v::Drive1981NeuralContext ref;clone(expected,s.object);clone(ref,c.object);auto scratch=audio(0);d::processRingDelayBlock32(scratch.data(),expected.dryDelay);if(stop==1)dryA64(scratch,expected.dryMagnitude);reject(ref);Box<Block> x;x.object=audio(0);const auto input=image(x.object);check(!call([&]{return actual(x.object,s.object,c.object);}),"new dry poison/used-overflow accepted");check(image(x.object)==input&&image(s.object)==image(expected)&&image(c.object)==image(ref),"new dry false lost ring/accepted prefix or advanced suffix");
  const auto frozen=image(s.object);auto retry=audio(1);const auto retryInput=image(retry);check(!call([&]{return actual(retry,s.object,c.object);}),"new dry failure latch recovered");check(image(retry)==retryInput&&image(s.object)==frozen,"new dry latched retry wrote state");canaries(x);canaries(s);canaries(c);prepare(s.object,c.object);dryFixture(s.object);retry=audio(1);check(call([&]{return actual(retry,s.object,c.object);}),"new dry explicit prepare did not recover");
 }
 for(unsigned invalid=0;invalid<2;++invalid){v::Drive1981MonoState s;v::Drive1981NeuralContext c;prepare(s,c);dryFixture(s);auto x=audio(0);const auto input=image(x);const auto before=image(s);if(invalid==0){c.prepared=false;check(!call([&]{return actual(x,s,c);}),"new dry invalid prepared context accepted");}else{FpScope bad(std::uint64_t{1}<<22);check(!call([&]{return actual(x,s,c);}),"new dry unsupported FPCR accepted");}check(image(x)==input&&image(s)==before&&!c.prepared&&!c.supported,"new dry entry rejection wrote state");}
}
void dryNativeFixture(d::NativeSignalPath& path,unsigned stop,unsigned badChannel){for(unsigned ch=0;ch<2;++ch){auto& s=Native::drive(path,ch);dryFixture(s);s.dryMagnitude={.25f,.75f,33};s.dryPolarity={.875f,.375f,32.5f};}dryOwner(Native::drive(path,badChannel),stop).target=value(0x7fc51515u);}
void checkDryNativePrefix(d::NativeSignalPath& path,const FrozenOwners& before,unsigned stop,unsigned badChannel,const v::Drive1981MonoState& entry){
 auto& state=Native::drive(path,badChannel);auto first=entry.dryMagnitude;if(stop==1){auto scratch=audio(0);dryA64(scratch,first);}check(image(state.dryMagnitude)==image(first)&&image(state.dryPolarity)==image(entry.dryPolarity),"Native new dry accepted prefix differs");check(state.dryDelay.writeIndex==((entry.dryDelay.writeIndex+32u)&127u),"Native new dry ring prefix absent");check(image(state.wetMagnitude)==image(entry.wetMagnitude)&&image(state.wetPolarity)==image(entry.wetPolarity)&&image(state.dryMix)==image(entry.dryMix)&&image(state.wetMix)==image(entry.wetMix)&&image(state.recurrent)==image(entry.recurrent)&&image(timings(state))==image(timings(entry)),"Native new dry advanced unvisited suffix");check(!Native::driveContext(path,badChannel).supported&&!Native::driveContext(path,badChannel).prepared,"Native new dry context not rejected");if(badChannel==0)check(image(Native::drive(path,1))==before.drive[1]&&image(Native::protein(path,1))==before.protein[1],"Native new dry advanced later channel");else check(image(Native::drive(path,0))!=before.drive[0],"Native new dry lost prior channel prefix");
}
void dryNativeLifecycles(){
 auto p=parameters();p.drive1981.bypassed=p.protein.bypassed=true;
 auto path=std::make_unique<d::NativeSignalPath>();auto adapter=std::make_unique<d::NativeAudioAdapter>();
 for(unsigned stop=0;stop<2;++stop)for(unsigned ch=0;ch<2;++ch){path->prepare(48000,p);auto l=audio(0);auto r=audio(0,1);check(call([&]{return path->processStereoBlock32(l.data(),r.data());}),"new dry Native primer failed");dryNativeFixture(*path,stop,ch);const auto before=owners(*path);v::Drive1981MonoState entry;clone(entry,Native::drive(*path,ch));l=audio(1);r=audio(1,1);check(!call([&]{return path->processStereoBlock32(l.data(),r.data());}),"Native ignored new dry failure");check(zeros(l)&&zeros(r)&&!path->drivesProfileSupported(),"Native new dry false not silent/rejected");checkDryNativePrefix(*path,before,stop,ch,entry);const auto frozen=owners(*path);path->setParameters(p);l=audio(0);r=audio(0,1);check(!call([&]{return path->processStereoBlock32(l.data(),r.data());}),"Native new dry retry recovered");check(zeros(l)&&zeros(r)&&sameOwners(owners(*path),frozen),"Native new dry retry advanced");path->prepare(48000,p);check(path->drivesProfileSupported(),"Native new dry prepare did not recover");
  check(adapter->prepare(48000,p),"new dry Adapter prepare failed");Native::quantum(*adapter,audio(0),audio(0,1));check(adapter->supported(),"new dry Adapter primer failed");auto& inner=Native::path(*adapter);dryNativeFixture(inner,stop,ch);const auto adapterBefore=owners(inner);clone(entry,Native::drive(inner,ch));const auto from=image(Native::from(*adapter));const auto queued=Native::queued(*adapter);const auto ri=Native::readIndex(*adapter),wi=Native::writeIndex(*adapter);check(call([&]{Native::quantum(*adapter,audio(1),audio(1,1));return true;}),"new dry Adapter call failed");check(!adapter->supported()&&Native::rejected(*adapter)&&adapter->graphRejectedBlocks()==1,"Adapter new dry did not reject");checkDryNativePrefix(inner,adapterBefore,stop,ch,entry);check(image(Native::from(*adapter))==from&&Native::queued(*adapter)==queued&&Native::readIndex(*adapter)==ri&&Native::writeIndex(*adapter)==wi,"Adapter new dry reached FIFO/From48");check(zeros(Native::internal(*adapter)[0])&&zeros(Native::internal(*adapter)[1]),"Adapter new dry retained quantum");
  const auto afrozen=owners(inner);const auto to=image(Native::to(*adapter));const auto count=Native::count(*adapter);adapter->setParameters(p);for(unsigned i=0;i<64;++i){float left=1,right=1;check(call([&]{adapter->processStereoSample(audio(0)[i%32],audio(0,1)[i%32],left,right);return true;}),"new dry blocked Adapter call failed");check(word(left)==0&&word(right)==0,"new dry blocked Adapter output nonzero");}check(sameOwners(owners(inner),afrozen)&&image(Native::to(*adapter))==to&&image(Native::from(*adapter))==from&&Native::count(*adapter)==count&&Native::queued(*adapter)==queued&&Native::readIndex(*adapter)==ri&&Native::writeIndex(*adapter)==wi&&adapter->graphRejectedBlocks()==1,"new dry blocked Adapter advanced/recovered");check(adapter->prepare(48000,p)&&adapter->supported()&&!Native::rejected(*adapter)&&adapter->graphRejectedBlocks()==0,"new dry Adapter explicit prepare did not recover");
 }
}

}
int main(){try{
 (void)app::drive1981Bindings();(void)app::proteinBindings();
 for(auto modeBits:{std::uint64_t{0},std::uint64_t{1}<<24}){FpScope ambient(modeBits);const auto dryBefore=dryFocusedSuccesses;drySuccesses();check(dryFocusedSuccesses-dryBefore==65,"new dry focused success census differs");dryFailures();dryNativeLifecycles();directAliases<v::Drive1981NeuralContext>();directAliases<v::ProteinNeuralContext>();directGuards<v::Drive1981NeuralContext>();directGuards<v::ProteinNeuralContext>();distinctContexts();monoSuccesses<v::Drive1981MonoState,v::Drive1981NeuralContext>();monoSuccesses<v::ProteinMonoState,v::ProteinNeuralContext>();monoFailures<v::Drive1981MonoState,v::Drive1981NeuralContext>();monoFailures<v::ProteinMonoState,v::ProteinNeuralContext>();activeCases();unvisitedOwners<v::Drive1981MonoState,v::Drive1981NeuralContext>();unvisitedOwners<v::ProteinMonoState,v::ProteinNeuralContext>();nativeLifecycles();adapterLifecycles();check(fpcr()==modeBits,"test leaked ambient FPCR");}
 check(dryFocusedSuccesses==130,"new dry total focused success census differs");
 std::printf("MacDriveRemainingGainIntegrationTests: %u checks passed; nine prior plus two1981dry owners; FPCR0/FZ1; new dry OWN A64 witness\n",checks);return 0;
}catch(const std::exception& error){std::fprintf(stderr,"MacDriveRemainingGainIntegrationTests failed after %u checks: %s\n",checks,error.what());return 1;}}
