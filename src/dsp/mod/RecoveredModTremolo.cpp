#include "RecoveredModTremolo.hpp"
#if defined(__APPLE__) && defined(__aarch64__)
#include "mac/RecoveredMacModWave.hpp"
#include "mac/RecoveredMacModTremoloMath.hpp"
#include "mac/RecoveredMacModTremoloControls.hpp"
#include "mac/RecoveredMacModSlew.hpp"
#include "mac/RecoveredMacModSlewPreparation.hpp"
#include "../amps/mac/RecoveredMacGainControls.hpp"
#endif
#include <cmath>

namespace reloaded::dsp::mod {
float advanceModScalarGain(GainState& s) noexcept {
    const float delta=s.target-s.current;
    if(std::fabs(delta)>1.e-5f&&!(s.remainingSamples<=0.f)){
        s.current=delta/s.remainingSamples+s.current;
        s.remainingSamples=std::fmax(s.remainingSamples-1.f,0.f);
    }
    return s.current;
}
void advanceModPrimaryVoice(ModPrimaryVoiceState& s) noexcept {
    const float next=s.increment+s.phase;
    s.phase=next-std::floor(next);s.reportedPhase=s.phase;
    const float shifted=s.phase+s.phaseOffset;s.shiftedPhase=shifted-std::floor(shifted);
    if(s.levelTarget>s.level)s.level=std::fmin(s.level+s.levelRise,s.levelTarget);
    else if(s.levelTarget<s.level)s.level=std::fmax(s.level-s.levelFall,s.levelTarget);
    const float oldFiltered=s.slew.current;
    s.slew.target=modCosineWaveSample(s.shiftedPhase,s.wave);
    advanceModSlew(s.slew);s.output=oldFiltered;
}
bool advanceModPrimaryVoiceMacWave(ModPrimaryVoiceState& s) noexcept {
#if defined(__APPLE__) && defined(__aarch64__)
    if(!std::isfinite(s.phase)||!std::isfinite(s.increment)||!std::isfinite(s.phaseOffset)
       ||!std::isfinite(s.level)||!std::isfinite(s.levelTarget)
       ||!std::isfinite(s.levelRise)||!std::isfinite(s.levelFall))return false;
    const float next=s.increment+s.phase;
    if(!std::isfinite(next))return false;
    s.phase=next-std::floor(next);s.reportedPhase=s.phase;
    const float shifted=s.phase+s.phaseOffset;
    if(!std::isfinite(shifted))return false;
    s.shiftedPhase=shifted-std::floor(shifted);
    if(s.level<s.levelTarget){
        s.level=s.levelRise+s.level;
        if(s.level>s.levelTarget)s.level=s.levelTarget;
    }else if(s.level>s.levelTarget){
        s.level=s.level-s.levelFall;
        if(s.level<s.levelTarget)s.level=s.levelTarget;
    }
    float wave;
    if(!mac::sampleMacModWave(s.shiftedPhase,s.wave,wave))return false;
    // Retain the previous slew value AFTER the wave callback, then advance
    // the Mac slew. The audio still consumes that retained value.
    const float oldFiltered=s.slew.current;
    s.slew.target=wave;
    if(!mac::advanceMacModSlew(s.slew))return false;
    s.output=oldFiltered;
    return true;
#else
    (void)s;return false;
#endif
}
void setModTremoloRate(float control,ModTremoloCoreState& s) noexcept {
    static constexpr float points[]{0.f,.69f,.1f,1.04f,.5f,3.88f,.9f,6.99f,1.f,7.19f};
    float value=0.f;
    for(unsigned i=1;i<5;++i)if(control<=points[i*2]){
        value=((points[i*2+1]-points[(i-1)*2+1])/(points[i*2]-points[(i-1)*2]))*
            (control-points[(i-1)*2])+points[(i-1)*2+1];break;
    }
    s.nativeRate=control;s.frequency=value;s.voice.increment=value/s.depthTiming.sampleRate;
}
bool setModTremoloFrequencyMac(float value,ModTremoloCoreState& s) noexcept {
#if defined(__APPLE__) && defined(__aarch64__)
    const float fs=s.depthTiming.sampleRate;
    if(!std::isfinite(value)||!std::isfinite(fs)||fs<=0.f)return false;
    const float increment=value/fs;
    if(!std::isfinite(increment))return false;
    s.frequency=value;s.voice.increment=increment;return true;
#else
    (void)value;(void)s;return false;
#endif
}
bool setModTremoloRateMac(float value,ModTremoloCoreState& s) noexcept {
#if defined(__APPLE__) && defined(__aarch64__)
    float hertz;
    if(!mac::mapMacModTremoloRate(value,hertz)||!setModTremoloFrequencyMac(hertz,s))return false;
    s.nativeRate=value;return true;
#else
    (void)value;(void)s;return false;
#endif
}
bool setModTremoloVoiceGateMac(float value,ModTremoloCoreState& s) noexcept {
#if defined(__APPLE__) && defined(__aarch64__)
    return mac::mapMacModTremoloVoiceTarget(value,s.voice.levelTarget);
#else
    (void)value;(void)s;return false;
#endif
}
bool setModTremoloVoiceRiseMac(float milliseconds,ModTremoloCoreState& s) noexcept {
#if defined(__APPLE__) && defined(__aarch64__)
    return mac::mapMacModTremoloVoiceStep(milliseconds,s.voice.slew.sampleRate,s.voice.levelRise);
#else
    (void)milliseconds;(void)s;return false;
#endif
}
bool setModTremoloVoiceFallMac(float milliseconds,ModTremoloCoreState& s) noexcept {
#if defined(__APPLE__) && defined(__aarch64__)
    return mac::mapMacModTremoloVoiceStep(milliseconds,s.voice.slew.sampleRate,s.voice.levelFall);
#else
    (void)milliseconds;(void)s;return false;
#endif
}
void setModTremoloIntensity(float value,ModTremoloCoreState& s) noexcept {
    s.intensity=value;setGainTarget(s.depth,s.depthTiming,value);
}
bool setModTremoloIntensityMac(float value,ModTremoloCoreState& s) noexcept {
#if defined(__APPLE__) && defined(__aarch64__)
    if(!std::isfinite(value)||value<0.f||value>1.f)return false;
    s.intensity=value;
    return amps::mac::setMacGainLinearTarget(s.depth,s.depthTiming,value)
        !=amps::mac::GainControlUpdate::rejected;
#else
    (void)value;(void)s;return false;
#endif
}
bool setModTremoloLevelOffsetMac(float value,ModTremoloCoreState& s,float* projectedValue) noexcept {
#if defined(__APPLE__) && defined(__aarch64__)
    if(!std::isfinite(value))return false;
    const float target=value+1.f;
    if(!std::isfinite(target))return false;
    if(projectedValue)*projectedValue=target;
    return amps::mac::setMacGainLinearTarget(s.level,s.levelTiming,target)
        !=amps::mac::GainControlUpdate::rejected;
#else
    (void)value;(void)s;(void)projectedValue;return false;
#endif
}
void prepareModTremoloCore(float rate,float control,float intensity,ModTremoloCoreState& s) noexcept {
    s=ModTremoloCoreState{};s.depthTiming.sampleRate=s.levelTiming.sampleRate=rate;
    s.voice.slew.sampleRate=rate;setModTremoloRate(control,s);
    setModTremoloIntensity(intensity,s);resetGainToTarget(s.depth);
}
bool prepareModTremoloCoreMac(float rate,float control,float intensity,ModTremoloCoreState& s) noexcept {
    if(rate!=48000.f||!std::isfinite(control)||control<0.f||control>1.f
       ||!std::isfinite(intensity)||intensity<0.f||intensity>1.f)return false;
    ModTremoloCoreState next;
    next.depthTiming={rate,10.f};next.levelTiming={rate,10.f};
    next.depth={0.f,0.f,0.f};next.level={0.f,0.f,0.f};
#if defined(__APPLE__) && defined(__aarch64__)
    if(!mac::prepareMacModSlewCoefficients(rate,next.voice.slew))return false;
#else
    return false;
#endif
    if(!setModTremoloRateMac(control,next)||!setModTremoloVoiceGateMac(1.f,next)
       ||!setModTremoloVoiceRiseMac(1000.f,next)||!setModTremoloVoiceFallMac(1000.f,next)
       ||!setModTremoloIntensityMac(intensity,next)||!setModTremoloLevelOffsetMac(0.f,next))return false;
    resetGainToTarget(next.depth);resetGainToTarget(next.level);
    s=next;return true;
}
void processModTremoloCoreBlock32(float* samples,ModTremoloCoreState& s) noexcept {
    s.voice.reportedPhase=s.voice.phase;
    for(unsigned i=0;i<32;++i){
        const float depth=advanceModScalarGain(s.depth);
        float wave=s.voice.level==0.f?s.voice.baseline:s.voice.output;
        if(s.voice.level!=0.f&&s.voice.level!=1.f)
            wave=(wave-s.voice.baseline)*s.voice.level+s.voice.baseline;
        const float level=advanceModScalarGain(s.level);
        const float extra=(level*s.voice.level+1.f)-s.voice.level;
        const float dry=1.f-depth,mix=wave*depth+dry;
        samples[i]=(extra*samples[i])*mix;
        advanceModPrimaryVoice(s.voice);
    }
}
bool processModTremoloCoreMacWaveBlock32(float* samples,ModTremoloCoreState& s) noexcept {
#if defined(__APPLE__) && defined(__aarch64__)
    const auto finiteGain=[](const GainState& g) noexcept {
        return std::isfinite(g.current)&&std::isfinite(g.target)&&std::isfinite(g.remainingSamples);
    };
    if(!samples||!finiteGain(s.depth)||!finiteGain(s.level))return false;
    s.voice.reportedPhase=s.voice.phase;
    for(unsigned i=0;i<32;++i){
        const float depth=advanceModScalarGain(s.depth);
        const float level=advanceModScalarGain(s.level);
        const auto frame=mac::evaluateMacTremoloVca(samples[i],depth,s.voice.output,
            s.voice.level,s.voice.baseline,level);
        if(!std::isfinite(frame.output)||!finiteGain(s.depth)||!finiteGain(s.level))return false;
        samples[i]=frame.output;
        if(!advanceModPrimaryVoiceMacWave(s.voice))return false;
    }
    return true;
#else
    (void)samples;(void)s;return false;
#endif
}
}
