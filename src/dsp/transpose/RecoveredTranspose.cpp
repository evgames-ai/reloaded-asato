#include "RecoveredTranspose.hpp"
#include <cmath>
#include <cstring>
namespace reloaded::dsp::transpose {
namespace {
bool finished(const GainState& s)noexcept{return std::fabs(s.target-s.current)<=1.e-5f||s.remainingSamples<=0.f;}
void initialise(amps::AmpParameterRamp& p,float value)noexcept{p={};p.target=p.current=value;p.dirty=0;}
}
bool prepareTranspose48k(TransposeState& s,int semitones)noexcept{
    if(semitones< -12||semitones>12)return false;
    s=TransposeState{};prepareTransposeKernel48k(s.kernel,float(semitones));
    s.currentDry=s.requestedDry=semitones==0?1u:0u;
    const float dry=float(s.currentDry),wet=s.currentDry?0.f:1.f;
    s.processedFade={wet,wet,0.f};s.dryFade={dry,dry,0.f};
    initialise(s.publicSemitones,float(semitones));
    initialise(s.kernelParameters[0],float(semitones));initialise(s.kernelParameters[1],0.f);initialise(s.kernelParameters[2],1.f);
    return true;
}
bool setTransposeSemitones(TransposeState& s,int semitones)noexcept{
    if(semitones< -12||semitones>12)return false;
    amps::setAmpParameterTarget(s.publicSemitones,float(semitones));return true;
}
void requestTransposeSemitones(TransposeState& s,float semitones)noexcept{
    amps::setAmpParameterTarget(s.kernelParameters[0],semitones);
    if(s.transitionPending){
        if(s.currentDry&&!s.requestedDry){s.currentDry=0;s.transitionPending=0;setGainTarget(s.processedFade,s.transitionTiming,1.f);}
        if(!s.currentDry&&s.requestedDry){s.currentDry=s.requestedDry;s.transitionPending=0;setGainTarget(s.dryFade,s.transitionTiming,1.f);}
        s.transitionPending=0;
    }
    const unsigned next=std::round(semitones)==0.f?1u:0u;
    if(next==s.requestedDry)return;s.requestedDry=next;
    if(s.currentDry&&!next)setGainTarget(s.dryFade,s.transitionTiming,0.f);
    if(!s.currentDry&&next)setGainTarget(s.processedFade,s.transitionTiming,0.f);
    s.transitionPending=1;
}
void advanceTransposeParameters(TransposeState& s)noexcept{
    float value;
    if(amps::advanceAmpParameterBlock(s.publicSemitones,value))requestTransposeSemitones(s,value);
    if(amps::advanceAmpParameterBlock(s.kernelParameters[0],value))setTransposeKernelSemitones(s.kernel,value);
    // Cents/blend remain their recovered constructor defaults: neither has a
    // public XML mapping in this product's Transpose model.
}
void processTransposeAudioBlock32(float* samples,TransposeState& s)noexcept{
    std::array<float,32> dry;std::memcpy(dry.data(),samples,128);
    processTransposeKernel32(samples,s.kernel);
    for(unsigned i=0;i<32;++i){const unsigned read=(s.alignmentWrite-s.alignmentSamples)&127u;
        s.dryRing[s.alignmentWrite]=dry[i];dry[i]=s.dryRing[read];s.alignmentWrite=(s.alignmentWrite+1u)&127u;}
    processGainBlock32(dry.data(),s.dryFade);processGainBlock32(samples,s.processedFade);
    for(unsigned i=0;i<32;++i)samples[i]=dry[i]+samples[i];
    if(s.currentDry){
        if(!s.requestedDry&&finished(s.dryFade)){s.currentDry=0;s.transitionPending=0;setGainTarget(s.processedFade,s.transitionTiming,1.f);}
        if(s.currentDry)return;
    }
    if(s.requestedDry&&finished(s.processedFade)){s.currentDry=s.requestedDry;s.transitionPending=0;setGainTarget(s.dryFade,s.transitionTiming,1.f);}
}
void processTransposeBlock32(float* samples,TransposeState& s)noexcept{advanceTransposeParameters(s);processTransposeAudioBlock32(samples,s);}
} // namespace reloaded::dsp::transpose

