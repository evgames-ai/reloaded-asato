#include "RecoveredMacCompTone.hpp"
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <limits>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error "RecoveredMacCompTone requires Apple ARM64; no numerical fallback"
#endif

namespace reloaded::dsp::compressor::mac {
namespace {
bool environment() noexcept {
    std::uint64_t mode;
    asm volatile("mrs %0, fpcr":"=r"(mode)::"memory");
    return mode==0||mode==(std::uint64_t{1}<<24);
}
bool finite(std::initializer_list<float> values) noexcept {
    for(float x:values)if(!std::isfinite(x))return false;
    return true;
}
bool spans(const float* input,float* output,const Tone32State& state) noexcept {
    const auto a=reinterpret_cast<std::uintptr_t>(input);
    const auto b=reinterpret_cast<std::uintptr_t>(output);
    const auto s=reinterpret_cast<std::uintptr_t>(&state);
    constexpr auto maximum=std::numeric_limits<std::uintptr_t>::max();
    constexpr auto bytes=32*sizeof(float);
    if(!input||!output||a%alignof(float)||b%alignof(float)
       ||a>maximum-bytes||b>maximum-bytes||s>maximum-sizeof(state))return false;
    if(a<s+sizeof(state)&&s<a+bytes)return false;
    if(b<s+sizeof(state)&&s<b+bytes)return false;
    return a==b||!(a<b+bytes&&b<a+bytes);
}
bool coefficients(Tone32State& state) noexcept {
    const auto& t=state.circuitTerms;
    const float v=state.control,one=1.f;
    if(!finite({v,t[0],t[1]}))return false;
    float a1,b0,b1;
    if(state.mode==0) {
        if(!std::isfinite(t[2]))return false;
        float other,first,denominator;
        asm volatile(
            "fsub %s0, %s5, %s4\n\t"
            "fmadd %s1, %s8, %s0, %s7\n\t"
            "fmadd %s2, %s1, %s4, %s6\n\t"
            "fdiv %s3, %s4, %s2"
            :"=&w"(other),"=&w"(first),"=&w"(denominator),"=&w"(b0)
            :"w"(v),"w"(one),"w"(t[0]),"w"(t[1]),"w"(t[2]));
        if(denominator==0.f||!finite({other,first,denominator,b0}))return false;
        a1=0.f;b1=0.f;
        state.a1=a1;state.b0=b0;state.b1=b1;
    } else {
        if(!finite({t[3],t[4],t[5],t[6]}))return false;
        float other,a,b,denominator,reciprocal,scale,numerator,firstB1;
        // Every early-clobber output is separate from all still-live inputs.
        // FMSUB=c-a*b; FNMSUB=a*b-c. The B1 products retain their order.
        asm volatile(
            "fsub %s0, %s12, %s11\n\t"
            "fmadd %s1, %s15, %s0, %s13\n\t"
            "fmadd %s2, %s16, %s0, %s14\n\t"
            "fmadd %s3, %s2, %s11, %s1\n\t"
            "fdiv %s4, %s12, %s3\n\t"
            "fmul %s5, %s4, %s0\n\t"
            "fnmsub %s6, %s17, %s11, %s15\n\t"
            "fmul %s7, %s5, %s6\n\t"
            "fmul %s8, %s18, %s11\n\t"
            "fmul %s9, %s8, %s5\n\t"
            "fnmsub %s10, %s4, %s11, %s9"
            :"=&w"(other),"=&w"(a),"=&w"(b),"=&w"(denominator),
             "=&w"(reciprocal),"=&w"(scale),"=&w"(numerator),"=&w"(a1),
             "=&w"(firstB1),"=&w"(b1),"=&w"(b0)
            :"w"(v),"w"(one),"w"(t[0]),"w"(t[1]),"w"(t[3]),
             "w"(t[4]),"w"(t[5]),"w"(t[6]));
        if(denominator==0.f||!finite({other,a,b,denominator,reciprocal,scale,
                                    numerator,a1,firstB1,b1,b0}))return false;
        state.a1=a1;state.b1=b1;state.b0=b0;
    }
    return true;
}
} // namespace

bool processToneBlock32(const float* input,float* output,Tone32State& state) noexcept {
    if(!environment()||!spans(input,output,state))return false;
    if(!finite({state.previousInput,state.previousOutput}))return false;
    for(unsigned i=0;i<32;++i)if(!std::isfinite(input[i]))return false;
    if(state.dirty) {
        if(!coefficients(state))return false;
    } else if(!finite({state.a1,state.b0,state.b1}))return false;
    state.dirty=0;
    const float b0=state.b0,b1=state.b1,a1=state.a1;
    for(unsigned i=0;i<32;++i) {
        const float x=input[i];
        float product,partial,y;
        asm volatile(
            "fmul %s0, %s3, %s4\n\t"
            "fmadd %s1, %s5, %s6, %s0\n\t"
            "fmsub %s2, %s7, %s8, %s1"
            :"=&w"(product),"=&w"(partial),"=&w"(y)
            :"w"(b0),"w"(x),"w"(state.previousInput),"w"(b1),
             "w"(state.previousOutput),"w"(a1));
        if(!finite({product,partial,y}))return false;
        state.previousInput=x;state.previousOutput=y;output[i]=y;
    }
    return true;
}
} // namespace reloaded::dsp::compressor::mac
