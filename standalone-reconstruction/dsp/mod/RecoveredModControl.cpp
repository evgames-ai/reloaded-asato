#include "RecoveredModControl.hpp"
#include "../RecoveredFilterMath.hpp"
#include <cmath>

namespace reloaded::dsp::mod {
void renderModBlockRamp32(float* output,ModBlockRamp& s) noexcept {
    if(!s.active)s.current=s.target;
    const float delta=(s.target-s.current)*s.factor,initial=s.current;
    for(unsigned i=0;i<32;++i)output[i]=float(i)*delta+initial;
    s.current=output[31];
    if(std::fabs(s.target-s.current)<s.epsilon)s.active=0;
}
void advanceModSlew(ModSlewState& s) noexcept {
    if(s.mode==0){s.intermediate=s.current=s.target;return;}
    if(s.mode>4)return;
    const float rising=s.mode==3?1.f:s.attackStep;
    const float falling=s.mode==2?1.f:s.mode==4?s.attackStep:s.releaseStep;
    if(s.intermediate<s.target)s.intermediate=std::fmin(s.intermediate+rising,s.target);
    else if(s.intermediate>s.target)s.intermediate=std::fmax(s.intermediate-falling,s.target);
    const float delta=std::fabs(s.current-s.intermediate);
    if(s.current<s.intermediate){
        const float step=s.mode==3?1.f:delta*s.upCurve+s.minimumStep;
        s.current=std::fmin(step+s.current,s.intermediate);
    }else if(s.current>s.intermediate){
        const float step=s.mode==2?1.f:delta*(s.mode==4?s.upCurve:s.downCurve)+s.minimumStep;
        s.current=std::fmax(s.current-step,s.intermediate);
    }
}
float modCosineWaveSample(float phase,ModCosineWaveState& s) noexcept {
    float value=phase-s.phaseOffset;value=value-std::floor(value);s.phase=value;
    if(s.previousPhase>value&&s.previousPhase-value>.7f)s.wrap=1;
    else if(s.previousPhase<value&&value-s.previousPhase>.7f)s.wrap=-1;
    s.previousPhase=value;
    if(s.warp!=0.f){
        if(value>.5f)value=1.f-(1.f-value)/((s.warp*2.f)*(value-.5f)+1.f);
        else value=value/((s.warp-(s.warp*2.f)*value)+1.f);
    }
    if(value<s.split)value=value/(s.split*2.f);
    else value=(value-s.split)/(2.f-s.split*2.f)+.5f;
    const float angle=(value-.25f)*0x1.921fb6p+2f;
    // The original scalar sine is odd in this bounded domain. This wrapper
    // keeps negative angles inside the separately qualified positive port.
    const float sine=std::signbit(angle)?-crtFilterSin(-angle):crtFilterSin(angle);
    const float output=(sine+1.f)*.5f;
    return s.invert?1.f-output:output;
}
}
