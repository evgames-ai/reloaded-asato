#include "RecoveredDynamicEq.hpp"
#include "../RecoveredFilterMath.hpp"
#include <cmath>

namespace reloaded::dsp::eq {
EqBiquadCoefficients makeDynamicCoefficients(RecoveredFilterType type,float frequency,float q,float gain) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    if(type==RecoveredFilterType::peak||type==RecoveredFilterType::lowShelfSecond
       ||type==RecoveredFilterType::highShelfSecond||type==RecoveredFilterType::bypass)
        return makeRecoveredFilterCoefficients(type,frequency,q,gain,48000.f);
    const float inverseRate=1.f/48000.f;
    float t=crtFilterTan((frequency*0x1.921fb6p+1f)*inverseRate);
    EqBiquadCoefficients c;
    switch(type) {
        case RecoveredFilterType::lowpassFirst: {
            const float a=1.f/(t+1.f);c.b0=c.b1=t*a;c.a1=(t-1.f)*a;break;
        }
        case RecoveredFilterType::highpassFirst: {
            const float a=1.f/(t+1.f);c.b0=a;c.b1=a*-1.f;c.a1=(t-1.f)*a;break;
        }
        case RecoveredFilterType::lowpassSecond: {
            t=1.f/t;const float squared=t*t,d=(1.f/q)*t;
            const float a=1.f/((d+1.f)+squared);
            c.b0=c.b2=a;c.b1=a*2.f;c.a1=(1.f-squared)*c.b1;c.a2=((1.f-d)+squared)*a;break;
        }
        case RecoveredFilterType::highpassSecond: {
            const float squared=t*t,d=(1.f/q)*t,a=1.f/((d+1.f)+squared);
            c.b0=c.b2=a;c.b1=a*-2.f;c.a1=(a*2.f)*(squared-1.f);c.a2=((1.f-d)+squared)*a;break;
        }
        case RecoveredFilterType::lowShelfFirst: {
            const float root=std::sqrt(gain),g=t*gain,a=1.f/(t+root);
            c.b0=(g+root)*a;c.b1=(g-root)*a;c.a1=(t-root)*a;break;
        }
        case RecoveredFilterType::highShelfFirst: {
            t=t*std::sqrt(gain);const float a=1.f/(t+1.f);
            c.b0=(gain+t)*a;c.b1=(t-gain)*a;c.a1=(t-1.f)*a;break;
        }
        default:break;
    }
    return c;
}
void processDynamicEqBlock32(float* left,float* right,DynamicEqState& state) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    for(unsigned chunk=0;chunk<32;chunk+=4) {
        for(unsigned band=0;band<11;++band) {
            auto& b=state.bands[band];
            const float frequencyDelta=b.frequency-b.currentFrequency;
            const float qDelta=b.q-b.currentQ;
            const float gainDelta=b.linearGain-b.currentGain;
            const bool f=std::fabs(frequencyDelta)>.01f;
            const bool q=std::fabs(qDelta)>.001f;
            const bool g=std::fabs(gainDelta)>.0001f;
            b.changedFlags=(b.changedFlags&0xff000000u)|(unsigned(f))|(unsigned(q)<<8)|(unsigned(g)<<16);
            b.currentFrequency=f?frequencyDelta*b.smoothing+b.currentFrequency:b.frequency;
            b.currentQ=q?qDelta*b.smoothing+b.currentQ:b.q;
            b.currentGain=g?gainDelta*b.smoothing+b.currentGain:b.linearGain;
            state.cascade.coefficients[band]=makeDynamicCoefficients(b.type,b.currentFrequency,b.currentQ,b.currentGain);
        }
        processEqCascadeChunk4(left+chunk,right+chunk,state.cascade);
    }
}
}
