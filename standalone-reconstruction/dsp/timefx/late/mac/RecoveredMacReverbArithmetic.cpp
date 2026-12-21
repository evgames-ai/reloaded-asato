#include "RecoveredMacReverbArithmetic.hpp"
#include <cmath>

namespace reloaded::dsp::timefx::late::mac::arithmetic {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
namespace {
float fma32(float first,float second,float addend) noexcept {
    return ::fmaf(first,second,addend);
}
}

OscillatorPair oscillatorStep(float oldX,float oldY,float increment) noexcept {
    const float x=fma32(-oldY,increment,oldX);
    const float y=fma32(x,increment,oldY);
    return {x,y};
}

void modulatedRingBlock32(float* output,const LateRing& ring,
                          std::int32_t delay,float previous,float next) noexcept {
    const auto base=static_cast<std::int32_t>(ring.writeIndex)-delay+
                    static_cast<std::int32_t>(ring.size);
    const auto size=static_cast<std::int32_t>(ring.size);
    const float increment=(next-previous)*.03125f;
    float modulation=previous;
    for(std::int32_t i=0;i<32;++i){
        const float integral=std::floor(modulation);
        const float fraction=modulation-integral;
        const auto index=base+i-static_cast<std::int32_t>(integral);
        // CF177e4e0..4ec: read b first, round a-b, then fuse its interpolation.
        const float b=ring.samples[(index+1)%size];
        const float a=ring.samples[index%size];
        const float difference=a-b;
        output[i]=fma32(difference,fraction,b);
        modulation=modulation+increment;
    }
}

void pointSixAccumulateBlock32(float* accumulator,const float* input,
                               bool subtract) noexcept {
    constexpr float coefficient=0x1.333334p-1f; // float32 bits0x3f19999a.
    for(unsigned i=0;i<32;++i){
        const float sample=input[i];
        const float old=accumulator[i];
        accumulator[i]=subtract?fma32(-sample,coefficient,old):
                                fma32(sample,coefficient,old);
    }
}

void feedbackBlock32(float* branch,const float* input,float coefficient) noexcept {
    for(unsigned i=0;i<32;++i)
        branch[i]=fma32(branch[i],coefficient,input[i]);
}

void feedbackPairBlock32(float* branchA,float* branchB,const float* input,
                         float coefficient) noexcept {
    for(unsigned i=0;i<32;++i){
        branchA[i]=fma32(branchA[i],coefficient,input[i]);
        branchB[i]=fma32(coefficient,branchB[i],input[i]);
    }
}
} // namespace reloaded::dsp::timefx::late::mac::arithmetic
