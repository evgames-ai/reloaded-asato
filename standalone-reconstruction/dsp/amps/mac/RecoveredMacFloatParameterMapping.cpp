#include "RecoveredMacFloatParameterMapping.hpp"
#include <cmath>
#include <cstring>

#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif

namespace reloaded::dsp::amps::mac {
namespace {
std::uint32_t word(float value) noexcept {
    std::uint32_t result;std::memcpy(&result,&value,4);return result;
}
bool finite(float value) noexcept {return (word(value)&0x7f800000u)!=0x7f800000u;}
bool unit(float value) noexcept {
    const auto w=word(value),m=w&0x7fffffffu;
    return m<=0x3f800000u&&(!(w&0x80000000u)||m==0);
}
bool valid(MacFloatParameterDescriptor d) noexcept {
    if(!finite(d.minimum)||!finite(d.maximum)||!finite(d.interval)||!finite(d.skew))return false;
    const auto skew=word(d.skew);
    if((skew&0x80000000u)||(skew&0x7fffffffu)==0||!(d.minimum<d.maximum))return false;
    const float width=d.maximum-d.minimum;
    return finite(width)&&width>0.f;
}
double normalLog(double x) noexcept {
    double(*volatile fn)(double)=&::log;return fn(x);
}
double normalExp(double x) noexcept {
    double(*volatile fn)(double)=&::exp;return fn(x);
}
float normalPowf(float x,float y) noexcept {
    float(*volatile fn)(float,float)=&::powf;return fn(x,y);
}
float inverse(MacFloatParameterDescriptor d,float normalized) noexcept {
    const float capped=::fminf(normalized,1.f);
    float proportion=::fmaxf(capped,0.f);
    if(d.skew!=1.f&&capped>0.f) {
        const double logarithm=normalLog(static_cast<double>(proportion));
        const double quotient=logarithm/static_cast<double>(d.skew);
        proportion=static_cast<float>(normalExp(quotient));
    }
    const float width=d.maximum-d.minimum;
    float scaled=width*proportion;
    if(d.interval>0.f) {
        const float quotient=scaled/d.interval;
        const float rounded=::roundf(quotient);
        scaled=rounded*d.interval;
    }
    const float shifted=scaled+d.minimum;
    const float cappedPhysical=::fminf(shifted,d.maximum);
    return ::fmaxf(d.minimum,cappedPhysical);
}
float forward(MacFloatParameterDescriptor d,float physical) noexcept {
    float snapped=physical;
    if(d.interval>0.f) {
        const float delta=physical-d.minimum;
        const float quotient=delta/d.interval;
        const float rounded=::roundf(quotient);
        snapped=::fmaf(rounded,d.interval,d.minimum);
    }
    const float capped=::fminf(snapped,d.maximum);
    const float clamped=::fmaxf(d.minimum,capped);
    const float numerator=clamped-d.minimum;
    const float width=d.maximum-d.minimum;
    const float normalized=numerator/width;
    const float powered=normalPowf(normalized,d.skew);
    return d.skew==1.f?normalized:powered;
}
bool fromNormalized(MacFloatParameterDescriptor d,float n,float& output) noexcept {
    if(!valid(d)||!unit(n))return false;
    const float mapped=inverse(d,n);
    if(!finite(mapped))return false;
    output=mapped;return true;
}
} // namespace

bool macFloatProportionToPhysical(MacFloatParameterDescriptor d,float p,float& physical) noexcept {
    return fromNormalized(d,p,physical);
}
bool macFloatFromNativeNormalized(MacFloatParameterDescriptor d,float n,float& physical) noexcept {
    return fromNormalized(d,n,physical);
}
bool macFloatToNativeNormalized(MacFloatParameterDescriptor d,float physical,float& normalized) noexcept {
    if(!valid(d)||!finite(physical))return false;
    const float mapped=forward(d,physical);
    if(!finite(mapped))return false;
    normalized=mapped;return true;
}
MacFloatParameterUpdate setMacFloatParameterNormalized(MacFloatParameterDescriptor d,float n,float& current) noexcept {
    if(!valid(d)||!unit(n)||!finite(current))return MacFloatParameterUpdate::rejected;
    const float normalizedCurrent=forward(d,current);
    if(!finite(normalizedCurrent))return MacFloatParameterUpdate::rejected;
    if(normalizedCurrent==n)return MacFloatParameterUpdate::unchanged;
    const float physical=inverse(d,n);
    if(!finite(physical))return MacFloatParameterUpdate::rejected;
    current=physical;return MacFloatParameterUpdate::assigned;
}
} // namespace reloaded::dsp::amps::mac
