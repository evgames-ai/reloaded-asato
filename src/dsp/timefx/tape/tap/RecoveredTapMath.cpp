#include "RecoveredTapMath.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::timefx::tape::tap {
namespace {
constexpr std::array<double,64> table{{
#include "../../../amps/AmpPowerTable.inc"
}};
}
bool tapExpWithinNumericDomain(float value) noexcept {
    return std::isfinite(value)&&double(value)*0x1.71547652b82fep+6>=-9600.0&&value<=80.f;
}
float tapExp(float value) noexcept {
    if(!tapExpWithinNumericDomain(value)) {
        if(value<0.f)return 0.f;
        return std::exp(value);
    }
    const double scaled=double(value)*0x1.71547652b82fep+6;
    const int n=static_cast<int>(std::nearbyint(scaled));
    const unsigned index=unsigned(n)&63u;
    const double residual=double(value)-double(n)*0x1.62e42fefa39efp-7;
    const double square=residual*residual;
    const double correction=square*(residual*(1.0/6.0)+.5)+residual;
    const double combined=correction*table[index]+table[index];
    const auto exponent=(n-int(index))/64;
    const std::uint64_t word=std::uint64_t(exponent+1023)<<52;
    double scale;std::memcpy(&scale,&word,8);
    return float(combined*scale);
}
}
