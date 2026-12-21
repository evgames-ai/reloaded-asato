#include "RecoveredInputGate.hpp"
#include "../amps/RecoveredParameterMapping.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace reloaded::dsp::gate {
namespace {
float f32(std::uint32_t word)noexcept{float value;std::memcpy(&value,&word,4);return value;}
float piecewise(float x,const std::array<float,3>& y)noexcept{
    constexpr std::array<float,3> grid{0.f,.7f,1.f};
    for(unsigned i=1;i<3;++i)if(x<=grid[i]){
        const float slope=(y[i]-y[i-1])/(grid[i]-grid[i-1]);
        const float product=slope*(x-grid[i-1]);return product+y[i-1];
    }
    return 0.f;
}
void resetSmoother(GateSmoother& s,float sampleRate,float value)noexcept{
    s.timing.sampleRate=sampleRate;setGainTarget(s.gain,s.timing,value);resetGainToTarget(s.gain);
}
}
bool prepareInputGate(InputGateState& s,float fs)noexcept{
    if(!(std::isfinite(fs)&&fs>=8000.f&&fs<=96000.f&&
         std::isfinite(s.meanMillisecondsA)&&s.meanMillisecondsA>=.1f&&s.meanMillisecondsA<=1000.f&&
         std::isfinite(s.meanMillisecondsB)&&s.meanMillisecondsB>=.1f&&s.meanMillisecondsB<=1000.f&&
         std::isfinite(s.meterHoldSeconds)&&s.meterHoldSeconds>=0.f&&s.meterHoldSeconds<=60.f))return false;
    s.sampleRate=fs;s.releaseScale=48.f/fs;s.releaseSamples=std::int32_t(std::round(fs));
    const float first=(s.meanMillisecondsA*.001f)*fs;
    const float second=(s.meanMillisecondsB*.001f)*fs;
    s.meanCoefficientA=amps::crtParameterExp(-1.f/first);s.meanCoefficientB=amps::crtParameterExp(-1.f/second);
    s.meanMeterA=0.f;s.meanHistoryA=s.meanHistoryB=0.f;
    resetSmoother(s.slopeSmoother,fs,s.slope);resetSmoother(s.thresholdSmoother,fs,s.threshold);
    s.meterSampleRate=fs;s.meterHoldSamples=std::uint32_t(std::round(fs*s.meterHoldSeconds));return true;
}
bool setInputGateThresholdNormalized(InputGateState& s,float value)noexcept{
    if(!(std::isfinite(value)&&value>=0.f&&value<=1.f))return false;
    const float slope=piecewise(value,{3.5f,f32(0x408c360b),6.f});
    const float decibels=piecewise(value,{-90.f,-40.f,-10.f});
    s.slope=slope;setGainTarget(s.slopeSmoother.gain,s.slopeSmoother.timing,slope);
    s.threshold=decibels*s.thresholdScale+s.thresholdOffset;
    setGainTarget(s.thresholdSmoother.gain,s.thresholdSmoother.timing,s.threshold);return true;
}
void initializeInputGate(InputGateState& s)noexcept{
    std::memset(&s,0,sizeof(s));s.sampleRate=48000.f;s.releaseScale=.001f;
    s.meanMillisecondsA=f32(0x4121999a);s.meanMillisecondsB=f32(0x412ccccd);
    s.threshold=.17f;s.slope=3.f;s.rawGain=1.f;
    s.thresholdSmoother.timing={48000.f,10.f};s.slopeSmoother.timing={48000.f,10.f};
    s.releaseSamples=-1;s.thresholdScale=f32(0x3d16cb94);s.thresholdOffset=f32(0x3e8faee8);
    s.meterMinimum=1.f;s.meterSampleRate=48000.f;s.meterHoldSeconds=10.f;s.meterReset=1.f;
    prepareInputGate(s,48000.f);
    s.meterHoldSeconds=1.f;s.meterHoldSamples=std::uint32_t(std::round(s.meterSampleRate));
    s.slope=3.5f;setGainTarget(s.slopeSmoother.gain,s.slopeSmoother.timing,s.slope);
    s.meanMillisecondsA=f32(0x412ccccd);s.meanCoefficientA=amps::crtParameterExp(-1.f/(s.sampleRate*f32(0x3c30f27c)));
    s.meanMillisecondsB=f32(0x4121999a);s.meanCoefficientB=amps::crtParameterExp(-1.f/(s.sampleRate*f32(0x3c257a79)));
    s.threshold=s.thresholdOffset-s.thresholdScale*80.f;
    setGainTarget(s.thresholdSmoother.gain,s.thresholdSmoother.timing,s.threshold);s.flags=0;
}
bool resetInputGate(InputGateState& s,float sampleRate,float normalized)noexcept{
    if(!(std::isfinite(sampleRate)&&sampleRate>=8000.f&&sampleRate<=96000.f&&std::isfinite(normalized)&&normalized>=0.f&&normalized<=1.f))return false;
    initializeInputGate(s);prepareInputGate(s,sampleRate);return setInputGateThresholdNormalized(s,normalized);
}
void renderInputGateGainBlock32(float* samples,InputGateState& s)noexcept{
    std::array<float,32> slopes,thresholds;
    renderGainBlock32(slopes.data(),s.slopeSmoother.gain);renderGainBlock32(thresholds.data(),s.thresholdSmoother.gain);
    for(unsigned i=0;i<32;++i)samples[i]=samples[i]*2.f;
    for(unsigned i=0;i<32;++i){
        const float squared=samples[i]*samples[i];
        const float detected=amps::crtParameterLog(squared+1.f);
        const float inputA=(1.f-s.meanCoefficientA)*detected,previousA=s.meanCoefficientA*s.meanHistoryA;
        const float meanA=inputA+previousA;
        const float inputB=(1.f-s.meanCoefficientB)*detected,previousB=s.meanCoefficientB*s.meanHistoryB;
        const float meanB=inputB+previousB;
        s.meanHistoryA=s.meanMeterA=meanA;s.meanHistoryB=meanB;
        const float logarithmA=amps::crtParameterLog(meanA+1.e-10f);
        s.meanMeterB=meanB;
        const float logarithmB=amps::crtParameterLog(meanB+1.e-10f);
        const float weightedB=logarithmB*.8f;
        const float difference=logarithmA-weightedB;
        const float shifted=thresholds[i]-difference;
        const float exponent=-(shifted*slopes[i]);
        const float candidate=amps::crtParameterExp(exponent);
        const float raw=std::fmax(0.f,std::fmin(1.f,candidate));
        float result;
        if(raw<=.99f){
            const float releaseExponent=float(-s.releaseSamples)*s.releaseScale;
            const float release=amps::crtParameterExp(releaseExponent);
            const float numerator=1.f-raw,denominator=std::fmax(1.f-release,.01f);
            const float ratio=numerator/denominator;
            float shape;
            if(ratio>=f32(0x3f75c28f)){
                if(ratio>=1.f)shape=1.f;
                else{
                    const float first=(ratio-f32(0x3f75c28f))*f32(0x41c7fff9);
                    shape=first*f32(0x3def34d8)+f32(0x3f621965);
                }
            }else shape=ratio*f32(0x3f6b851f);
            s.releaseSamples=std::min(int(std::floor(s.sampleRate)),s.releaseSamples+1);
            result=std::fmax(1.f-numerator*shape,0.f);
        }else{s.releaseSamples=1;result=raw;}
        s.rawGain=raw;samples[i]=result;
        if(s.meterMinimum<=raw){
            ++s.meterElapsed;if(s.meterElapsed>=s.meterHoldSamples){s.meterMinimum=s.meterReset;s.meterElapsed=0;}
        }else{s.meterMinimum=raw;s.meterElapsed=0;}
    }
}
void processInputGateBlock32(float* audio,const float* detector,InputGateState& s)noexcept{
    std::array<float,32> gains;std::memcpy(gains.data(),detector,128);renderInputGateGainBlock32(gains.data(),s);
    for(unsigned i=0;i<32;++i)audio[i]=gains[i]*audio[i];
}
} // namespace reloaded::dsp::gate
