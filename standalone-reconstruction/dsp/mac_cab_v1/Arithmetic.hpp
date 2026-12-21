#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif

namespace reloaded::dsp::experimental::mac_cab_v1 {
inline std::uint32_t bits(float value) noexcept {
    std::uint32_t result; std::memcpy(&result,&value,4); return result;
}
inline float fromBits(std::uint32_t value) noexcept {
    float result; std::memcpy(&result,&value,4); return result;
}
inline bool finite(float value) noexcept {
    return (bits(value)&0x7f800000u)!=0x7f800000u;
}
// Explicit binary32 instruction boundaries. FMA is requested separately.
inline float add(float a,float b) noexcept {volatile float r=a+b; return r;}
inline float sub(float a,float b) noexcept {volatile float r=a-b; return r;}
inline float mul(float a,float b) noexcept {volatile float r=a*b; return r;}
inline float div(float a,float b) noexcept {volatile float r=a/b; return r;}
// FMAXNM(x,+0), restricted to the finite admitted domain, including -0.
inline float maxZero(float value) noexcept {return value>0.f?value:0.f;}
inline bool normalized(float value) noexcept {
    return finite(value)&&value>=0.f&&value<=1.f;
}
inline constexpr unsigned blockSize=32,impulseLength=1024;
inline constexpr float gainEpsilon=0x1.4f8b58p-17f; // 3727c5ac

struct AddressSpan {std::uintptr_t begin,end;};
inline bool addressSpan(const void* pointer,std::size_t bytes,AddressSpan& out) noexcept {
    const auto address=reinterpret_cast<std::uintptr_t>(pointer);
    if(!address||address>UINTPTR_MAX-bytes)return false;
    out={address,address+bytes}; return true;
}
inline bool overlap(AddressSpan a,AddressSpan b) noexcept {
    return a.begin<b.end&&b.begin<a.end;
}
} // namespace reloaded::dsp::experimental::mac_cab_v1
