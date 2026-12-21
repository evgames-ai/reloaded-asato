#include "RecoveredFilterCoefficients.hpp"
#include "RecoveredFilterMath.hpp"
#include <cmath>

namespace reloaded::dsp {
EqBiquadCoefficients makeRecoveredFilterCoefficients(RecoveredFilterType type,
    float frequency, float q, float gain, float rate) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    EqBiquadCoefficients c;
    if (type == RecoveredFilterType::bypass) return c;
    if (type == RecoveredFilterType::peak) return makeEqType4Coefficients(frequency,q,gain,rate);
    if (type == RecoveredFilterType::lowShelfSecond || type == RecoveredFilterType::highShelfSecond) {
        const float root=std::fmax(0.0f,std::sqrt(gain));
        const float minus=root-1.0f,plus=root+1.0f;
        const float angle=(std::fmax(frequency,2.0f)*0x1.921fb6p+2f)/rate;
        const float cosine=crtFilterCos(angle),sine=crtFilterSin(angle);
        const float first=plus-cosine*minus;
        const float third=cosine*minus+plus;
        const float cosinePlus=cosine*plus;
        const float damping=(sine*std::sqrt(root))/q;
        if (type == RecoveredFilterType::highShelfSecond) {
            const float norm=1.0f/(first+damping);
            c.b0=((third+damping)*root)*norm;
            c.b1=((cosinePlus+minus)*(root*-2.0f))*norm;
            c.b2=((third-damping)*root)*norm;
            c.a2=(first-damping)*norm;
            c.a1=((minus-cosinePlus)*2.0f)*norm;
        } else {
            const float norm=1.0f/(third+damping);
            c.b0=((first+damping)*root)*norm;
            c.b1=((minus-cosinePlus)*(root*2.0f))*norm;
            c.b2=((first-damping)*root)*norm;
            c.a2=(third-damping)*norm;
            c.a1=(minus*-2.0f-cosinePlus*2.0f)*norm;
        }
        return c;
    }
    float tangent=crtFilterTan((frequency*0x1.921fb6p+1f)/rate);
    switch (type) {
        case RecoveredFilterType::lowpassFirst: {
            const float reciprocal=1.0f/(tangent+1.0f);
            c.b0=c.b1=reciprocal*tangent;
            c.b2=c.a2=0.0f;
            c.a1=(tangent-1.0f)*reciprocal;
            break;
        }
        case RecoveredFilterType::highpassFirst: {
            const float reciprocal=1.0f/(tangent+1.0f);
            c.b0=reciprocal; c.b1=reciprocal*-1.0f;
            c.b2=c.a2=0.0f;
            c.a1=(tangent-1.0f)*reciprocal;
            break;
        }
        case RecoveredFilterType::lowpassSecond: {
            tangent=1.0f/tangent;
            const float squared=tangent*tangent;
            const float damping=(1.0f/q)*tangent;
            const float reciprocal=1.0f/((damping+1.0f)+squared);
            c.b0=c.b2=reciprocal; c.b1=reciprocal*2.0f;
            c.a1=((1.0f-squared)*reciprocal)*2.0f;
            c.a2=((1.0f-damping)+squared)*reciprocal;
            break;
        }
        case RecoveredFilterType::highpassSecond: {
            const float squared=tangent*tangent;
            const float damping=(1.0f/q)*tangent;
            const float reciprocal=1.0f/((damping+1.0f)+squared);
            c.b0=c.b2=reciprocal; c.b1=reciprocal*-2.0f;
            c.a1=(reciprocal*2.0f)*(squared-1.0f);
            c.a2=((1.0f-damping)+squared)*reciprocal;
            break;
        }
        case RecoveredFilterType::lowShelfFirst: {
            const float root=std::sqrt(gain),reciprocal=1.0f/(root+tangent);
            c.b0=(tangent*gain+root)*reciprocal;
            c.b1=(tangent*gain-root)*reciprocal;
            c.a1=(tangent-root)*reciprocal; c.b2=c.a2=0.0f;
            break;
        }
        case RecoveredFilterType::highShelfFirst: {
            tangent=tangent*std::sqrt(gain);
            const float reciprocal=1.0f/(tangent+1.0f);
            c.b0=(tangent+gain)*reciprocal;
            c.b1=(tangent-gain)*reciprocal;
            c.a1=(tangent-1.0f)*reciprocal; c.b2=c.a2=0.0f;
            break;
        }
        default: break;
    }
    return c;
}

void setRecoveredFilter(RecoveredFilterState& state,RecoveredFilterType type,
    float frequency,float q,float gain,float scale) noexcept {
    state.frequency=frequency;state.q=q;state.linearGain=gain;state.type=type;state.postScale=scale;
    state.coefficients=makeRecoveredFilterCoefficients(type,frequency,q,gain,state.sampleRate);
}
}
