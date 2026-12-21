#include "RecoveredMacModChorusControl.hpp"
#include <cmath>
#include <cstring>

namespace reloaded::dsp::mod::mac {
namespace {
bool finiteShape(const MacModChorusShape& shape) noexcept {
    return std::isfinite(shape.upScale)&&std::isfinite(shape.downScale)
        &&std::isfinite(shape.split)&&shape.split>0.f&&shape.split<1.f
        &&std::isfinite(shape.leftSlope)&&std::isfinite(shape.rightSlope)
        &&std::isfinite(shape.blend);
}
// Shared arithmetic only. Callers validate phase/shape before evaluation.
bool evaluateShape(float phase,const MacModChorusShape& shape,float& result) noexcept {
    const float p=phase<shape.split?shape.leftSlope*phase
        :std::fma(shape.rightSlope,phase-shape.split,.5f);
    if(!std::isfinite(p))return false;
    const float rawUp=shape.upScale*p;
    const float rawDown=std::fma(-p,shape.downScale,shape.downScale);
    if(!std::isfinite(rawUp)||!std::isfinite(rawDown))return false;
    const float up=std::fmax(std::fmin(rawUp,1.f),-1.f);
    const float down=std::fmax(std::fmin(rawDown,1.f),-1.f);
    const float wave=(up-1.f)+down;
    const float value=std::fma(std::fma(wave,-2.f,1.f),shape.blend,wave);
    if(!std::isfinite(value))return false;
    result=value;return true;
}
}

bool macModChorusRateHertz(float rate,float& result) noexcept {
    if(!std::isfinite(rate)||rate<0.f||rate>1.f)return false;
    constexpr float points[][2]={{0.f,.69f},{.1f,1.04f},{.5f,3.88f},
                                  {.9f,6.99f},{1.f,7.19f}};
    for(unsigned i=1;i<5;++i) {
        if(rate<=points[i][0]) {
            const float range=points[i][0]-points[i-1][0];
            const float delta=points[i][1]-points[i-1][1];
            const float position=rate-points[i-1][0];
            const float scaled=delta*position;
            const float fraction=scaled/range;
            result=fraction+points[i-1][1];return true;
        }
    }
    return false; // Finite0..1 always matches the last interval.
}

bool sampleMacModChorusMeter(float phase,const MacModChorusShape& shape,
                            float& result) noexcept {
    if(!std::isfinite(phase)||phase<0.f||phase>1.f||!finiteShape(shape))return false;
    return evaluateShape(phase,shape,result);
}

bool renderMacModChorusTriangle32(float* output,MacModClockState& clock,
                                 const MacModChorusShape& shape) noexcept {
    if(output==nullptr||!std::isfinite(clock.phase)||clock.phase<0.f||clock.phase>1.f
       ||!std::isfinite(clock.increment)||clock.increment<0.f
       ||!finiteShape(shape))return false;
    float phases[32],values[32];
    float phase=clock.phase;
    for(unsigned i=0;i<32;++i) {
        phases[i]=phase;
        const float next=phase+clock.increment;
        if(!std::isfinite(next))return false;
        phase=next-std::floor(next);
    }
    for(unsigned i=0;i<32;++i) {
        if(!evaluateShape(phases[i],shape,values[i]))return false;
    }
    std::memcpy(output,values,sizeof(values));
    clock.phase=phase;return true;
}

bool processMacModChorusControl32(float* output,MacModClockState& clock,
                                 MacModClockTimeline& timeline,const ModSourceClock* source,
                                 float rate,const MacModChorusShape& shape) noexcept {
    if(output==nullptr)return false;
    MacModClockState nextClock;
    MacModClockTimeline nextTimeline;
    std::memcpy(&nextClock,&clock,sizeof(clock));
    std::memcpy(&nextTimeline,&timeline,sizeof(timeline));
    float hertz,values[32];
    if(!applyMacModClockContext32(nextClock,nextTimeline,source)
       ||!macModChorusRateHertz(rate,hertz)
       ||!refreshMacModClockChorusHertz(nextClock,hertz)
       ||!renderMacModChorusTriangle32(values,nextClock,shape))return false;
    std::memcpy(output,values,sizeof(values));
    std::memcpy(&clock,&nextClock,sizeof(clock));
    std::memcpy(&timeline,&nextTimeline,sizeof(timeline));return true;
}
} // namespace reloaded::dsp::mod::mac
