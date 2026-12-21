#pragma once
#include <algorithm>
#include <cmath>

namespace reloaded::dsp {
// Plain-value target legalization from142130ed0. The interval is anchored
// at minimum; retain float operations, including the multiply before add.
// Callers supply finite model values and the recovered descriptor range.
inline float nativeParameterTarget(float value,float minimum,float maximum,float interval) noexcept
{
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    if(interval>0.f)value=std::round((value-minimum)/interval)*interval+minimum;
    return std::max(minimum,std::min(maximum,value));
}

// Separate prepared965a ARM64 profile, Module delivery16608bc..16608d4.
// FRINTA rounds half away from zero; FMADD rounds the reconstruction once.
// Finite model values and finite, ordered descriptor bounds are required.
// The existing Windows target arithmetic above remains a distinct API.
inline float nativeMacParameterTarget(float value,float minimum,float maximum,float interval) noexcept
{
    if(interval>0.f) {
        const float delta=value-minimum;
        const float steps=std::round(delta/interval);
        value=std::fma(steps,interval,minimum);
    }
    return std::fmax(minimum,std::fmin(value,maximum));
}
}
