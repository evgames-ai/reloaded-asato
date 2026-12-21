// Written-only OWN integration tests. No reference render, actual cosf calls or
// Source cold claim. The unchanged processing leaf is already separately tested.
#include "MacTransposeBindingIdentity.h"
#include "../dsp/NativeAudioAdapter.hpp"
#include "TransposeMacFilterWords.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>

namespace transpose_integration_alloc {std::atomic<std::uint64_t> calls{0};}
void* operator new(std::size_t n){transpose_integration_alloc::calls.fetch_add(1);if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void* operator new(std::size_t n,std::align_val_t a){transpose_integration_alloc::calls.fetch_add(1);void* p=nullptr;if(!::posix_memalign(&p,static_cast<std::size_t>(a),n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n,std::align_val_t a){return ::operator new(n,a);}
void operator delete(void* p)noexcept{std::free(p);}void operator delete[](void* p)noexcept{std::free(p);}
void operator delete(void* p,std::size_t)noexcept{std::free(p);}void operator delete[](void* p,std::size_t)noexcept{std::free(p);}
void operator delete(void* p,std::align_val_t)noexcept{std::free(p);}void operator delete[](void* p,std::align_val_t)noexcept{std::free(p);}
void operator delete(void* p,std::size_t,std::align_val_t)noexcept{std::free(p);}void operator delete[](void* p,std::size_t,std::align_val_t)noexcept{std::free(p);}

namespace reloaded::dsp {
struct NativeMacTransposeIntegrationTestAccess {
    static auto& state(NativeSignalPath& p,unsigned ch){return (*p.pitch)[ch];}
    static auto& context(NativeSignalPath& p,unsigned ch){return p.transposeProcessing[ch];}
    static bool latched(const NativeSignalPath& p){return p.transposeProcessingLatched;}
    static NativeSignalPath& path(NativeAudioAdapter& a){return a.path;}
};
}
namespace {
namespace app=reloaded::app;namespace dsp=reloaded::dsp;namespace t=dsp::transpose;
using Profile=t::TransposeProcessingProfile;using Access=dsp::NativeMacTransposeIntegrationTestAccess;
using Block=std::array<float,32>;
unsigned checks=0,ownerBlocks=0,nativeBlocks=0,leafFailures=0;
void check(bool ok,const char* s){++checks;if(!ok)throw std::runtime_error(s);}
std::uint32_t word(float x){std::uint32_t u;std::memcpy(&u,&x,4);return u;}
float value(std::uint32_t u){float x;std::memcpy(&x,&u,4);return x;}
std::uint64_t fpcr(){std::uint64_t u;asm volatile("mrs %0, fpcr":"=r"(u)::"memory");return u;}
void fpcr(std::uint64_t u){asm volatile("msr fpcr, %0\nisb"::"r"(u):"memory");}
struct FpScope {std::uint64_t saved=fpcr();explicit FpScope(std::uint64_t u){fpcr(u);}~FpScope(){fpcr(saved);}};
template<std::size_t N>void same(const std::array<float,N>& a,const std::array<float,N>& b){for(unsigned i=0;i<N;++i)check(word(a[i])==word(b[i]),"float words differ");}
void same(float a,float b){check(word(a)==word(b),"float scalar differs");}
struct Trace {std::array<std::uint32_t,2048> angles{};unsigned calls=0;int failAt=-1;float output=.25f;};
bool scripted(void* context,float angle,float& output)noexcept {
    auto& t=*static_cast<Trace*>(context);const auto i=t.calls++;
    if(i>=t.angles.size())return false;t.angles[i]=word(angle);
    if(int(i)==t.failAt)return false;output=t.output;return true;
}
t::mac::CosineProvider provider(Trace& trace){return {scripted,&trace};}
Block input(unsigned n){Block b;for(unsigned i=0;i<32;++i)b[i]=float(int((i+5*n)%37)-18)*0x1p-8f;return b;}
void coefficients(const t::TransposeFilterBank& f){
    for(unsigned i=0;i<4;++i){const auto& b=f.stages[i];const auto& w=transpose_filter_expectation::coefficients[i];
        const std::array<float,5> a{{b.b0,b.b1,b.b2,b.a1,b.a2}};
        for(unsigned j=0;j<5;++j)check(word(a[j])==w[j],"mapped Mac filter coefficient differs");
        check(word(f.roots[i])==transpose_filter_expectation::roots[i],"mapped Mac root differs");}
}
void same(const dsp::GainState& a,const dsp::GainState& b){same(a.current,b.current);same(a.target,b.target);same(a.remainingSamples,b.remainingSamples);}
void same(const dsp::amps::AmpParameterRamp& a,const dsp::amps::AmpParameterRamp& b){
    check(a.mode==b.mode&&a.steps==b.steps&&a.remaining==b.remaining&&a.dirty==b.dirty,"parameter ramp integer differs");
    same(a.target,b.target);same(a.current,b.current);same(a.increment,b.increment);
}
void sameKernel(const t::TransposeKernelState& a,const t::TransposeKernelState& b){
    same(a.ring,b.ring);same(a.filtered,b.filtered);same(a.decimated,b.decimated);same(a.original,b.original);
    check(a.writeIndex==b.writeIndex&&a.reserved==b.reserved,"kernel write index differs");
    const auto& x=a.reader;const auto& y=b.reader;
    check(x.ring==a.ring.data()&&y.ring==b.ring.data(),"state ring not bound to its owner");
    check(x.remaining==y.remaining&&x.ringSize==y.ringSize&&x.readIndex==y.readIndex&&x.capturedPeriod==y.capturedPeriod
          &&x.backwards==y.backwards&&x.speedInteger==y.speedInteger,"reader integers differ");
    same(x.inverseLength,y.inverseLength);same(x.readFraction,y.readFraction);same(x.capturedFraction,y.capturedFraction);
    same(x.speedFraction,y.speedFraction);same(x.desiredRatio,y.desiredRatio);
    check(a.filters.reserved==b.filters.reserved,"filter reserved differs");same(a.filters.roots,b.filters.roots);
    for(unsigned i=0;i<4;++i){const auto& m=a.filters.stages[i];const auto& n=b.filters.stages[i];
        same(std::array<float,9>{{m.b0,m.b1,m.b2,m.a1,m.a2,m.z1,m.z2,m.reserved0,m.reserved1}},
             std::array<float,9>{{n.b0,n.b1,n.b2,n.a1,n.a2,n.z1,n.z2,n.reserved0,n.reserved1}});}
    check(a.detector.signs==b.detector.signs&&a.detector.differences==b.detector.differences,"detector history differs");
    same(a.detector.incoming,b.detector.incoming);
    check(a.detector.signWord==b.detector.signWord&&a.detector.incomingCount==b.detector.incomingCount
          &&a.detector.selectedLag==b.detector.selectedLag&&a.detector.periodSamples==b.detector.periodSamples,"detector counters differ");
    same(a.detector.confidence,b.detector.confidence);same(a.detector.periodFraction,b.detector.periodFraction);
    check(a.periodCache==b.periodCache&&a.processingPeriod==b.processingPeriod,"period caches differ");
    same(a.fractionCache,b.fractionCache);same(a.processingFraction,b.processingFraction);
    same(a.semitones,b.semitones);same(a.cents,b.cents);same(a.ratio,b.ratio);same(a.blend,b.blend);
}
void sameOwner(const t::TransposeState& a,const t::TransposeState& b){
    sameKernel(a.kernel,b.kernel);same(a.processedFade,b.processedFade);same(a.dryFade,b.dryFade);
    same(a.transitionTiming.sampleRate,b.transitionTiming.sampleRate);same(a.transitionTiming.smoothingMilliseconds,b.transitionTiming.smoothingMilliseconds);
    check(a.currentDry==b.currentDry&&a.requestedDry==b.requestedDry&&a.transitionPending==b.transitionPending
          &&a.alignmentSamples==b.alignmentSamples&&a.alignmentWrite==b.alignmentWrite,"outer state differs");
    same(a.dryRing,b.dryRing);same(a.publicSemitones,b.publicSemitones);
    for(unsigned i=0;i<3;++i)same(a.kernelParameters[i],b.kernelParameters[i]);
}
template<class F>bool noalloc(F f){const auto n=transpose_integration_alloc::calls.load(),fp=fpcr();const bool ok=f();
    check(n==transpose_integration_alloc::calls.load(),"processing allocated via C++ new");check(fpcr()==fp,"processing changed FPCR");return ok;}
void referenceOuter(float* audio,t::TransposeState& s,const Block& dryInput){
    auto dry=dryInput;
    for(unsigned i=0;i<32;++i){const unsigned read=(s.alignmentWrite-s.alignmentSamples)&127u;
        s.dryRing[s.alignmentWrite]=dry[i];dry[i]=s.dryRing[read];s.alignmentWrite=(s.alignmentWrite+1)&127u;}
    dsp::processGainBlock32(dry.data(),s.dryFade);dsp::processGainBlock32(audio,s.processedFade);
    for(unsigned i=0;i<32;++i)audio[i]=dry[i]+audio[i];
    const auto done=[](const dsp::GainState& g){return std::fabs(g.target-g.current)<=1.e-5f||g.remainingSamples<=0.f;};
    if(s.currentDry){if(!s.requestedDry&&done(s.dryFade)){s.currentDry=0;s.transitionPending=0;dsp::setGainTarget(s.processedFade,s.transitionTiming,1.f);}if(s.currentDry)return;}
    if(s.requestedDry&&done(s.processedFade)){s.currentDry=s.requestedDry;s.transitionPending=0;dsp::setGainTarget(s.dryFade,s.transitionTiming,1.f);}
}
void ownerDispatchAndContinuity(){
    auto actual=std::make_unique<t::TransposeState>(),expected=std::make_unique<t::TransposeState>();
    Trace trace,reference;t::TransposeProcessingContext context;
    check(t::prepareTranspose48k(*actual,4,Profile::experimentalMacKernel,provider(trace),context),"explicit Mac owner prepare rejected");
    check(t::prepareTranspose48k(*expected,4),"legacy OWN fixture prepare rejected");
    // Independent literal expectation table from Root map, not candidate helper.
    for(unsigned i=0;i<4;++i){auto& b=expected->kernel.filters.stages[i];const auto& w=transpose_filter_expectation::coefficients[i];
        b.b0=value(w[0]);b.b1=value(w[1]);b.b2=value(w[2]);b.a1=value(w[3]);b.a2=value(w[4]);expected->kernel.filters.roots[i]=value(transpose_filter_expectation::roots[i]);}
    sameOwner(*actual,*expected);coefficients(actual->kernel.filters);check(trace.calls==0,"prepare invoked cosine/warmup");
    for(unsigned block=0;block<9;++block){
        if(block==2||block==5){const int semitones=block==2?0:-5;
            check(t::setTransposeSemitones(*actual,semitones,context)&&t::setTransposeSemitones(*expected,semitones),"public snapshot rejected");}
        auto a=input(block),b=a;const auto dry=b;
        check(noalloc([&]{return t::processTransposeBlock32(a.data(),*actual,context);}),"Mac owner block rejected");
        t::advanceTransposeParameters(*expected);
        check(t::mac::processMacTransposeKernelBlock32(b.data(),expected->kernel,provider(reference)),"qualified-leaf reference rejected");
        referenceOuter(b.data(),*expected,dry);same(a,b);sameOwner(*actual,*expected);coefficients(actual->kernel.filters);
        check(trace.calls==reference.calls&&trace.angles==reference.angles,"dispatch count/angle differs from one leaf per block");++ownerBlocks;
    }
    auto old=std::make_unique<t::TransposeState>(),wrapped=std::make_unique<t::TransposeState>();t::TransposeProcessingContext pe;
    check(t::prepareTranspose48k(*old,3)&&t::prepareTranspose48k(*wrapped,3,Profile::windowsPe,provider(trace),pe),"PE prepare wrapper rejected");
    sameOwner(*old,*wrapped);const auto calls=trace.calls;
    for(unsigned block=0;block<5;++block){if(block==2){check(t::setTransposeSemitones(*old,-2)&&t::setTransposeSemitones(*wrapped,-2,pe),"PE snapshot rejected");}
        auto a=input(block),b=a;t::processTransposeBlock32(a.data(),*old);
        check(t::processTransposeBlock32(b.data(),*wrapped,pe),"PE delegated process rejected");same(a,b);sameOwner(*old,*wrapped);++ownerBlocks;}
    check(trace.calls==calls,"PE invoked Mac provider");
}
dsp::NativeSignalParameters portable(){dsp::NativeSignalParameters p;p.ampEnabled=false;p.cabinetEnabled=false;p.postEffectsEnabled=false;
    p.pedalsEnabled=false;p.gateEnabled=false;p.tuner.enabled=0.f;return p;}
dsp::NativeSignalParameters bound(Trace& a,Trace& b){auto p=portable();p.transposeProfile=Profile::experimentalMacKernel;
    p.transposeCosineProviders={{provider(a),provider(b)}};return p;}
void silence(const Block& a,const Block& b){for(unsigned i=0;i<32;++i)check(word(a[i])==0&&word(b[i])==0,"rejected Native quantum leaked audio");}
void nativeChannelsAndFailure(){
    for(bool macGains:std::array<bool,2>{{false,true}})for(unsigned failing=0;failing<2;++failing){
        std::array<Trace,2> trace;auto p=bound(trace[0],trace[1]);p.transposeSemitones=4;
        if(macGains)p.gainProfile=dsp::NativeGainProfile::experimentalMacGraph;
        auto native=std::make_unique<dsp::NativeSignalPath>();native->prepare(48000.f,p);
        check(native->transposeProfileSupported(),"Native explicit transpose prepare rejected");
        for(unsigned ch=0;ch<2;++ch){coefficients(Access::state(*native,ch).kernel.filters);
            check(Access::context(*native,ch).profile==Profile::experimentalMacKernel,"Native chose wrong channel profile");check(trace[ch].calls==0,"Native prepare called cosine");}
        auto left=input(0),right=input(1);check(noalloc([&]{return native->processStereoBlock32(left.data(),right.data());}),"Native stereo Mac dispatch rejected");
        check(trace[0].calls==32&&trace[1].calls==32,"both Native channels not dispatched once");++nativeBlocks;
        std::array<unsigned char,sizeof(t::TransposeState)> before{};std::memcpy(before.data(),&Access::state(*native,0),before.size());
        native->setParameters(p);native->setParameters(p);
        check(std::memcmp(before.data(),&Access::state(*native,0),before.size())==0&&trace[0].calls==32,"duplicate snapshot restarted owner");
        trace[failing].failAt=int(trace[failing].calls);left=input(2);right=input(3);
        check(!noalloc([&]{return native->processStereoBlock32(left.data(),right.data());}),"Native provider failure accepted");
        silence(left,right);check(!native->transposeProfileSupported()&&Access::latched(*native),"Native failed leaf did not latch");++leafFailures;
        const auto stopped0=trace[0].calls,stopped1=trace[1].calls;
        std::memcpy(before.data(),&Access::state(*native,failing),before.size());trace[failing].failAt=-1;
        native->setParameters(p);auto changed=p;changed.equalizerProfile=dsp::NativeEqProfile::macArm64;native->setParameters(changed);
        native->recoverFromNonFinite();
        check(std::memcmp(before.data(),&Access::state(*native,failing),before.size())==0,"snapshot/other-profile/NaN recovery reset failed owner");
        left=input(4);right=input(5);check(!native->processStereoBlock32(left.data(),right.data()),"latched Native block accepted");silence(left,right);
        check(trace[0].calls==stopped0&&trace[1].calls==stopped1,"latched Native called provider again");
        native->prepare(48000.f,p);check(native->transposeProfileSupported(),"explicit Native prepare did not recover");
        for(unsigned ch=0;ch<2;++ch)coefficients(Access::state(*native,ch).kernel.filters);
        left=input(6);right=input(7);check(native->processStereoBlock32(left.data(),right.data()),"reprepared Native block rejected");++nativeBlocks;
    }
}
void adapterLatch(){
    for(unsigned failing=0;failing<2;++failing){std::array<Trace,2> trace;trace[failing].failAt=0;
        auto p=bound(trace[0],trace[1]);auto adapter=std::make_unique<dsp::NativeAudioAdapter>();
        check(adapter->prepare(48000.f,p),"valid adapter prepare rejected");
        for(unsigned i=0;i<64&&adapter->graphRejectedBlocks()==0;++i){float l,r;adapter->processStereoSample(.125f,-.25f,l,r);}
        check(adapter->graphRejectedBlocks()==1&&!adapter->supported(),"real leaf failure did not reject adapter");++leafFailures;
        auto& path=Access::path(*adapter);check(Access::latched(path),"adapter Native owner not latched");
        const auto calls0=trace[0].calls,calls1=trace[1].calls;
        const auto write0=Access::state(path,0).kernel.writeIndex,write1=Access::state(path,1).kernel.writeIndex;
        const auto remaining0=Access::state(path,0).kernel.reader.remaining,remaining1=Access::state(path,1).kernel.reader.remaining;
        trace[failing].failAt=-1;
        // Concrete V12 loophole: changing resampling called prepare even after
        // graph rejection. Neither this nor generic NaN recovery may reset it.
        auto pendingPe=p;pendingPe.transposeProfile=Profile::windowsPe;
        adapter->setParameters(pendingPe);
        check(Access::latched(path)&&!adapter->supported(),"pending PE snapshot cleared Mac epoch latch");
        auto changed=pendingPe;changed.resamplingProfile=dsp::NativeResamplingProfile::macArm64;
        adapter->setParameters(changed);path.recoverFromNonFinite();adapter->setParameters(p);
        check(!adapter->supported()&&adapter->graphRejectedBlocks()==1&&!path.transposeProfileSupported(),"policy snapshot/NaN recovery bypassed adapter latch");
        check(Access::state(path,0).kernel.writeIndex==write0&&Access::state(path,1).kernel.writeIndex==write1
              &&Access::state(path,0).kernel.reader.remaining==remaining0&&Access::state(path,1).kernel.reader.remaining==remaining1,"failed adapter owner reprepared implicitly");
        for(unsigned i=0;i<128;++i){float l=1,r=1;adapter->processStereoSample(.125f,-.25f,l,r);check(word(l)==0&&word(r)==0,"latched adapter leaked queued audio");}
        check(trace[0].calls==calls0&&trace[1].calls==calls1,"latched adapter invoked provider");
        check(adapter->prepare(48000.f,p)&&adapter->supported()&&adapter->graphRejectedBlocks()==0,"explicit adapter prepare failed recovery");
        for(unsigned i=0;i<96;++i){float l,r;adapter->processStereoSample(.125f,-.25f,l,r);check(std::isfinite(l)&&std::isfinite(r),"recovered adapter nonfinite");}
        check(adapter->supported()&&trace[0].calls>calls0&&trace[1].calls>calls1,"recovered adapter did not process both channels");
        for(unsigned ch=0;ch<2;++ch)coefficients(Access::state(path,ch).kernel.filters);
    }
}
void configurationRejectionAndPE(){
    std::array<Trace,2> trace;const auto good=bound(trace[0],trace[1]);auto adapter=std::make_unique<dsp::NativeAudioAdapter>();
    for(unsigned ch=0;ch<2;++ch)for(bool analysis:std::array<bool,2>{{false,true}}){auto bad=good;bad.transposeCosineProviders[ch].evaluate=nullptr;
        check(!adapter->prepare(48000.f,bad,analysis)&&!adapter->supported()&&adapter->graphRejectedBlocks()==0,"missing provider accepted until audio");
        adapter->setParameters(good);check(!adapter->supported(),"snapshot recovered failed provider prepare");}
    auto unknown=good;unknown.transposeProfile=static_cast<Profile>(255);check(!adapter->prepare(48000.f,unknown),"unknown Transpose profile fell back");
    auto native=std::make_unique<dsp::NativeSignalPath>();native->prepare(32000.f,good);check(!native->transposeProfileSupported(),"wrong actual Mac rate prepared");
    native->prepare(48000.f,good);auto swapped=good;Trace other;swapped.transposeCosineProviders[1]=provider(other);native->setParameters(swapped);
    check(!native->transposeProfileSupported()&&Access::latched(*native),"provider identity changed without prepare");native->setParameters(good);
    check(!native->transposeProfileSupported(),"restored identity recovered latch");native->prepare(48000.f,good);check(native->transposeProfileSupported(),"provider latch explicit recovery failed");
    // PE controls keep their original Native setter behavior, separately from
    // Mac profile/provider epochs. Nonempty unused Mac providers are ignored.
    auto pe=portable();pe.transposeCosineProviders=good.transposeCosineProviders;pe.transposeSemitones=3;
    native->prepare(48000.f,pe);const auto calls0=trace[0].calls,calls1=trace[1].calls;
    auto legacy=std::make_unique<t::TransposeState>();check(t::prepareTranspose48k(*legacy,3),"PE direct fixture rejected");
    for(unsigned ch=0;ch<2;++ch)sameOwner(Access::state(*native,ch),*legacy);
    auto invalid=pe;invalid.transposeSemitones=13;native->setParameters(invalid);check(!native->transposeProfileSupported(),"invalid PE control accepted");
    native->setParameters(pe);check(native->transposeProfileSupported()&&!Access::latched(*native),"valid PE controls lost legacy recovery");
    auto left=input(0),right=input(1);check(native->processStereoBlock32(left.data(),right.data()),"PE Native process rejected");
    check(trace[0].calls==calls0&&trace[1].calls==calls1,"PE selected Mac provider/data path");
}
void actualBinderAndIdentity(){
    const dsp::NativeSignalParameters raw{};check(raw.transposeProfile==Profile::windowsPe,"generic default changed from PE");
    for(const auto& p:raw.transposeCosineProviders)check(!p.evaluate&&!p.context,"generic provider auto-selected");
    reloaded::contracts::ParameterCatalog catalogue;reloaded::contracts::PresetDocument document;
    check(document.createDefaults(catalogue).wasOk(),"OWN binder default model rejected");
    const auto first=app::nativeParametersFromPreset(document),second=app::nativeParametersFromPreset(document);
    const auto a=app::transpose_identity_test::bindingFromA(),b=app::transpose_identity_test::bindingFromB();
    const auto factory=app::mac_transpose::cosineProviders();
    check(first.transposeProfile==Profile::experimentalMacKernel&&a.profile==first.transposeProfile&&b.profile==first.transposeProfile,"real binder did not select Mac profile");
    for(unsigned ch=0;ch<2;++ch){const auto& p=first.transposeCosineProviders[ch];
        check(p.evaluate==app::mac_transpose::hostCosf&&p.context==nullptr,"binder did not explicitly supply host cosf");
        check(t::sameTransposeCosineProvider(p,second.transposeCosineProviders[ch])&&t::sameTransposeCosineProvider(p,a.providers[ch])
              &&t::sameTransposeCosineProvider(p,b.providers[ch])&&t::sameTransposeCosineProvider(p,factory[ch]),"provider identity differs across real binder TUs");}
}
} // namespace
int main(){const auto original=fpcr();try{
    for(auto mode:std::array<std::uint64_t,2>{{0,std::uint64_t{1}<<24}}){FpScope fp(mode);
        actualBinderAndIdentity();ownerDispatchAndContinuity();nativeChannelsAndFailure();adapterLatch();configurationRejectionAndPE();check(fpcr()==mode,"test group changed FPCR");}
    check(fpcr()==original,"harness did not restore caller FPCR");
    std::printf("{\"passed\":true,\"checks\":%u,\"fp_domains\":2,\"translation_units\":3,\"owner_blocks\":%u,\"native_blocks\":%u,\"real_leaf_failures\":%u}\n",checks,ownerBlocks,nativeBlocks,leafFailures);return 0;
}catch(const std::exception& e){fpcr(original);std::fprintf(stderr,"check %u: %s\n",checks,e.what());return 1;}}
