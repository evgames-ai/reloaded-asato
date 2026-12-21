#include "RecoveredMacReverbAMix.hpp"
#include <cmath>

namespace reloaded::dsp::timefx::late::mac::arithmetic {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
void mixATapBlocks32(float* output,const FourTapBlocks& taps,
                     bool rightChannel) noexcept {
    constexpr float c0=0x1.99999ap-1f; // bits0x3f4ccccd.
    constexpr float c1=0x1.666666p-1f; // bits0x3f333333.
    constexpr float c2=0x1.333334p-1f; // bits0x3f19999a.
    constexpr float c3=0x1p-1f;       // bits0x3f000000.
    for(unsigned i=0;i<32;++i){
        float firstPair;
        // The four positions come from the retained A.R instruction graph.
        if(rightChannel&&(i==7||i==15||i==23||i==31)){
            const float p1=taps[1][i]*c1;
            firstPair=::fmaf(taps[0][i],c0,p1);
        }else{
            const float p0=taps[0][i]*c0;
            const float p1=taps[1][i]*c1;
            firstPair=p0+p1;
        }
        const float p2=taps[2][i]*c2;
        const float firstThree=firstPair+p2;
        const float p3=taps[3][i]*c3;
        output[i]=firstThree+p3;
    }
}
} // namespace reloaded::dsp::timefx::late::mac::arithmetic
