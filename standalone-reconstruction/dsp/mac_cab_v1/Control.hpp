#pragma once
#include "Channel.hpp"
#include <math.h>

namespace reloaded::dsp::experimental::mac_cab_v1 {
// Closed physical cached-value transform in1776dac channel prepare:
// FMA(rawDb,bits3d4ccccd,bitsbe99999a), current libSystem __exp10f,
// then FNEG when FRINTA(rawPhase)>0. Public projection/units, parameter
// callbacks, prepare reset/snap and Source constructor remain separate.
// Conditional math composition: selected-CF static import at1ed3b30 was
// identified as___exp10f; Source runtime binding/purity was not observed.
inline bool channelLevelPhaseTarget(float rawDb,float rawPhase,float& target) noexcept {
    if(!finite(rawDb)||!finite(rawPhase))return false;
    const float exponent=std::fma(rawDb,fromBits(0x3d4ccccdu),fromBits(0xbe99999au));
    if(!finite(exponent))return false;
    float value=::__exp10f(exponent);
    if(std::round(rawPhase)>0.f)value=-value;
    if(!finite(value))return false;
    target=value;return true;
}
inline bool scheduleChannelLevelPhase(ChannelBankState& bank,float rawDb,float rawPhase) noexcept {
    float target;
    return channelLevelPhaseTarget(rawDb,rawPhase,target)
        &&scheduleTarget(bank.sharedLevelPhase,target)!=TargetResult::unsupported;
}
} // namespace reloaded::dsp::experimental::mac_cab_v1
