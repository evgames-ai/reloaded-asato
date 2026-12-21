#include "RecoveredMacStarCurrentMaster.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::amps::mac {
namespace {
float fromBits(std::uint32_t bits) noexcept {
    float result;std::memcpy(&result,&bits,4);return result;
}
// Source ctor composes the first80B at4f1d820 with the last pair{1,0}
// overwritten from preserved d9, literal4f1b5e0. Immutable scalar DATA only.
constexpr std::uint32_t masterX[]{0,0x3dcccccd,0x3e4ccccd,0x3e99999a,
    0x3ecccccd,0x3f000000,0x3f19999a,0x3f333333,0x3f4ccccd,0x3f666666,0x3f800000};
constexpr std::uint32_t masterY[]{0xc2895c29,0xc1e8e148,0xc15051ec,0xc0e4cccd,
    0xc08d1eb8,0xc04a3d71,0xc01ccccd,0xbfa51eb8,0xbf0a3d71,0xbd23d70a,0};
float decibelsFromCurrent(float current) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    for(unsigned i=1;i<11;++i) {
        const float right=fromBits(masterX[i]);
        if(current<=right) {
            const float left=fromBits(masterX[i-1]);
            const float low=fromBits(masterY[i-1]);
            const float high=fromBits(masterY[i]);
            const float width=right-left;
            const float height=high-low;
            const float delta=current-left;
            const float product=height*delta;
            const float ratio=product/width;
            return ratio+low;
        }
    }
    return fromBits(masterY[10]);
}
}

bool starMasterFromFiniteCurrent(float current,StarMasterCurrent& output) noexcept {
    if(!std::isfinite(current))return false;
    const float decibels=decibelsFromCurrent(current);
    output.nativeCurrent=current;
    output.compensationDecibels=decibels;
    return true;
}
} // namespace reloaded::dsp::amps::mac
