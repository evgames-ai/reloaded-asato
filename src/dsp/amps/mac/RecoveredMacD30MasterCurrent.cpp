#include "RecoveredMacD30MasterCurrent.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::amps::mac {
namespace {
float fromBits(std::uint32_t word) noexcept {
    float value;std::memcpy(&value,&word,4);return value;
}
// First10 pairs are literal4f1d7d0..4f1d820; the final pair is overwritten
// from the separate literal4f1b5e0. These are source DATA, not fitted values.
constexpr std::uint32_t xs[]{0,0x3dcccccd,0x3e4ccccd,0x3e99999a,0x3ecccccd,
    0x3f000000,0x3f19999a,0x3f333333,0x3f4ccccd,0x3f666666,0x3f800000};
constexpr std::uint32_t ys[]{0xc22e70a4,0xc207999a,0xc12c28f6,0xc09570a4,
    0xc02eb852,0xbfe8f5c3,0xbf6b851f,0xbea8f5c3,0xbcf5c28f,0xbe0f5c29,0};
float curveDecibels(float current) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    for(unsigned i=1;i<11;++i) {
        const float right=fromBits(xs[i]);
        if(current<=right) {
            const float left=fromBits(xs[i-1]);
            const float low=fromBits(ys[i-1]);
            const float high=fromBits(ys[i]);
            const float width=right-left;
            const float height=high-low;
            const float offset=current-left;
            const float product=height*offset;
            const float quotient=product/width;
            return quotient+low;
        }
    }
    return fromBits(ys[10]);
}
}

bool deliverD30MasterCurrent(float current,D30NativeControls& rawCurrent,
                             D30ActiveLevels& levels) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    if(!std::isfinite(current))return false;
    rawCurrent[2]=current;
    const float exponent=curveDecibels(current)*0x1.99999ap-5f;
    levels.compensationLinear=::__exp10f(exponent);
    return true;
}
} // namespace reloaded::dsp::amps::mac
