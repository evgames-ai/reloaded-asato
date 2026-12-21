#include "RecoveredParameterMapping.hpp"
#include "../cab/RecoveredCustomIRMath.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::amps {
namespace {
float f32(std::uint32_t bits) noexcept {float value;std::memcpy(&value,&bits,4);return value;}
std::uint32_t bits(float value) noexcept {std::uint32_t result;std::memcpy(&result,&value,4);return result;}
double f64(std::uint64_t bits) noexcept {double value;std::memcpy(&value,&bits,8);return value;}
#include "ParameterLogTables.inc"
static constexpr std::array<double,64> expTable {{
#include "AmpPowerTable.inc"
}};
int nearestEven(double value) noexcept {
    const double low=std::floor(value),fraction=value-low;
    const int integer=static_cast<int>(low);
    if(fraction<.5)return integer;
    if(fraction>.5)return integer+1;
    return (integer&1)?integer+1:integer;
}
}
float crtParameterLog(float value) noexcept {
    const std::uint32_t original=bits(value);
    if(!(value>0.f)||!std::isfinite(value))return std::log(value);
    float exponent=float(int(original>>23)-127);
    std::uint32_t mantissa=original&0x007fffffu,indexBits=original;
    if(exponent==-127.f) {
        const float normalized=f32(mantissa|0x3f800000u)-1.f;
        indexBits=bits(normalized);mantissa=indexBits&0x007fffffu;
        exponent=float(int(indexBits>>23)-253);
    }
    const std::uint32_t rounded=(indexBits&0x007f0000u)+((indexBits&0x00008000u)<<1);
    const float difference=value-1.f;
    if(std::fabs(difference)<.0625f) {
        const float ratio=difference/(difference+2.f);
        const float correction=difference*ratio;
        const float twice=ratio+ratio,square=twice*twice,cube=twice*square;
        const float polynomial=square*f32(0x3c4ccccdu)+f32(0x3daaaaabu);
        const float term=polynomial*cube-correction;
        return difference+term;
    }
    const unsigned index=rounded>>16;
    const float residual=(f32(rounded|0x3f000000u)-f32(mantissa|0x3f000000u))*logReciprocal[index];
    const float polynomial=residual*f32(0x3eaaaaabu)+.5f;
    const float square=residual*residual;
    const float correction=residual+polynomial*square;
    float low=f32(0x3805fdf4u)*exponent;
    low=low-correction;low=low+logLow[index];
    float high=f32(0x3f317000u)*exponent;
    high=high+logHigh[index];
    return high+low;
}
float crtParameterExp(float value) noexcept {
    if(!std::isfinite(value)||value< -100.f||value>80.f)return std::exp(value);
    const double scaled=double(value)*0x1.71547652b82fep+6;
    const int n=nearestEven(scaled),tableIndex=static_cast<unsigned>(n)&63u;
    const double residual=double(value)-double(n)*0x1.62e42fefa39efp-7;
    const double square=residual*residual;
    const double polynomial=residual*(1.0/6.0)+.5;
    const double correction=square*polynomial+residual;
    const double combined=correction*expTable[tableIndex]+expTable[tableIndex];
    const int exponent=(n-tableIndex)/64;
    const double scale=f64(static_cast<std::uint64_t>(exponent+1023)<<52);
    return float(combined*scale);
}
float remapNormalizedParameter(float normalized,float minimum,float maximum,float skew) noexcept {
    float proportion=std::fmax(0.f,std::fmin(1.f,normalized));
    if(proportion>0.f&&skew!=1.f) {
        const float logarithm=crtParameterLog(proportion);
        const float denominator=std::fmax(skew,.001f);
        proportion=crtParameterExp(logarithm/denominator);
    }
    return (maximum-minimum)*proportion+minimum;
}
float ampOutputDecibelsFromNormalized(float normalized) noexcept {
    float proportion=std::fmax(0.f,std::fmin(1.f,normalized));
    if(proportion>0.f){
        const double exponent=cab::math::irLog(double(proportion))/double(f32(0x407350b1u));
        proportion=float(cab::math::irExp(exponent));
    }
    const float native=72.f*proportion-60.f;
    const float snapped=std::round((native-(-60.f))/.1f)*.1f+(-60.f);
    return std::fmax(-60.f,std::fmin(12.f,snapped));
}
}
