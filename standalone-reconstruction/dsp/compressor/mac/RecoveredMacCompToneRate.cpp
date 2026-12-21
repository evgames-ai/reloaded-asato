#include "RecoveredMacCompToneRate.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error "Mac Comp Tone rate terms require Apple ARM64; no numerical fallback"
#endif

namespace reloaded::dsp::compressor::mac {
namespace {
static_assert(sizeof(float)==4&&sizeof(double)==8);
static_assert(std::numeric_limits<float>::is_iec559&&std::numeric_limits<double>::is_iec559);
bool fpEnvironment() noexcept {
    std::uint64_t value;asm volatile("mrs %0, fpcr":"=r"(value)::"memory");
    return value==0||value==(std::uint64_t{1}<<24);
}
bool positiveNormal(float value) noexcept {
    std::uint32_t word;std::memcpy(&word,&value,sizeof(word));
    const auto exponent=word&0x7f800000u;
    return !(word&0x80000000u)&&exponent!=0&&exponent!=0x7f800000u;
}
float mul32(float a,float b) noexcept {
    float r;asm volatile("fmul %s0, %s1, %s2":"=w"(r):"w"(a),"w"(b));return r;
}
float div32(float a,float b) noexcept {
    float r;asm volatile("fdiv %s0, %s1, %s2":"=w"(r):"w"(a),"w"(b));return r;
}
float madd32(float a,float b,float c) noexcept {
    float r;asm volatile("fmadd %s0, %s1, %s2, %s3":"=w"(r):"w"(a),"w"(b),"w"(c));return r;
}
float neg32(float a) noexcept {
    float r;asm volatile("fneg %s0, %s1":"=w"(r):"w"(a));return r;
}
double widen32(float a) noexcept {
    double r;asm volatile("fcvt %d0, %s1":"=w"(r):"w"(a));return r;
}
double madd64(double a,double b,double c) noexcept {
    double r;asm volatile("fmadd %d0, %d1, %d2, %d3":"=w"(r):"w"(a),"w"(b),"w"(c));return r;
}
double mul64(double a,double b) noexcept {
    double r;asm volatile("fmul %d0, %d1, %d2":"=w"(r):"w"(a),"w"(b));return r;
}
float narrow32(double a) noexcept {
    float r;asm volatile("fcvt %s0, %d1":"=w"(r):"w"(a));return r;
}
}

bool computeToneRateTerms(float Fs,ToneRatePhysicalValues p,ToneRateTerms& output) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    if(!fpEnvironment()||!positiveNormal(Fs)||!positiveNormal(p.p0)||!positiveNormal(p.p1)
       ||!positiveNormal(p.p2)||!positiveNormal(p.p3))return false;
    const double fs64=widen32(Fs);                         //16cd9fc, cache write excluded.
    const float first=mul32(p.p3,Fs);                     //16cda0c.
    if(!std::isfinite(first))return false;
    const float t3=mul32(first,p.p0);                     //16cda10.
    if(!std::isfinite(t3))return false;
    const float q=div32(p.p0,p.p2);                       //16cda24, not reciprocal*p0.
    if(!std::isfinite(q))return false;
    const float u=madd32(q,p.p3,p.p3);                    //16cda28.
    if(!std::isfinite(u))return false;
    const double wideU=widen32(u);
    const float r=div32(1.f,p.p2);                        //16cda34.
    if(!std::isfinite(r))return false;
    const double wideR=widen32(r);
    const double sum=madd64(wideU,fs64,wideR);             //16cda3c, explicit FMADD64.
    if(!std::isfinite(sum))return false;
    const double scaled=mul64(sum,widen32(p.p1));          //16cda40, separately rounded MUL64.
    if(!std::isfinite(scaled))return false;
    const float t4=narrow32(scaled);                      //16cda44.
    if(!std::isfinite(t4))return false;
    const float second=mul32(Fs,neg32(p.p3));              //16cda50, literal negation.
    if(!std::isfinite(second))return false;
    const float t6=mul32(second,p.p1);                    //16cda54.
    if(!std::isfinite(t6))return false;
    const float t5=madd32(q,t6,t6);                       //16cda58.
    if(!std::isfinite(t5))return false;
    output={t3,t4,t5,t6};                                 //OWN transactional publication only.
    return true;
}
} // namespace reloaded::dsp::compressor::mac
