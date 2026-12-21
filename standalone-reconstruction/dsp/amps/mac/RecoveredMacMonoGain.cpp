#include "RecoveredMacMonoGain.hpp"
#include <cmath>

namespace reloaded::dsp::amps::mac {
void processMonoGainBlock32(float* samples,GainState& state) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    constexpr float epsilon=0x1.4f8b58p-17f; //3727c5ac
    if(std::fabs(state.target-state.current)>epsilon&&state.remainingSamples>0.f) {
        const float difference=state.target-state.current;
        const float scaled=difference*32.f;
        const float blockDelta=scaled/state.remainingSamples;
        const float next=state.current+blockDelta;
        float value=state.current;
        for(unsigned i=0;i<32;++i) {
            samples[i]=samples[i]*value;
            if(i!=31)value=std::fma(blockDelta,.03125f,value);
        }
        state.remainingSamples=std::fmax(state.remainingSamples-32.f,0.f);
        state.current=next;
    } else {
        state.current=state.target;
        state.remainingSamples=0.f;
        for(unsigned i=0;i<32;++i)samples[i]=samples[i]*state.target;
    }
}
} // namespace reloaded::dsp::amps::mac
