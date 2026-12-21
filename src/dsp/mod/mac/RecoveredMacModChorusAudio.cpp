#include "RecoveredMacModChorusAudio.hpp"
#include "mod/RecoveredModClock.hpp"
#include <cmath>
#include <cstring>

namespace reloaded::dsp::mod::mac {
namespace {
float word(std::uint32_t bits) noexcept {float result;std::memcpy(&result,&bits,4);return result;}
bool finite(float value) noexcept {return std::isfinite(value);}
void target(float value,ModBlockRamp& ramp) noexcept {
    // Preserve the existing sign of zero and active word on numeric equality.
    if(value!=ramp.target){ramp.target=value;ramp.active=1u;}
}
float intensityCurve(float input,unsigned curve) noexcept {
    // Current cf322's four3-pair tables, in depth0/base0/depth1/base1 order.
    constexpr std::uint32_t points[][6]={
        {0x00000000,0x3d800000,0x3f000000,0x3fb00000,0x3f800000,0x402ea7f0},
        {0x00000000,0x40c28f5c,0x3f000000,0x40b00000,0x3f800000,0x409a8f5c},
        {0x00000000,0x3da9fbe7,0x3f000000,0x40140831,0x3f800000,0x4096b852},
        {0x00000000,0x4124f5c3,0x3f000000,0x4114f5c3,0x3f800000,0x410147ae}};
    const auto* p=points[curve];const unsigned i=input<=word(p[2])?1u:2u;
    const float left=word(p[2*i-2]),right=word(p[2*i]);
    const float low=word(p[2*i-1]),high=word(p[2*i+1]);
    const float range=right-left,delta=high-low,position=input-left;
    const float scaled=delta*position;
    return scaled/range+low;
}
bool negativeTargets(MacChorusIntensityState& s) noexcept {
    target(0.f,s.baseRamp);
    s.baseRamp.current=s.baseRamp.target;s.baseRamp.active=0u;
    const float third=std::fma(s.depthRamp.target,-.5f,-1.f);
    if(!finite(third))return false;
    target(third,s.thirdRamp);return true;
}
bool positiveTargets(MacChorusIntensityState& s,float base) noexcept {
    if(!finite(base))return false;
    target(base,s.baseRamp);target(0.f,s.thirdRamp);
    if(s.centeredDelay){
        const float half=s.depthRamp.target*.5f;
        if(!finite(half))return false;
        target(half,s.baseRamp);
        if(s.depthRamp.target<0.f)target(0.f,s.baseRamp);
    }
    return true;
}
bool shapedReadControls(float* control,const float* base,const float* depth,
                         float scale) noexcept {
    if(!finite(scale))return false;
    const float halfScale=scale*.5f;
    for(unsigned i=0;i<32;++i){
        const float v=control[i];
        const float slope=std::fma(v,word(0xbe051eb8),word(0xbf5eb852));
        const float twice=v+v;
        const float curved=std::fma(twice,slope,1.f);
        const float clipped=std::fmax(std::fmin(curved,word(0x3f666666)),word(0xbf666666));
        const float excess=curved-clipped;
        const float argument=excess*word(0x41c7fffe);
        if(!finite(slope)||!finite(twice)||!finite(curved)||!finite(argument))return false;
        const float shaped=std::tanh(argument);
        const float blended=std::fma(shaped,word(0x3d23d70d),clipped);
        const float fraction=std::fma(halfScale,blended,.5f);
        control[i]=std::fma(-fraction,depth[i],-base[i]);
        if(!finite(shaped)||!finite(blended)||!finite(fraction)||!finite(control[i]))return false;
    }
    return true;
}
bool saturate(float* audio,float baseline) noexcept {
    if(!finite(baseline))return false;
    for(unsigned i=0;i<32;++i){
        const float input=audio[i];
        const float argument=std::fma(input,4.f,word(0x3f05a1cb));
        if(!finite(argument))return false;
        const float nonlinear=std::tanh(argument);
        const float combined=std::fma(input,.5f,nonlinear);
        audio[i]=combined-baseline;
        if(!finite(nonlinear)||!finite(combined)||!finite(audio[i]))return false;
    }
    return true;
}
}

bool updateMacModChorusIntensity(MacChorusIntensityState& state,std::uint32_t algorithm,
                                 float intensity) noexcept {
    if(algorithm>1u)return true; // Source branch skips all intensity processing.
    if(!finite(intensity)||intensity<0.f||intensity>1.f
       ||!finite(state.delaySampleRate)||state.delaySampleRate<=0.f
       ||state.negativeDelay>1u||state.centeredDelay>1u
       ||!finite(state.baseRamp.target)||!finite(state.depthRamp.target)
       ||!finite(state.thirdRamp.target))return false;
    MacChorusIntensityState next;std::memcpy(&next,&state,sizeof(state));
    next.baseDelayMilliseconds=intensityCurve(intensity,algorithm?3u:1u);
    constexpr float milliseconds=0x1.0624dep-10f; // 0x3a83126f
    if(next.negativeDelay){if(!negativeTargets(next))return false;}
    else {
        // FIRST refresh, before updating depth: (baseMs*.001)*Fs.
        const float seconds=next.baseDelayMilliseconds*milliseconds;
        const float base=seconds*next.delaySampleRate;
        if(!positiveTargets(next,base))return false;
    }
    next.depthDelayMilliseconds=intensityCurve(intensity,algorithm?2u:0u);
    const float scaledRate=next.delaySampleRate*milliseconds;
    const float depth=scaledRate*next.depthDelayMilliseconds;
    if(!finite(depth))return false;
    target(depth,next.depthRamp);
    if(next.negativeDelay){if(!negativeTargets(next))return false;}
    else {
        // SECOND refresh: (Fs*.001)*baseMs; do not reuse the first product.
        const float base=scaledRate*next.baseDelayMilliseconds;
        if(!positiveTargets(next,base))return false;
    }
    std::memcpy(&state,&next,sizeof(state));return true;
}

bool processMacModChorusPreparedBlock32(float* audio,MacModChorusAudioState& state,
    MacModClockState& clock,MacModClockTimeline& timeline,const ModSourceClock* source,
    float rate,std::uint32_t algorithm,float intensity,const MacModChorusShape& shape) noexcept {
    if(audio==nullptr)return false;
    MacModChorusAudioState next;MacModClockState nextClock;MacModClockTimeline nextTimeline;
    std::memcpy(&next,&state,sizeof(state));std::memcpy(&nextClock,&clock,sizeof(clock));
    std::memcpy(&nextTimeline,&timeline,sizeof(timeline));
    float samples[32],dry[32],control[32],base[32],depth[32];
    std::memcpy(samples,audio,sizeof(samples));std::memcpy(dry,audio,sizeof(dry));
    for(float value:samples)if(!finite(value))return false;
    float hertz;
    if(!applyMacModClockContext32(nextClock,nextTimeline,source)
       ||!macModChorusRateHertz(rate,hertz)
       ||!refreshMacModClockChorusHertz(nextClock,hertz)
       ||!updateMacModChorusIntensity(next.intensity,algorithm,intensity)
       ||!renderMacModChorusTriangle32(control,nextClock,shape)
       ||!renderMacModChorusRamp32(base,next.intensity.baseRamp)
       ||!renderMacModChorusRamp32(depth,next.intensity.depthRamp)
       ||!shapedReadControls(control,base,depth,next.shapeScale)
       ||!processMacModChorusFilter32(samples,next.inputLowpass)
       ||!saturate(samples,next.saturationBaseline)
       ||!processMacModChorusDelay32(samples,control,next.delay)
       ||!processMacModChorusFilter32(samples,next.outputLowpass)
       ||!processMacModChorusFilter32(samples,next.highShelf)
       ||!processMacModChorusFilter32(samples,next.highpass)
       ||!mixMacModChorus32(samples,dry,next.wet,next.dry))return false;
    std::memcpy(audio,samples,sizeof(samples));std::memcpy(&state,&next,sizeof(state));
    std::memcpy(&clock,&nextClock,sizeof(clock));std::memcpy(&timeline,&nextTimeline,sizeof(timeline));
    return true;
}
} // namespace reloaded::dsp::mod::mac
