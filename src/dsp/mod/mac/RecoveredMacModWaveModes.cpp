#include "RecoveredMacModWaveModes.hpp"
#include "shape0/LocalShape0Wave.hpp"
#include "shape0/LocalShape0Math.hpp"
#include <cmath>

#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
namespace reloaded::dsp::mod::mac {
namespace {
float systemSine(float value,void*) noexcept {
    float(*volatile function)(float)=&::sinf;return function(value);
}
float systemPower(float base,float exponent,void*) noexcept {
    float(*volatile function)(float,float)=&::powf;return function(base,exponent);
}
}
bool sampleMacModWaveModeWithProviders(float source,ModCosineWaveState& state,
    const MacModWaveModeParameters& parameters,float& output,MacModWaveModeProviders providers) noexcept {
    const auto mode=parameters.mode;
    if(mode!=0u&&mode!=3u&&mode!=4u&&mode!=5u&&mode!=6u)return false;
    if(!std::isfinite(source)||!std::isfinite(state.phaseOffset)||!std::isfinite(state.previousPhase)
       ||!std::isfinite(source-state.phaseOffset))return false;
    if((mode==0u||mode==3u||mode==6u)&&!std::isfinite(state.split))return false;
    if(mode==0u&&(!std::isfinite(state.warp)||!providers.sine))return false;
    if(mode==3u&&(!std::isfinite(parameters.triangleGate)
       ||(parameters.triangleGate!=0.f&&(!std::isfinite(parameters.triangleExponent)||!providers.power))))return false;
    local_wave::PhaseHistory history{state.phase,state.previousPhase,state.wrap};
    const float phase=local_wave::normalizePhase(source,state.phaseOffset,history);
    if(!std::isfinite(phase))return false;
    state.phase=history.phase;state.previousPhase=history.previous;state.wrap=history.wrap;
    float value;
    if(mode==0u){
        const float warped=local_wave::warpPhase(phase,state.warp);
        const float normalized=local_wave::splitPhase(warped,state.split);
        const float angle=local_shape0::affineAngle(normalized);
        const float supplied=providers.sine(angle,providers.context);
        if(!std::isfinite(supplied))return false;
        value=::fmaf(supplied,.5f,.5f);
    }else if(mode==3u){
        if(parameters.triangleGate==0.f){
            if(phase<state.split)value=phase/state.split;
            else{
                const float numerator=state.split-phase,denominator=1.f-state.split;
                const float quotient=numerator/denominator;
                value=quotient+1.f;
            }
        }else{
            const bool rising=phase<state.split;
            float base;
            if(rising)base=phase/state.split;
            else{
                const float numerator=phase-state.split,denominator=1.f-state.split;
                base=numerator/denominator;
            }
            const float supplied=providers.power(base,parameters.triangleExponent,providers.context);
            if(!std::isfinite(supplied))return false;
            value=rising?supplied:1.f-supplied;
        }
    }else if(mode==4u)value=phase;
    else if(mode==5u)value=1.f-phase;
    else value=phase<state.split?1.f:0.f;
    const auto invert=static_cast<std::uint8_t>(state.invert);
    const float result=invert?1.f-value:value;
    if(!std::isfinite(result))return false;
    output=result;return true;
}
bool sampleMacModWaveMode(float source,ModCosineWaveState& state,
    const MacModWaveModeParameters& parameters,float& output) noexcept {
    return sampleMacModWaveModeWithProviders(source,state,parameters,output,{systemSine,systemPower,nullptr});
}
}
