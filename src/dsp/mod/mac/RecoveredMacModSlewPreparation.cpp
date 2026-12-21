#include "RecoveredMacModSlewPreparation.hpp"
#include <cmath>

#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
namespace reloaded::dsp::mod::mac {
namespace {
float ordinaryPower(float base,float exponent,void*) noexcept {
    float(*volatile function)(float,float)=&::powf;
    return function(base,exponent);
}
}
bool prepareMacModSlewCoefficientsWithPower(float fs,ModSlewState& s,
    MacModSlewPowerFunction power,void* context) noexcept {
    if(!power||!std::isfinite(fs)||fs<=0.f||!std::isfinite(s.attack)
       ||!std::isfinite(s.release)||!std::isfinite(s.upTime)||!std::isfinite(s.downTime))return false;
    const float scale=(s.useTimeScale&255u)?s.timeScale:1.f;
    if(!std::isfinite(scale))return false;
    constexpr float epsilon=0x1.7c6f8cp-16f,curve=0x1.d208a6p-14f;
    const float attackSum=s.attack+epsilon,attackDenominator=attackSum*fs;
    const float attack=scale/attackDenominator;
    const float releaseSum=s.release+epsilon,releaseDenominator=releaseSum*fs;
    const float release=scale/releaseDenominator;
    const float upSum=s.upTime+curve,upRatio=curve/upSum;
    const float upBase=1.f-upRatio;
    const float scaledRate=scale*44100.f,exponent=scaledRate/fs;
    const float upPower=power(upBase,exponent,context);
    const float up=1.f-upPower;
    const float downSum=s.downTime+curve,downRatio=curve/downSum;
    const float downBase=1.f-downRatio;
    const float downPower=power(downBase,exponent,context);
    const float scaledMinimum=scale*0x1.47ae14p-7f;
    const float down=1.f-downPower,minimum=scaledMinimum/fs;
    if(!std::isfinite(attack)||!std::isfinite(release)||!std::isfinite(up)
       ||!std::isfinite(down)||!std::isfinite(minimum))return false;
    s.sampleRate=fs;s.attackStep=attack;s.releaseStep=release;
    s.upCurve=up;s.downCurve=down;s.minimumStep=minimum;
    return true;
}
bool prepareMacModSlewCoefficients(float sampleRate,ModSlewState& s) noexcept {
    return prepareMacModSlewCoefficientsWithPower(sampleRate,s,ordinaryPower,nullptr);
}
}
