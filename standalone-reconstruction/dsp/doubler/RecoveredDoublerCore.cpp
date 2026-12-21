#include "RecoveredDoubler.hpp"
#if defined(__APPLE__) && defined(__aarch64__)
#include "mac/ExperimentalMacDoublerPost.hpp"
#endif
#include "../RecoveredGain.hpp"
#include <algorithm>
#include <cstring>

namespace reloaded::dsp::doubler {
namespace {
void gain(float* audio,DoublerSourceGain& source,DoublerArithmeticProfile profile) noexcept {
    (void)profile;
#if defined(__APPLE__) && defined(__aarch64__)
    if(profile==DoublerArithmeticProfile::experimentalMacPost){mac_post::monoGainBlock32(audio,source);return;}
#endif
    GainState state{source.current,source.target,source.remaining};
    processGainBlock32(audio,state);source.current=state.current;source.target=state.target;source.remaining=state.remainingSamples;
}
void stereoGain(float* left,float* right,DoublerSourceGain& source,DoublerArithmeticProfile profile) noexcept {
    (void)profile;
#if defined(__APPLE__) && defined(__aarch64__)
    if(profile==DoublerArithmeticProfile::experimentalMacPost){mac_post::stereoGainBlock32(left,right,source);return;}
#endif
    std::array<float,32> gains;GainState state{source.current,source.target,source.remaining};renderGainBlock32(gains.data(),state);
    for(unsigned i=0;i<32;++i){left[i]=gains[i]*left[i];right[i]=gains[i]*right[i];}
    source.current=state.current;source.target=state.target;source.remaining=state.remainingSamples;
}
void render(DoublerCoreState& s,float* output,DoublerArithmeticProfile profile) noexcept {
    auto& d=*s.adaptive;readDoublerAdaptiveBlock32(d,output,profile);
    d.writeIndex+=32;if(d.writeIndex>3199)d.writeIndex-=3200;d.blockIndex=static_cast<std::int8_t>(d.writeIndex>>5);
    if(s.triggerCountdown>0){s.triggerCountdown-=32;if(s.triggerCountdown<=0){
#if defined(__APPLE__) && defined(__aarch64__)
        if(profile==DoublerArithmeticProfile::experimentalMacPost) {
            // Existing generator/history, exactly one uint32 draw (four swaps).
            // Only envelope range/target/step arithmetic is selected here.
            const auto bits=nextDoublerRandom(s.envelopeRandom.random);
            const float fraction=static_cast<float>(bits&0xffffff00u)*0x1p-32f;
            const auto values=mac_post::envelopeValues(s.envelopeRandom.lower,s.envelopeRandom.upper,
                fraction,s.envelopeDepth,s.attackReciprocal,s.releaseReciprocal);
            s.envelopeTarget=values.target;s.upStep=values.upStep;s.downStep=values.downStep;
            s.envelopeCountdown=s.releaseBlocks+s.attackBlocks;s.envelopeCurrent=1.0f;
        } else
#endif
        {
        const float target=(nextDoublerRandom(s.envelopeRandom)-0.5f)*s.envelopeDepth+1.0f;
        s.downStep=(1.0f-target)*s.releaseReciprocal;s.upStep=(target-1.0f)*s.attackReciprocal;
        s.envelopeTarget=target;s.envelopeCountdown=s.releaseBlocks+s.attackBlocks;s.envelopeCurrent=1.0f;
        }
    }}
#if defined(__APPLE__) && defined(__aarch64__)
    if(profile==DoublerArithmeticProfile::experimentalMacPost) {
        if(s.envelopeCountdown>0) {
            const float selectedStep=s.envelopeCountdown>s.releaseBlocks?s.upStep:s.downStep;
            s.envelopeCurrent=mac_post::envelopeBlock32(output,s.envelopeCurrent,selectedStep);
            --s.envelopeCountdown;
        }
    } else
#endif
        {
    if(s.envelopeCountdown>0){float value=s.envelopeCurrent;
        const float next=value+(s.envelopeCountdown>s.releaseBlocks?s.upStep:s.downStep);
        const float step=(next-value)*0.03125f;
        for(unsigned i=0;i<32;++i){output[i]=value*output[i];value+=step;}
        --s.envelopeCountdown;s.envelopeCurrent=next;
    }
    }
}
}
void processDoublerCoreBlock32(float* mono,float* output,DoublerCoreState& s,DoublerArithmeticProfile profile) noexcept {
    if(!validDoublerArithmeticProfile(profile))return;
    const bool trigger=processDoublerDetectorBlock32(s.detector,output);
    auto& d=*s.adaptive;writeDoublerAdaptiveBlock32(d,mono);
    if(trigger){
        const float proposal=std::min(nextDoublerRandom(s.delayRandom)*s.delayScale+s.delayBase,d.maximumMilliseconds);
        const float originalSpan=d.acceptanceSpan;float span=originalSpan;
        d.randomMilliseconds=proposal;
        if(proposal-span<d.historyThreshold)span=std::max(proposal-d.historyThreshold,0.0f);
        const float factor=(1.0f+static_cast<float>(originalSpan-span<=0.0f))*0.5f;
        const float positive=span*(span<0.0f?0.0f:1.0f);
        const float adjustment=(originalSpan-positive)*factor;
        const float lower=d.opaque74+adjustment*0.2f;
        d.searchWidth=static_cast<int>((proposal-std::min(span,0.0f))*d.samplesPerMillisecond);
        int anchor=static_cast<int>(static_cast<float>(d.writeIndex)-d.samplesPerMillisecond*d.activeMilliseconds)%3200;
        if(anchor<0)anchor+=3200;d.searchAnchor=anchor;
        int period;const int offset=selectDoublerReferencePeriod(d,period);
        const int candidate=matchDoublerPeriod(d,period,offset,lower,positive);
        int delay=d.writeIndex-candidate;if(delay<0)delay+=3200;
        d.fading=1;d.fadePosition=0;d.targetMilliseconds=static_cast<float>(delay)*d.millisecondsPerSample;
        s.triggerCountdown=-static_cast<int>((d.targetMilliseconds*-0.001f)*s.sampleRate)-s.triggerAdvance;
    }
    render(s,output,profile);gain(mono,s.leftGain,profile);gain(output,s.rightGain,profile);
}
void processDoublerSourceBlock32(float* left,float* right,DoublerSourceState& s,DoublerArithmeticProfile profile) noexcept {
    if(!validDoublerArithmeticProfile(profile))return;
    std::array<float,32> dry;std::copy_n(left,32,dry.data());
    processDoublerCoreBlock32(left,right,s.core,profile);gain(dry.data(),s.dryGain,profile);stereoGain(left,right,s.wetGain,profile);
    for(unsigned i=0;i<32;++i)left[i]=dry[i]+left[i];
    for(unsigned i=0;i<32;++i)right[i]=dry[i]+right[i];
}
} // namespace reloaded::dsp::doubler
