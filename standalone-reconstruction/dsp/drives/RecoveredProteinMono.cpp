#include "RecoveredProteinMono.hpp"
#include "../RecoveredEqLeaf.hpp"
#include "../RecoveredFilterMath.hpp"
#include "../amps/RecoveredAmpPower.hpp"
#if defined(__APPLE__) && defined(__aarch64__)
#include "../amps/mac/RecoveredMacGainControls.hpp"
#include "../mac_room_prepare_v1/Filter.hpp"
#endif
#include <cmath>
#include <cstring>

namespace reloaded::dsp::drives {
namespace {
void coefficients(ProteinFilterState& filter,const EqBiquadCoefficients& values) noexcept {
    filter.biquad.b0=values.b0;filter.biquad.b1=values.b1;filter.biquad.b2=values.b2;
    filter.biquad.a1=values.a1;filter.biquad.a2=values.a2;
}
bool isFading(const GainState& gain) noexcept {
    return std::fabs(gain.target-gain.current)>0x1.4f8b58p-17f
           && !(gain.remainingSamples<=0.0f);
}
float volumeDecibels(float volume,bool macArithmetic) noexcept {
    constexpr float position[]{0.0f,0.2f,0.5f,0.8f,1.0f};
    constexpr float decibels[]{-100.0f,-23.3f,-15.3f,-1.8f,0.0f};
    for(unsigned i=1;i<5;++i) {
        if(volume<=position[i]) {
            const float numerator=decibels[i]-decibels[i-1];
            const float denominator=position[i]-position[i-1];
            const float distance=volume-position[i-1];
            // ARM64 Protein callback multiplies before dividing.
            const float offset=macArithmetic?(numerator*distance)/denominator
                                            :(numerator/denominator)*distance;
            return offset+decibels[i-1];
        }
    }
    return 0.0f;
}
}

float proteinVolumeDecibels(float volume) noexcept {
    return volumeDecibels(volume,false);
}

ProteinFilterState makeProteinLowpass(float sampleRate) noexcept {
    ProteinFilterState filter;
    const float numerator=8300.0f*0x1.921fb6p+1f;
    const float angle=numerator/sampleRate;
    const float tangent=crtFilterTan(angle);
    const float denominator=tangent+1.0f;
    const float reciprocal=1.0f/denominator;
    const float feedforward=reciprocal*tangent;
    const float difference=tangent-1.0f;
    filter.biquad.b0=filter.biquad.b1=feedforward;
    filter.biquad.b2=0.0f;
    filter.biquad.a1=difference*reciprocal;
    filter.biquad.a2=0.0f;
    return filter;
}

void updateProteinMidBoost(ProteinActiveState& state,float sampleRate,float control) noexcept {
    const float decibels=control*6.0f;
    const float amplitude=amps::pow10ForAudio(decibels*0.05f);
    // The recovered coefficient update also resets backend+154 to unity.
    state.filters[2].linearGain=1.0f;
    coefficients(state.filters[2],makeEqType4Coefficients(109.0f,0.38f,amplitude,sampleRate));
}

void prepareProteinMono(ProteinMonoState& state,float sampleRate,
                        const ProteinParameters& parameters) noexcept {
    state=ProteinMonoState{};
    state.magnitudeTiming.sampleRate=state.polarityTiming.sampleRate=
        state.mixTiming.sampleRate=sampleRate;
    state.active.tone=parameters.tone;state.active.gain=parameters.gain;
    prepareProteinNetwork(parameters.tone,parameters.gain,state.active.recurrent);
    state.active.filters[0]=makeProteinLowpass(sampleRate);
    coefficients(state.active.filters[1],makeEqType4Coefficients(2277.0f,0.71f,
        amps::pow10ForAudio(-1.0f*0.05f),sampleRate));
    updateProteinMidBoost(state.active,sampleRate,parameters.midBoost);
    state.midBoost=parameters.midBoost;
    const float volume=amps::pow10ForAudio(proteinVolumeDecibels(parameters.volume)*0.05f);
    state.active.volumeMagnitude={volume,volume,0.0f};
    state.inputGain=amps::pow10ForAudio(-0.3f);
    state.active.outputGain=amps::pow10ForAudio(0.3f);
    state.desiredActive=state.currentActive=parameters.bypassed?0u:1u;
    const float dry=parameters.bypassed?1.0f:0.0f,wet=parameters.bypassed?0.0f:1.0f;
    state.dryMix={dry,dry,0.0f};state.wetMix={wet,wet,0.0f};
}

void setProteinBypassed(ProteinMonoState& state,bool bypassed) noexcept {
    if(state.transitioning!=0) {
        if(state.currentActive==0&&state.desiredActive==1) {
            state.currentActive=1;setGainTarget(state.wetMix,state.mixTiming,1.0f);
        }
        if(state.currentActive==1&&state.desiredActive==0) {
            state.currentActive=0;setGainTarget(state.dryMix,state.mixTiming,1.0f);
        }
        state.transitioning=0;
    }
    const auto active=bypassed?0u:1u;
    if(state.desiredActive!=active) {
        state.desiredActive=active;
        if(active==0&&state.currentActive==1)setGainTarget(state.wetMix,state.mixTiming,0.0f);
        if(state.desiredActive==1&&state.currentActive==0)setGainTarget(state.dryMix,state.mixTiming,0.0f);
        state.transitioning=1;
    }
}

void setProteinParameters(ProteinMonoState& state,const ProteinParameters& parameters) noexcept {
    state.active.tone=parameters.tone;state.active.gain=parameters.gain;
    setGainTarget(state.active.volumeMagnitude,state.magnitudeTiming,
        amps::pow10ForAudio(proteinVolumeDecibels(parameters.volume)*0.05f));
    if(state.midBoost!=parameters.midBoost) {
        state.midBoost=parameters.midBoost;
        updateProteinMidBoost(state.active,state.magnitudeTiming.sampleRate,state.midBoost);
    }
    if(state.desiredActive!=(parameters.bypassed?0u:1u))setProteinBypassed(state,parameters.bypassed);
}

void processProteinMonoBlock32(float* samples,ProteinMonoState& state) noexcept {
    std::array<float,32> dry,wet;
    std::memcpy(dry.data(),samples,sizeof(dry));std::memcpy(wet.data(),samples,sizeof(wet));
    processRingDelayBlock32(dry.data(),state.dryDelay);
    if(state.currentActive==0) {
        processGainBlock32(dry.data(),state.dryMagnitude);
        processGainBlock32(dry.data(),state.dryPolarity);
    }
    if(state.currentActive==1) {
        for(auto& sample:wet)sample=state.inputGain*sample;
        processProteinActiveBlock32(wet.data(),state.active);
    }
    processGainBlock32(dry.data(),state.dryMix);processGainBlock32(wet.data(),state.wetMix);
    for(unsigned i=0;i<32;++i)samples[i]=dry[i]+wet[i];
    if(state.currentActive==0&&state.desiredActive==1&&!isFading(state.dryMix)) {
        state.currentActive=1;state.transitioning=0;setGainTarget(state.wetMix,state.mixTiming,1.0f);
    }
    if(state.currentActive==1&&state.desiredActive==0&&!isFading(state.wetMix)) {
        state.currentActive=0;state.transitioning=0;setGainTarget(state.dryMix,state.mixTiming,1.0f);
    }
}
} // namespace reloaded::dsp::drives

