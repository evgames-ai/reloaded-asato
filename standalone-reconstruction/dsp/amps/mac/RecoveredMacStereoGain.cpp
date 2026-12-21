#include "RecoveredMacStereoGain.hpp"
#include <array>
#include <cmath>

namespace reloaded::dsp::amps::mac {
void processStereoGainBlock32(float* left,float* right,GainState& state) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    constexpr float epsilon=0x1.4f8b58p-17f; //3727c5ac
    if(std::fabs(state.target-state.current)>epsilon&&state.remainingSamples>0.f) {
        const float difference=state.target-state.current;
        const float scaled=difference*32.f;
        const float blockDelta=scaled/state.remainingSamples;
        const float next=state.current+blockDelta;
        std::array<float,32> coefficients;
        coefficients[0]=state.current;
        for(unsigned i=1;i<32;++i)
            coefficients[i]=std::fma(blockDelta,.03125f,coefficients[i-1]);
        for(unsigned i=0;i<32;++i)left[i]=left[i]*coefficients[i];
        for(unsigned i=0;i<32;++i)right[i]=right[i]*coefficients[i];
        state.remainingSamples=std::fmax(state.remainingSamples-32.f,0.f);
        state.current=next;
    } else {
        state.current=state.target;
        state.remainingSamples=0.f;
        for(unsigned i=0;i<32;++i)left[i]=left[i]*state.target;
        for(unsigned i=0;i<32;++i)right[i]=right[i]*state.target;
    }
}
} // namespace reloaded::dsp::amps::mac
