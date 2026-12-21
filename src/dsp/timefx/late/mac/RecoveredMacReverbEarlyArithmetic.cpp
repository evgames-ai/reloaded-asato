#include "RecoveredMacReverbEarlyArithmetic.hpp"
#include <cmath>

namespace reloaded::dsp::timefx::late::mac::arithmetic {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
void accumulateEarlyTapBlock32(float* left,float* right,
    const float* tapLeft,const float* tapRight,float gainLeft,float gainRight) noexcept {
    for(unsigned i=0;i<32;++i){
        left[i]=::fmaf(tapLeft[i],gainLeft,left[i]);
        right[i]=::fmaf(tapRight[i],gainRight,right[i]);
    }
}
} // namespace reloaded::dsp::timefx::late::mac::arithmetic