namespace reloaded::dsp::drives {
namespace {
bool controlsFinite(const ProteinParameters& p)noexcept{return std::isfinite(p.tone)&&p.tone>=0.f&&p.tone<=1.f&&std::isfinite(p.gain)&&p.gain>=0.f&&p.gain<=1.f&&std::isfinite(p.volume)&&p.volume>=0.f&&p.volume<=1.f&&std::isfinite(p.midBoost)&&p.midBoost>=0.f&&p.midBoost<=1.f;}
bool invalid(ProteinNeuralContext& c)noexcept{c.supported=c.prepared=false;return false;}

#if defined(__APPLE__) && defined(__aarch64__)
bool updateMacProteinMidBoost(ProteinMonoState& state,float rate,float control) noexcept {
    namespace filter=experimental::mac_room_prepare_v1;
    // The ARM64 MidBoost callback drives all three sections.
    const float cutoff=std::fma(std::pow(1.f-control,3.3f),13000.f,7000.f);
    float cutAmplitude,boostAmplitude;
    if(!amps::mac::macLinearGainFromDecibels(-2.f*control,cutAmplitude)
       ||!amps::mac::macLinearGainFromDecibels(6.f*control,boostAmplitude))return false;

    const std::uint32_t mode[]{0u,4u,4u};
    const float frequency[]{cutoff,2277.f,109.f};
    const float quality[]{.71f,.71f,.38f};
    const float amplitude[]{1.f,cutAmplitude,boostAmplitude};
    std::array<filter::FilterSection,3> sections{};
    for(unsigned i=0;i<sections.size();++i) {
        auto& next=sections[i];
        next.sampleRate=rate;
        if(filter::calculateSection(next,mode[i],frequency[i],quality[i],amplitude[i],1.f,
                                    filter::selectedDispatch,filter::systemFilterMath())
                !=filter::FilterResult::updated)return false;
    }
    for(unsigned i=0;i<sections.size();++i) {
        const auto& values=sections[i].coefficients;
        coefficients(state.active.filters[i],{values[0],values[1],values[2],values[3],values[4]});
        state.active.filters[i].linearGain=1.f;
    }
    state.midBoost=control;
    return true;
}
#endif
}
bool prepareProteinMono(ProteinMonoState& s,float rate,const ProteinParameters& p,
                        DriveNeuralProfile profile,const ProteinNeuralBindings& b,ProteinNeuralContext& c)noexcept{
 if(!beginProteinNeuralPrepare(profile,rate,b,c))return false;
 if(profile==DriveNeuralProfile::windowsPe){prepareProteinMono(s,rate,p);return prepareProteinNeural({p.tone,p.gain},s.active.recurrent,c);}
 if(!controlsFinite(p))return invalid(c);
 s=ProteinMonoState{};s.magnitudeTiming.sampleRate=s.polarityTiming.sampleRate=s.mixTiming.sampleRate=rate;s.active.tone=p.tone;s.active.gain=p.gain;
 if(!prepareProteinNeural({p.tone,p.gain},s.active.recurrent,c))return false;
 float volume=0.f;
#if defined(__APPLE__) && defined(__aarch64__)
 if(!updateMacProteinMidBoost(s,rate,p.midBoost)
    ||!amps::mac::macLinearGainFromDecibels(volumeDecibels(p.volume,true),volume))return invalid(c);
#else
 return invalid(c);
#endif
 s.active.volumeMagnitude={volume,volume,0.f};s.inputGain=amps::pow10ForAudio(-.3f);s.active.outputGain=amps::pow10ForAudio(.3f);
 s.desiredActive=s.currentActive=p.bypassed?0u:1u;const float dry=p.bypassed?1.f:0.f,wet=p.bypassed?0.f:1.f;s.dryMix={dry,dry,0.f};s.wetMix={wet,wet,0.f};return true;
}
bool setProteinParameters(ProteinMonoState& s,const ProteinParameters& p,ProteinNeuralContext& c)noexcept{
    if(!driveNeuralSupported(c))return invalid(c);
    if(c.profile==DriveNeuralProfile::windowsPe) {
        setProteinParameters(s,p);
        return true;
    }
#if defined(__APPLE__) && defined(__aarch64__)
    if(!controlsFinite(p))return invalid(c);
    auto volume=s.active.volumeMagnitude;
    if(amps::mac::setMacGainDecibels(volume,s.magnitudeTiming,volumeDecibels(p.volume,true))
           ==amps::mac::GainControlUpdate::rejected)return invalid(c);
    if(s.midBoost!=p.midBoost&&!updateMacProteinMidBoost(s,c.sampleRate,p.midBoost))return invalid(c);
    s.active.tone=p.tone;
    s.active.gain=p.gain;
    s.active.volumeMagnitude=volume;
    if(s.desiredActive!=(p.bypassed?0u:1u))setProteinBypassed(s,p.bypassed);
    return true;
#else
    return invalid(c);
#endif
}
bool processProteinMonoBlock32(float* audio,ProteinMonoState& s,ProteinNeuralContext& c)noexcept{
 if(!driveNeuralSupported(c)||!audio)return invalid(c);if(c.profile==DriveNeuralProfile::windowsPe){processProteinMonoBlock32(audio,s);return true;}
 std::array<float,32> dry,wet;std::memcpy(dry.data(),audio,sizeof(dry));std::memcpy(wet.data(),audio,sizeof(wet));processRingDelayBlock32(dry.data(),s.dryDelay);
 if(s.currentActive==0){if(!processDriveGainBlock32(dry.data(),s.dryMagnitude,c)||!processDriveGainBlock32(dry.data(),s.dryPolarity,c))return false;}
 if(s.currentActive==1){for(auto& x:wet)x=s.inputGain*x;if(!processProteinActiveBlock32(wet.data(),s.active,c))return false;}
 if(!processDriveGainBlock32(dry.data(),s.dryMix,c)||!processDriveGainBlock32(wet.data(),s.wetMix,c))return false;for(unsigned i=0;i<32;++i)audio[i]=dry[i]+wet[i];
 if(s.currentActive==0&&s.desiredActive==1&&!isFading(s.dryMix)){s.currentActive=1;s.transitioning=0;setGainTarget(s.wetMix,s.mixTiming,1.f);}
 if(s.currentActive==1&&s.desiredActive==0&&!isFading(s.wetMix)){s.currentActive=0;s.transitioning=0;setGainTarget(s.dryMix,s.mixTiming,1.f);}return true;
}
}
