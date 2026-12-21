#include "RecoveredMacTapeConditioner.hpp"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <limits>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error "Isolated OWN Tape conditioner requires Apple ARM64; no fallback"
#endif

namespace reloaded::dsp::timefx::tape::mac {
namespace {
static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559);
std::uint32_t word(float value) noexcept {
    std::uint32_t result;std::memcpy(&result,&value,4);return result;
}
float literal(std::uint32_t bits) noexcept {
    float result;std::memcpy(&result,&bits,4);return result;
}
bool finite(float value) noexcept {return (word(value)&0x7f800000u)!=0x7f800000u;}
std::uint64_t fpcr() noexcept {
    std::uint64_t result;
    asm volatile("mrs %0, fpcr":"=r"(result)::"memory");
    return result;
}
float mul(float a,float b) noexcept {
    float result;
    asm volatile("fmul %s0, %s1, %s2":"=w"(result):"w"(a),"w"(b));
    return result;
}
float add(float a,float b) noexcept {
    float result;
    asm volatile("fadd %s0, %s1, %s2":"=w"(result):"w"(a),"w"(b));
    return result;
}
float sub(float a,float b) noexcept {
    float result;
    asm volatile("fsub %s0, %s1, %s2":"=w"(result):"w"(a),"w"(b));
    return result;
}
float fma(float a,float b,float c) noexcept {
    float result;
    asm volatile("fmadd %s0, %s1, %s2, %s3":"=w"(result):"w"(a),"w"(b),"w"(c));
    return result;
}
bool disjoint(const ConditionerEndpoints& coefficients,const ConditionerValues& output) noexcept {
    const auto a=reinterpret_cast<std::uintptr_t>(&coefficients);
    const auto b=reinterpret_cast<std::uintptr_t>(&output);
    const auto maximum=std::numeric_limits<std::uintptr_t>::max();
    if(sizeof(coefficients)>maximum-a||sizeof(output)>maximum-b)return false;
    return !(a<b+sizeof(output)&&b<a+sizeof(coefficients));
}
bool finite(const ConditionerEndpointSet& values) noexcept {
    for(const auto* point:{&values.low,&values.mid,&values.high})
        for(float value:*point)if(!finite(value))return false;
    return true;
}
} // namespace

bool conditionDrive(float drive,const ConditionerEndpoints& coefficients,ConditionerValues& output) noexcept {
    const auto context=fpcr();
    if((context!=0&&context!=(std::uint64_t{1}<<24))||!disjoint(coefficients,output)
       ||!finite(drive)||!finite(coefficients.A0)||!finite(coefficients.B0)
       ||!finite(coefficients.A1)||!finite(coefficients.B1))return false;

    const float t=mul(drive,literal(0x3e4ccccdu)); //16f6808
    if(!finite(t))return false;
    const bool high=drive>=literal(0x40a00000u); //16f6860/64
    const float upperWeight=high?add(t,literal(0xbf800000u)):t; //16f68f0
    const float lowerWeight=sub(literal(high?0x40000000u:0x3f800000u),t); //16f6974
    if(!finite(upperWeight)||!finite(lowerWeight))return false;
    ConditionerValues staged{};
    const ConditionerEndpointSet* banks[]{&coefficients.A0,&coefficients.B0,&coefficients.A1,&coefficients.B1};
    std::array<float,4>* seeds[]{&staged.A0,&staged.B0,&staged.A1,&staged.B1};
    // Literal Source arithmetic order: lane0A0/B0/A1/B1,then lanes1/2/3.
    for(unsigned lane=0;lane<4;++lane)for(unsigned bank=0;bank<4;++bank){
        const auto& lower=high?banks[bank]->mid:banks[bank]->low;
        const auto& upper=high?banks[bank]->high:banks[bank]->mid;
        const float roundedUpper=mul(upper[lane],upperWeight);
        if(!finite(roundedUpper))return false;
        const float seed=fma(lower[lane],lowerWeight,roundedUpper);
        if(!finite(seed))return false;
        (*seeds[bank])[lane]=seed;
    }
    std::memcpy(&staged.previousDrive,&drive,4); //Raw LDR/STR semantics,not FZ operand.
    const float scaled=mul(drive,literal(0x3dcccccdu)); //16f6ad8
    if(!finite(scaled))return false;
    const float highDc=fma(drive,literal(0xba2939fdu),literal(0xbc41fa8cu)); //16f6af4
    if(!finite(highDc))return false;
    const float lowDc=fma(drive,literal(0xba022450u),literal(0xbc4e3152u)); //16f6b10
    if(!finite(lowDc))return false;
    const float selected=scaled>literal(0x3f000000u)?highDc:lowDc; //FCSELgt16f6b1c
    staged.dcTarget=selected;staged.dcCurrent=selected;
    output=staged;
    return true;
}
} // namespace reloaded::dsp::timefx::tape::mac
