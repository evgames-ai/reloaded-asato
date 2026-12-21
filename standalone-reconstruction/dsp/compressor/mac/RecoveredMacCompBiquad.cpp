#include "RecoveredMacCompBiquad.hpp"
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error "RecoveredMacCompBiquad requires macOS ARM64; no numerical fallback"
#endif

namespace reloaded::dsp::compressor::mac {
namespace {
bool fpEnvironment() noexcept {
    std::uint64_t value;
    asm volatile("mrs %0, fpcr":"=r"(value)::"memory");
    return value==0||value==(std::uint64_t{1}<<24);
}
bool audioDomain(const float* samples,const Biquad32State& s) noexcept {
    const auto audio=reinterpret_cast<std::uintptr_t>(samples);
    const auto state=reinterpret_cast<std::uintptr_t>(&s);
    constexpr auto maximum=std::numeric_limits<std::uintptr_t>::max();
    constexpr auto bytes=32*sizeof(float);
    if(!samples||audio%alignof(float)||audio>maximum-bytes||state>maximum-sizeof(s))return false;
    if(audio<state+sizeof(s)&&state<audio+bytes)return false;
    return true;
}
}
bool processBiquadBlock32(float* samples,Biquad32State& s) noexcept {
    if(!fpEnvironment()||!audioDomain(samples,s))return false;
    if(!std::isfinite(s.b0)||!std::isfinite(s.b1)||!std::isfinite(s.b2)
       ||!std::isfinite(s.a1)||!std::isfinite(s.a2)||!std::isfinite(s.z1)||!std::isfinite(s.z2))return false;
    for(unsigned i=0;i<32;++i)if(!std::isfinite(samples[i]))return false;
    const float b0=s.b0,b1=s.b1,b2=s.b2,a1=s.a1,a2=s.a2;
    float z1=s.z1,z2=s.z2;
    for(unsigned i=0;i<32;++i) {
        const float x=samples[i];
        float y,first,nextZ1,second,nextZ2;
        // One asm block fixes both operand association and the five-op order.
        // FMSUB=c-a*b; FNMSUB=a*b-c. Early-clobber outputs cannot overwrite
        // any still-live input in this multi-instruction OWN numerical leaf.
        asm volatile(
            "fmadd %s0, %s5, %s6, %s11\n\t" //16c7a5c: y=x*b0+z1
            "fmadd %s1, %s5, %s7, %s12\n\t" //16c7a60: first=x*b1+z2
            "fmsub %s2, %s0, %s9, %s1\n\t"  //16c7a64: nextZ1=first-y*a1
            "fmul %s3, %s0, %s10\n\t"        //16c7a68: second=RN(y*a2)
            "fnmsub %s4, %s5, %s8, %s3"      //16c7a6c: nextZ2=x*b2-second
            :"=&w"(y),"=&w"(first),"=&w"(nextZ1),"=&w"(second),"=&w"(nextZ2)
            :"w"(x),"w"(b0),"w"(b1),"w"(b2),"w"(a1),"w"(a2),"w"(z1),"w"(z2));
        if(!std::isfinite(y)||!std::isfinite(first)||!std::isfinite(nextZ1)
           ||!std::isfinite(second)||!std::isfinite(nextZ2))return false;
        samples[i]=y;z1=nextZ1;z2=nextZ2;
    }
    s.z1=z1;s.z2=z2;                             //16c7a84/16c7a88
    return true;
}
} // namespace reloaded::dsp::compressor::mac
