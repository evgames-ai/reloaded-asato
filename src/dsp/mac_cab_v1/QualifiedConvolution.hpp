#pragma once
#include <arm_neon.h>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <type_traits>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error "This isolated numerical profile is qualified only for Apple ARM64"
#endif
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif

// Semantic OWN storage for the selected local FIR operation graph only.
// No Source object ABI, constructor, raw IR bank/orientation, parameter mapper,
// outer buffer wrapper or complete cabinet lifecycle is asserted here.
namespace reloaded::dsp::experimental::maccab {
inline constexpr unsigned blockSize=32,coefficientCount=1024,historyCount=2048;
struct State {
    std::array<float,coefficientCount> coefficients;
    std::array<float,historyCount> history;
    std::uint32_t cursor;
};
static_assert(sizeof(float)==4 && std::is_trivially_copyable_v<State>);
inline std::uint32_t word(float x) noexcept {std::uint32_t w;std::memcpy(&w,&x,4);return w;}
inline float fromWord(std::uint32_t w) noexcept {float x;std::memcpy(&x,&w,4);return x;}
namespace detail {
inline bool finite(float x) noexcept {return (word(x)&0x7f800000u)!=0x7f800000u;}
inline float add(float a,float b) noexcept {volatile float x=a+b;return x;}
struct Span {std::uintptr_t begin,end;};
inline bool span(const void* pointer,std::size_t bytes,Span& result) noexcept {
    const auto address=reinterpret_cast<std::uintptr_t>(pointer);
    if(!address||address>UINTPTR_MAX-bytes)return false;
    result={address,address+bytes};return true;
}
inline bool buffer(const float* p,Span& result) noexcept {
    return !(reinterpret_cast<std::uintptr_t>(p)&(alignof(float)-1u))
        &&span(p,blockSize*sizeof(float),result);
}
inline bool overlaps(Span a,Span b) noexcept {return a.begin<b.end&&b.begin<a.end;}
template<class Range>inline bool finiteRange(const Range& range) noexcept {
    for(float x:range)if(!finite(x))return false;
    return true;
}

// The vector accumulator starts with a rounded FMUL for EACH dot, then uses
// four-lane FMLA. The pairwise reduction and addition to prior output precede
// scalar remainder FMAs. A zero-length dot still adds the positive-zero sum.
inline float dotAdd(const float* coefficients,const float* samples,unsigned count,float prior) noexcept {
    const unsigned vectors=count&~3u;
    float32x4_t accumulator=vdupq_n_f32(0.f);
    if(vectors) {
        accumulator=vmulq_f32(vld1q_f32(coefficients),vld1q_f32(samples));
        for(unsigned i=4;i<vectors;i+=4)
            accumulator=vfmaq_f32(accumulator,vld1q_f32(samples+i),vld1q_f32(coefficients+i));
    }
    const auto pairs=vpaddq_f32(accumulator,accumulator);
    const float reduced=vpadds_f32(vget_low_f32(pairs));
    float result=add(prior,reduced);
    for(unsigned i=vectors;i<count;++i)result=std::fma(samples[i],coefficients[i],result);
    return result;
}
}

// Explicit OWN safety extension: initialized accessible storage, finite data,
// cursor in0..2016 in steps32, disjoint input/output/State and aligned floats.
// Pointer checks do not establish VM validity. No concurrent access is allowed.
// False preserves State and output bytes. Success writes exactly output32,
// cursor and the32 history words stated below. Inherits FPCR; RN is required
// for this profile. FP flags/errno and other rounding modes are not qualified.
inline bool processBlock32(const float* input,float* output,State& state) noexcept {
    detail::Span in,out,storage;
    if(!detail::buffer(input,in)||!detail::buffer(output,out)
       ||!detail::span(&state,sizeof(state),storage)||detail::overlaps(in,out)
       ||detail::overlaps(in,storage)||detail::overlaps(out,storage)
       ||state.cursor>=historyCount||(state.cursor&(blockSize-1u)))return false;
    if(!detail::finiteRange(state.coefficients)||!detail::finiteRange(state.history))return false;
    for(unsigned i=0;i<blockSize;++i)if(!detail::finite(input[i]))return false;
    std::array<float,blockSize> staged{};
    const auto cursor=state.cursor;
    // Old history at the head of the current circular window: triangular tail.
    for(unsigned i=0;i<blockSize;++i)
        staged[i]=detail::dotAdd(state.coefficients.data(),state.history.data()+cursor+i+1,
                                 blockSize-1u-i,staged[i]);
    //31 distinct32-tap dots per output. Each restarts its vector accumulator.
    auto historyCursor=cursor;
    for(unsigned block=0;block<31;++block) {
        historyCursor=(historyCursor+blockSize)&(historyCount-1u);
        for(unsigned i=0;i<blockSize;++i)
            staged[i]=detail::dotAdd(state.coefficients.data()+31u+32u*block-i,
                                     state.history.data()+historyCursor,blockSize,staged[i]);
    }
    // New input contributes the opposite triangular head, without reading the
    // destination: the selected operation initializes output to positive zero.
    for(unsigned i=0;i<blockSize;++i)
        staged[i]=detail::dotAdd(state.coefficients.data()+coefficientCount-1u-i,
                                 input,i+1u,staged[i]);
    if(!detail::finiteRange(staged))return false;
    const auto writeBegin=(cursor+coefficientCount)&(historyCount-1u);
    for(unsigned i=0;i<blockSize;++i)std::memcpy(&state.history[writeBegin+i],input+i,sizeof(float));
    state.cursor=(cursor+blockSize)&(historyCount-1u);
    std::memcpy(output,staged.data(),blockSize*sizeof(float));
    return true;
}
} // namespace reloaded::dsp::experimental::maccab
