#pragma once
#include "NativeAudioAdapter.hpp"
#include "timefx/late/RecoveredLatePreparation.hpp"
#include "timefx/late/mac/RecoveredMacReverbProcessing.hpp"
#include "timefx/tape/RecoveredTapePrimitives.hpp"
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

namespace reloaded::dsp::timefx::late {
struct MacReverbIntegrationTestAccess {
    static auto& object(RecoveredReverb& p){return *p.object_;}
    static auto& context(RecoveredReverb& p){return p.processing_;}
    static ReverbProcessingState& frame(RecoveredReverb& p){return *reinterpret_cast<ReverbProcessingState*>(p.object_->bytes.data()+0x1c0);}
};
}
namespace reloaded::dsp::timefx::tape {
struct MacTapeIntegrationTestAccess {static auto& delay(RecoveredTapeDelay& p){return p.object.dsp;}};
}
namespace reloaded::dsp {
struct NativeMacReverbIntegrationTestAccess {
    static auto& owner(NativeSignalPath& p){return *p.reverb;}
    static auto& tape(NativeSignalPath& p){return *p.tapeDelay;}
    static auto& path(NativeAudioAdapter& p){return p.path;}
    static const auto& from(NativeAudioAdapter& p,unsigned c){return p.fromInternal[c];}
    static const auto& queue(NativeAudioAdapter& p){return p.outputQueue;}
    static auto queued(NativeAudioAdapter& p){return p.queued;}
    static auto read(NativeAudioAdapter& p){return p.readIndex;}
    static auto write(NativeAudioAdapter& p){return p.writeIndex;}
    static bool pending(NativeAudioAdapter& p){return p.parametersPending;}
    static bool rejected(NativeAudioAdapter& p){return p.graphRejected;}
    static void quantum(NativeAudioAdapter& p){for(auto& c:p.internal)c.fill(0.f);p.internalCount=32;p.processInternalBlock();}
};
}
namespace reverb_test {
namespace d=reloaded::dsp;
namespace l=d::timefx::late;
namespace t=d::timefx::tape;
using Access=l::MacReverbIntegrationTestAccess;
using Native=d::NativeMacReverbIntegrationTestAccess;
using Block=std::array<float,32>;
using Profile=l::ReverbProcessingProfile;
inline unsigned checks=0;
inline std::atomic<unsigned long long> allocations{0},deallocations{0};
inline void check(bool ok,const char* text){++checks;if(!ok)throw std::runtime_error(text);}
inline float value(std::uint32_t bits){float result;std::memcpy(&result,&bits,4);return result;}
inline std::uint32_t word(float v){std::uint32_t result;std::memcpy(&result,&v,4);return result;}
template<class T>auto image(const T& object){static_assert(std::is_trivially_copyable_v<T>);std::array<unsigned char,sizeof(T)> result;std::memcpy(result.data(),&object,sizeof(T));return result;}
inline std::uint64_t fpcr(){std::uint64_t value;asm volatile("mrs %0,fpcr":"=r"(value)::"memory");return value;}
inline void fpcr(std::uint64_t value){asm volatile("msr fpcr,%0\nisb"::"r"(value):"memory");}
struct FpScope {std::uint64_t saved=fpcr();explicit FpScope(std::uint64_t mode){fpcr(mode);}~FpScope(){fpcr(saved);}};
template<class F>bool call(F function){const auto n=allocations.load(),del=deallocations.load(),fp=fpcr();const bool result=function();check(allocations.load()==n&&deallocations.load()==del,"processing changed C++ new/delete");check(fpcr()==fp,"processing changed FPCR");return result;}
// Separate boxed blocks make accidental32-frame overruns observable.
struct GuardedAudio {
    std::array<std::uint32_t,4> before;
    Block left;
    std::array<std::uint32_t,4> middle;
    Block right;
    std::array<std::uint32_t,4> after;
};
inline GuardedAudio audio(unsigned block=0){GuardedAudio a{};a.before.fill(0x13579bdf);a.middle.fill(0x55aa33cc);a.after.fill(0x2468ace0);for(unsigned i=0;i<32;++i){a.left[i]=float(int((i*7+block*3)%31)-15)*0x1p-9f;a.right[i]=float(int((i*11+block*5)%23)-11)*0x1p-10f;}return a;}
inline void canaries(const GuardedAudio& a){for(auto x:a.before)check(x==0x13579bdf,"audio prefix");for(auto x:a.middle)check(x==0x55aa33cc,"audio middle");for(auto x:a.after)check(x==0x2468ace0,"audio suffix");}
template<class T>T& at(l::ReverbProcessingState& s,std::size_t offset){return *reinterpret_cast<T*>(s.bytes.data()+offset);}
template<class T>T& at(std::uint8_t* s,std::size_t offset){return *reinterpret_cast<T*>(s+offset);}
struct FilterRef {std::array<float,5>* coefficients;std::array<float,4>* history;float* scale;std::array<float*,4> metadata;std::uint32_t* type;};
template<class F>FilterRef filterRef(F& f){return {&f.coefficients,&f.history,&f.scale,{{&f.sampleRate,&f.frequency,&f.q,&f.gain}},&f.type};}
inline std::array<FilterRef,26> filters(l::ReverbProcessingState& s){
    std::array<FilterRef,26> result{};unsigned n=0;
    for(auto offset:{0x228u,0x40u})for(auto& f:at<t::TapeStereoBand>(s,offset).filters)result[n++]=filterRef(f);
    auto& a=at<l::LateNetworkAState>(s,0xad0);for(auto& f:a.filters)result[n++]=filterRef(f);
    auto* selection=s.bytes.data()+0x450;auto* ap=selection+0x240;auto* bp=selection+0x33ae0;
    for(auto offset:{0x200u,0x140u,0x80u})for(unsigned c=0;c<2;++c)result[n++]=filterRef(at<l::LateFilter>(ap,offset+c*60));
    for(auto offset:{0x2d238u,0x2d178u})for(unsigned c=0;c<2;++c)result[n++]=filterRef(at<l::LateFilter>(bp,offset+c*60));
    for(auto& f:at<l::LateNetworkBState>(bp,0x140).filters)result[n++]=filterRef(f);
    check(n==result.size(),"filter inventory");return result;
}
struct GainRef {float *fs,*ms,*current,*target,*remaining;};
template<class G>GainRef gainRef(G& g){return {&g.sampleRate,&g.milliseconds,&g.current,&g.target,&g.remaining};}
inline std::array<GainRef,14> gains(l::ReverbProcessingState& s){
    auto* q=s.bytes.data()+0x450;auto* a=q+0x240;
    return {{gainRef(at<l::LateSourceGain20>(s,0x92408)),gainRef(at<l::LateSourceGain20>(s,0x61a6c)),gainRef(at<l::LateSourceGain20>(s,0x61a80)),gainRef(at<t::TapeStereoBand>(s,0x228).gain),gainRef(at<t::TapeStereoBand>(s,0x40).gain),gainRef(at<l::LateSourceGain20>(s,0x923f4)),gainRef(at<l::LateSourceGain20>(s,0x92420)),gainRef(at<l::LateSourceGain20>(s,0x92434)),gainRef(at<l::LateSourceGain20>(a,0x332ac)),gainRef(at<l::LateSourceGain20>(a,0x332c0)),gainRef(at<l::LateSourceGain20>(q,0x60d9c)),gainRef(at<l::LateSourceGain20>(q,0x60db0)),gainRef(at<l::LateSourceGain20>(q,0x611d0)),gainRef(at<l::LateSourceGain20>(q,0x611e4))}};
}
inline l::ReverbSettings settings(unsigned mode=0){l::ReverbSettings s;s.active=true;s.mode=mode;return s;}
inline void prepare(l::ReverbProcessingContext& c){check(l::prepareReverbProcessing(Profile::experimentalMacPrimitives,48000.f,c),"Mac metadata prepare");}
inline void suppliedFixture(l::ReverbProcessingState& s,unsigned mode){
    auto ff=filters(s);for(unsigned id=0;id<ff.size();++id){*ff[id].coefficients={{value(0x3f000000u+id*0x1000u),.125f,-.0625f,.125f,-.03125f}};*ff[id].history={{float(id+1)*0x1p-11f,-float(id+1)*0x1p-12f,value(0x7fc01100u+id),value(0xff800000)}};*ff[id].scale=1.f;for(unsigned k=0;k<4;++k)*ff[id].metadata[k]=value(0x7fc03300u+id*4+k);*ff[id].type=0xface0000u+id;}
    auto gg=gains(s);for(unsigned id=0;id<gg.size();++id){*gg[id].fs=value(0x7fc02200u+id);*gg[id].ms=value(0x7f800000);*gg[id].current=value(0x3f200000u+id*0x400u);*gg[id].target=value(0x3f200000u+id*0x400u+488u);*gg[id].remaining=960.f+32.f*float(id);}
    auto* q=s.bytes.data()+0x450;at<std::int32_t>(q,0x611fc)=int(mode);at<std::int32_t>(q,0x611f8)=int(mode);at<std::uint8_t>(q,0x61200)=0;
    for(auto pair:{std::array<unsigned,2>{0x92448,0x9244c},{0x61a94,0x61a98},{0x450+0x61208,0x450+0x61210},{0x450+0x240+0x332d4,0x450+0x240+0x332d8},{0x450+0x60dc4,0x450+0x60dc8}}){at<std::uint32_t>(s,pair[0])=0;at<std::uint32_t>(s,pair[1])=125;}
}
inline d::NativeSignalParameters parameters(){d::NativeSignalParameters p;p.reverbProcessingProfile=Profile::experimentalMacPrimitives;p.gateEnabled=p.ampEnabled=p.cabinetEnabled=p.pedalsEnabled=false;p.postEffectsEnabled=true;p.tapeDelay.active=false;p.reverb=settings();return p;}
} // namespace reverb_test

// Each executable is independent; no allocator replacement enters the DSP lib.
inline void* reverbTestAllocate(std::size_t n,std::size_t alignment=0){++reverb_test::allocations;void* p=nullptr;if(alignment){if(::posix_memalign(&p,alignment,n?n:1))p=nullptr;}else p=std::malloc(n?n:1);if(!p)throw std::bad_alloc();return p;}
void* operator new(std::size_t n){return reverbTestAllocate(n);}void* operator new[](std::size_t n){return reverbTestAllocate(n);}
void* operator new(std::size_t n,std::align_val_t a){return reverbTestAllocate(n,std::size_t(a));}void* operator new[](std::size_t n,std::align_val_t a){return reverbTestAllocate(n,std::size_t(a));}
void operator delete(void* p)noexcept{++reverb_test::deallocations;std::free(p);}void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete(void* p,std::align_val_t)noexcept{::operator delete(p);}void operator delete[](void* p,std::align_val_t)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t,std::align_val_t)noexcept{::operator delete(p);}void operator delete[](void* p,std::size_t,std::align_val_t)noexcept{::operator delete(p);}
