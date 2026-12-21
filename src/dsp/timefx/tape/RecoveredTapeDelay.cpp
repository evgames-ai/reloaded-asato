#include "RecoveredTapeDelay.hpp"
#include <algorithm>

namespace reloaded::dsp::timefx::tape {
void processTapeDelayBlock32(float* left,float* right,TapeDelayState& s,TapeSaturationArena& arena) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    std::array<float,32> originalL,originalR,delayedL,delayedR;
    std::copy_n(left,32,originalL.begin());std::copy_n(right,32,originalR.begin());
    applyTapeStereoSourceGain32(left,right,s.input);
    std::copy_n(left,32,delayedL.begin());std::copy_n(right,32,delayedR.begin());
    for(unsigned j=0;j<32;++j){const auto write=s.latencyIndex,read=(write-static_cast<std::uint32_t>(s.latency))&127u;
        s.latencyRings[2][write]=originalL[j];s.latencyRings[3][write]=originalR[j];
        s.latencyRings[0][write]=delayedL[j];s.latencyRings[1][write]=delayedR[j];
        originalL[j]=s.latencyRings[2][read];originalR[j]=s.latencyRings[3][read];
        delayedL[j]=s.latencyRings[0][read];delayedR[j]=s.latencyRings[1][read];
        s.latencyIndex=(write+1u)&127u;
    }
    for(unsigned j=0;j<32;++j){const float a=left[j]*.5f,b=right[j]*.5f;left[j]=a+b;}
    processTapeTwoBandMonoBlock32(left,s.inputFilters);std::copy_n(left,32,right);
    processTapeCoreBlock32(left,right,s.core,arena);
    for(unsigned j=3;j>0;--j)processTapeStereoBandBlock32(left,right,s.tone[j-1]);
    applyTapeStereoSourceGain32(left,right,s.driveCompensation);
    applyTapeStereoSourceGain32(left,right,s.polarity);
    applyTapeStereoSourceGain32(originalL.data(),originalR.data(),s.bypassDry);
    applyTapeStereoSourceGain32(delayedL.data(),delayedR.data(),s.delayedDry);
    applyTapeStereoSourceGain32(left,right,s.wet);
    for(unsigned j=0;j<32;++j){left[j]=delayedL[j]+left[j];right[j]=delayedR[j]+right[j];}
    for(unsigned j=0;j<32;++j){left[j]=originalL[j]+left[j];right[j]=originalR[j]+right[j];}
}
}
