#include "RecoveredMacModTremoloMath.hpp"
#include <cmath>

namespace reloaded::dsp::mod::mac {
TremoloVcaFrame evaluateMacTremoloVca(float input,float depth,float voiceOutput,
    float voiceLevel,float baseline,float level) noexcept {
    float wave=voiceLevel==0.f?baseline:voiceOutput;
    if(voiceLevel!=0.f&&voiceLevel!=1.f)
        wave=::fmaf(voiceOutput-baseline,voiceLevel,baseline);
    const float extra=::fmaf(level,voiceLevel,1.f)-voiceLevel;
    const float dry=1.f-depth;
    const float mix=::fmaf(depth,wave,dry);
    const float scaled=input*mix;
    return {wave,extra,mix,scaled*extra};
}
}
