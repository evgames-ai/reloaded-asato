#pragma once
#include "../RecoveredLatePrimitives.hpp"

namespace reloaded::dsp::timefx::late::mac::arithmetic {
// OWN numerical leaves for the selected CF operation graphs. No native
// receiver, allocation, cold, parameter producer or instruction-cadence ABI.
// Caller supplies finite binary32 operands/intermediates, RN FPCR0/FZ1,
// exclusive storage and exactly32 floats per block. No helper changes FPCR.
struct OscillatorPair {float x,y;};
// The caller retains its existing grouped state publication and scaling.
OscillatorPair oscillatorStep(float oldX,float oldY,float increment) noexcept;
// Positive allocated ring, valid index and disjoint output/ring/descriptor.
// All index/conversion expressions must fit int32 and j,j+1 be nonnegative.
// Read-only: neither descriptor, ring samples nor modulation owners advance.
void modulatedRingBlock32(float* output,const LateRing&,std::int32_t delay,
                          float previous,float next) noexcept;
// Input and in/out accumulator blocks are disjoint; c is exactly0x3f19999a.
void pointSixAccumulateBlock32(float* accumulator,const float* input,bool subtract) noexcept;
// Input is disjoint from the in/out branch. Branch-first product operands.
void feedbackBlock32(float* branch,const float* input,float coefficient) noexcept;
// Three disjoint blocks. Preserve OWN per-sample A-then-B publication;
// A uses branch*coefficient, B coefficient*branch, each with one fused add.
void feedbackPairBlock32(float* branchA,float* branchB,const float* input,
                         float coefficient) noexcept;
} // namespace reloaded::dsp::timefx::late::mac::arithmetic
