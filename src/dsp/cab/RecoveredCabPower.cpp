#include "RecoveredCabPower.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::cab {
namespace {
constexpr double expTable[64]{
#include "../amps/AmpPowerTable.inc"
};
}
float cabPowerNearOne(float base,float exponent)noexcept{
    if(!(base>=.96875f&&base<=1.03125f&&std::isfinite(exponent)))return std::pow(base,exponent);
    if(exponent==0.f)return 1.f;
    if(exponent==1.f)return base;
    const double delta=double(base)-1.;
    const double ratio=delta/(delta+2.);
    const double correction=ratio*delta;
    const double twice=ratio+ratio;
    const double square=twice*twice;
    const double lower=0x1.9999999bac6d4p-7*square+0x1.55555555554e6p-4;
    const double upper=0x1.c8034c85dfff0p-12*square+0x1.2492307f1519fp-9;
    const double cube=twice*square;
    const double fourth=square*square;
    const double seventh=fourth*cube;
    const double first=cube*lower,second=seventh*upper;
    const double combined=first+second;
    const double logarithm=delta+(combined-correction);
    const double product=double(exponent)*logarithm;
    if(!(product>= -80.&&product<=80.))return std::pow(base,exponent);
    const double scaled=product*0x1.71547652b82fep+6;
    const auto integer=static_cast<std::int32_t>(std::nearbyint(scaled));
    const double residual=product-double(integer)*0x1.62e42fefa39efp-7;
    const double squared=residual*residual;
    const double polynomial=squared*(0x1.5555555555555p-3*residual+.5)+residual;
    const double fraction=polynomial*expTable[std::uint32_t(integer)&63u]+expTable[std::uint32_t(integer)&63u];
    std::uint64_t word;std::memcpy(&word,&fraction,8);
    const auto whole=integer>=0?integer/64:-((-integer+63)/64);
    word+=std::uint64_t(whole)<<52;double result;std::memcpy(&result,&word,8);
    return float(result);
}
} // namespace reloaded::dsp::cab
