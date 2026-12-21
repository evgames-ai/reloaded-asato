#include "RecoveredMacReverbBInput.hpp"
#include <cmath>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error "Mac Reverb B input requires macOS ARM64; no numerical fallback"
#endif

namespace reloaded::dsp::timefx::late::mac::arithmetic {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif

void finishBInputBlock32(float* mono,const float* leftShared,
                         float* rightLocalInOut,float sharedScale) noexcept {
    // CF first24: materialize right's shared product, add, then halve.
    for(unsigned i=0;i<24;++i){
        const float localRight=rightLocalInOut[i];
        const float sharedRight=sharedScale*localRight;
        rightLocalInOut[i]=sharedRight;
        const float sum=sharedRight+leftShared[i];
        mono[i]=sum*.5f;
    }
    // CF16e8a98/8aa4: preserve localRight for exactly8 fused consumers.
    // Its separately rounded shared product still belongs to the R output.
    for(unsigned i=24;i<32;++i){
        const float localRight=rightLocalInOut[i];
        rightLocalInOut[i]=sharedScale*localRight;
        const float sum=::fmaf(localRight,sharedScale,leftShared[i]);
        mono[i]=sum*.5f;
    }
}

void doubleBInputBlock32(float* diffuse,const float* mono) noexcept {
    // CF16e8f44..8fb4: retain negative zero and the actual FPCR semantics.
    for(unsigned i=0;i<32;++i)diffuse[i]=mono[i]+mono[i];
}
} // namespace reloaded::dsp::timefx::late::mac::arithmetic