// Private processing-only profile extension; all original PE definitions above
// remain an exact prefix. No Source image, pointer or executable is used here.
#include <algorithm>
#include <limits>
#include "mac/RecoveredMacTransposeFilterData.hpp"
namespace reloaded::dsp::transpose {
namespace {
bool rejectTranspose(TransposeProcessingContext& c) noexcept {
    c.prepared=false;c.supported=false;return false;
}
bool macConfiguration(TransposeProcessingProfile p,const mac::CosineProvider& provider) noexcept {
#if defined(__APPLE__) && defined(__aarch64__)
    return p==TransposeProcessingProfile::experimentalMacKernel&&provider.evaluate
        &&mac::supportsCurrentFpEnvironment();
#else
    (void)p;(void)provider;return false;
#endif
}
struct TransposeSpan {std::uintptr_t first=0,last=0;bool valid=false;};
TransposeSpan transposeSpan(const void* p,std::size_t n) noexcept {
    const auto first=reinterpret_cast<std::uintptr_t>(p);
    if(!p||n>std::numeric_limits<std::uintptr_t>::max()-first)return {};
    return {first,first+n,true};
}
bool transposeSeparate(TransposeSpan a,TransposeSpan b) noexcept {
    return a.valid&&b.valid&&(a.last<=b.first||b.last<=a.first);
}
bool transposeOwnerDomain(float* audio,const TransposeState& s,const TransposeProcessingContext& c) noexcept {
    const auto a=transposeSpan(audio,128),owner=transposeSpan(&s,sizeof s),context=transposeSpan(&c,sizeof c);
    const auto gain=[](const GainState& g){return std::isfinite(g.current)&&std::isfinite(g.target)&&std::isfinite(g.remainingSamples);};
    return a.valid&&!(a.first&3u)&&transposeSeparate(a,owner)&&transposeSeparate(a,context)&&transposeSeparate(owner,context)
        &&s.alignmentWrite<128&&s.alignmentSamples<128&&s.currentDry<=1&&s.requestedDry<=1&&s.transitionPending<=1
        &&gain(s.processedFade)&&gain(s.dryFade)&&std::isfinite(s.transitionTiming.sampleRate)&&s.transitionTiming.sampleRate>0.f
        &&std::isfinite(s.transitionTiming.smoothingMilliseconds)&&s.transitionTiming.smoothingMilliseconds>=0.f;
}
}
bool sameTransposeCosineProvider(const mac::CosineProvider& a,const mac::CosineProvider& b) noexcept {
    return a.evaluate==b.evaluate&&a.context==b.context;
}
bool transposeProcessingSupported(const TransposeProcessingContext& c) noexcept {
    if(!c.prepared||!c.supported||c.profile!=c.preparedProfile)return false;
    if(c.profile==TransposeProcessingProfile::windowsPe)return true;
    return sameTransposeCosineProvider(c.provider,c.preparedProvider)&&macConfiguration(c.profile,c.provider);
}
void invalidateTransposeProcessing(TransposeProcessingContext& c) noexcept {(void)rejectTranspose(c);}
bool prepareTranspose48k(TransposeState& s,int semitones,TransposeProcessingProfile profile,
                         const mac::CosineProvider& provider,TransposeProcessingContext& c) noexcept {
    const auto chosen=provider;c={};c.profile=profile;
    const bool pe=profile==TransposeProcessingProfile::windowsPe;
    if(!pe)c.provider=chosen;
    if(semitones< -12||semitones>12||(!pe&&!macConfiguration(profile,chosen)))return false;
    // Explicit legacy OWN policy only. No provider call, Mac reset/cold claim,
    // second preparation or new warmup. The original prepare rebinds storage.
    if(!prepareTranspose48k(s,semitones))return false;
    if(!pe)mac::selectRecoveredTransposeFilterData(s.kernel.filters); // scoped24-word data selection only
    c.preparedProfile=profile;c.preparedProvider=c.provider;c.prepared=c.supported=true;return true;
}
bool setTransposeSemitones(TransposeState& s,int semitones,TransposeProcessingContext& c) noexcept {
    if(!transposeProcessingSupported(c))return rejectTranspose(c);
    const bool accepted=setTransposeSemitones(s,semitones);
    if(!accepted&&c.profile==TransposeProcessingProfile::experimentalMacKernel)return rejectTranspose(c);
    return accepted;
}
bool processTransposeAudioBlock32(float* samples,TransposeState& s,TransposeProcessingContext& c) noexcept {
    if(!transposeProcessingSupported(c))return rejectTranspose(c);
    if(c.profile==TransposeProcessingProfile::windowsPe){processTransposeAudioBlock32(samples,s);return true;}
    if(!transposeOwnerDomain(samples,s,c))return rejectTranspose(c);
#if defined(__APPLE__) && defined(__aarch64__)
    std::array<float,32> dry;std::memcpy(dry.data(),samples,128);
    if(!mac::processMacTransposeKernelBlock32(samples,s.kernel,c.provider))return rejectTranspose(c);
    // Literal post-kernel wrapper from the preserved PE prefix: no PE kernel,
    // replacement fades, independent FZ scope or extra scheduler advance.
    for(unsigned i=0;i<32;++i){const unsigned read=(s.alignmentWrite-s.alignmentSamples)&127u;
        s.dryRing[s.alignmentWrite]=dry[i];dry[i]=s.dryRing[read];s.alignmentWrite=(s.alignmentWrite+1u)&127u;}
    processGainBlock32(dry.data(),s.dryFade);processGainBlock32(samples,s.processedFade);
    for(unsigned i=0;i<32;++i)samples[i]=dry[i]+samples[i];
    if(s.currentDry){
        if(!s.requestedDry&&finished(s.dryFade)){s.currentDry=0;s.transitionPending=0;setGainTarget(s.processedFade,s.transitionTiming,1.f);}
        if(s.currentDry){
            for(unsigned i=0;i<32;++i)if(!std::isfinite(samples[i]))return rejectTranspose(c);
            return true;
        }
    }
    if(s.requestedDry&&finished(s.processedFade)){s.currentDry=s.requestedDry;s.transitionPending=0;setGainTarget(s.dryFade,s.transitionTiming,1.f);}
    for(unsigned i=0;i<32;++i)if(!std::isfinite(samples[i]))return rejectTranspose(c);
    return true;
#else
    (void)samples;(void)s;return rejectTranspose(c);
#endif
}
bool processTransposeBlock32(float* samples,TransposeState& s,TransposeProcessingContext& c) noexcept {
    if(!transposeProcessingSupported(c))return rejectTranspose(c);
    if(c.profile==TransposeProcessingProfile::windowsPe){processTransposeBlock32(samples,s);return true;}
    if(!transposeOwnerDomain(samples,s,c))return rejectTranspose(c);
    // Existing public/kernel ramp + PE ratio setter are explicit OWN policy.
    advanceTransposeParameters(s);return processTransposeAudioBlock32(samples,s,c);
}
} // namespace reloaded::dsp::transpose
