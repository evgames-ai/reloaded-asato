#include "RecoveredTapSquare.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::timefx::tape::tap {
namespace {
#include "TapSquareTables.inc"
}
float tapSquare(float x) noexcept {
    if(x==0.f)return 0.f;
    // Native boundary outside the reviewed non-underflow domain. This branch
    // does not claim the commercial CRT's errno/NaN/overflow handling.
    if(!std::isfinite(x)||std::fabs(x)<0x1p-20f||std::fabs(x)>2000.f)return x*x;
    double logarithm;
    const double base=x,delta=base-1.;
    if(std::fabs(delta)<.0625) {
        const double ratio=delta/(delta+2.);
        const double correction=ratio*delta;
        const double twice=ratio+ratio,square=twice*twice;
        const double lower=0x1.9999999bac6d4p-7*square+0x1.55555555554e6p-4;
        const double upper=0x1.c8034c85dfff0p-12*square+0x1.2492307f1519fp-9;
        const double cube=twice*square,fourth=square*square,seventh=fourth*cube;
        const double first=cube*lower,second=seventh*upper;
        logarithm=delta+((first+second)-correction);
    } else {
        std::uint64_t word;std::memcpy(&word,&base,8);
        const auto mantissa=word&0xfffffffffffffull;
        const unsigned index=unsigned(mantissa>>44)+unsigned((mantissa>>43)&1u);
        const std::uint64_t roundedWord=std::uint64_t(index|0x3fe00u)<<44;
        const std::uint64_t fractionWord=mantissa|0x3fe0000000000000ull;
        double rounded,fraction;std::memcpy(&rounded,&roundedWord,8);std::memcpy(&fraction,&fractionWord,8);
        const double residual=(rounded-fraction)*tapLogReciprocal[index];
        const double polynomial=(residual*residual)*(0x1.5555555555555p-2*residual+.5)+residual;
        const auto exponent=int((word>>52)&0x7ffu)-1023;
        logarithm=(double(exponent)*0x1.62e42fefa39efp-1+tapLogTable[index])-polynomial;
    }
    const double product=2.*logarithm;
    const auto integer=static_cast<std::int32_t>(std::nearbyint(product*0x1.71547652b82fep+6));
    const double residual=product-double(integer)*0x1.62e42fefa39efp-7;
    const double polynomial=(residual*residual)*(0x1.5555555555555p-3*residual+.5)+residual;
    const auto table=unsigned(integer)&63u;
    const double fraction=polynomial*tapExpTable[table]+tapExpTable[table];
    std::uint64_t word;std::memcpy(&word,&fraction,8);
    const auto whole=integer>=0?integer/64:-((-integer+63)/64);
    word+=std::uint64_t(whole)<<52;double result;std::memcpy(&result,&word,8);
    return float(result);
}
}
