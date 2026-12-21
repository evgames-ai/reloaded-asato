#include "RecoveredMacStarControlMapping.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::amps::mac {
namespace {
float fromBits(std::uint32_t word) noexcept {
    float value;std::memcpy(&value,&word,sizeof(value));return value;
}
bool physicalUnit(float x) noexcept {return std::isfinite(x)&&x>=0.f&&x<=1.f;}
float interpolateSourceOrder(float value,float x0,float y0,float x1,float y1) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    const float dx=x1-x0;
    const float dy=y1-y0;
    const float delta=value-x0;
    const float product=delta*dy;
    const float quotient=product/dx;
    return quotient+y0;
}
float gainTargetUnchecked(float physical) noexcept {
    const float tenth=fromBits(0x3dcccccd),fifth=fromBits(0x3e4ccccd);
    return physical<=fifth?interpolateSourceOrder(physical,0.f,tenth,fifth,fifth)
                          :interpolateSourceOrder(physical,fifth,fifth,1.f,1.f);
}
// Source ctor16b66fc..16b6730: first10 pairs from4f1d820 (80B), final
// pair overwritten by d9={1,0}, loaded16b60a4 from4f1b5e0. Do NOT read22
// consecutive floats at4f1d820: the literal's trailing pair belongs elsewhere.
constexpr std::uint32_t masterX[]{0x00000000,0x3dcccccd,0x3e4ccccd,0x3e99999a,
    0x3ecccccd,0x3f000000,0x3f19999a,0x3f333333,0x3f4ccccd,0x3f666666,0x3f800000};
constexpr std::uint32_t masterY[]{0xc2895c29,0xc1e8e148,0xc15051ec,0xc0e4cccd,
    0xc08d1eb8,0xc04a3d71,0xc01ccccd,0xbfa51eb8,0xbf0a3d71,0xbd23d70a,0x00000000};
} // namespace

bool starGainTargetFromPhysical(float physical,float& nativeTarget) noexcept {
    if(!physicalUnit(physical))return false;
    const float mapped=gainTargetUnchecked(physical);
    nativeTarget=mapped;return true;
}

bool starNativeTargetsFromControls(const StarControls& c,StarNativeControls& targets) noexcept {
    if(!physicalUnit(c.gain)||!physicalUnit(c.master)||!physicalUnit(c.treble)
       ||!physicalUnit(c.middle)||!physicalUnit(c.bass)||!physicalUnit(c.presence)
       ||!std::isfinite(c.mode)||c.mode<0.f||c.mode>2.f)return false;
    const StarNativeControls mapped{{gainTargetUnchecked(c.gain),c.treble,c.middle,c.bass,c.presence,c.master,c.mode}};
    targets=mapped;return true;
}

bool starMasterCompensationDecibels(float master,float& decibels) noexcept {
    if(!physicalUnit(master))return false;
    for(unsigned i=1;i<11;++i) {
        const float right=fromBits(masterX[i]);
        if(master<=right) {
            const float mapped=interpolateSourceOrder(master,fromBits(masterX[i-1]),fromBits(masterY[i-1]),right,fromBits(masterY[i]));
            decibels=mapped;return true;
        }
    }
    return false; // Unreachable for the validated [0,1] domain.
}
} // namespace reloaded::dsp::amps::mac
