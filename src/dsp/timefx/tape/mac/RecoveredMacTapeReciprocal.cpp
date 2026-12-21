#include "RecoveredMacTapeReciprocal.hpp"
#if !defined(__APPLE__) || !defined(__aarch64__)
#error "Restricted FRECPE4 leaf requires Apple ARM64; no fallback"
#endif
#include <arm_neon.h>
#include <cstdint>
#include <cstring>
#include <limits>

namespace reloaded::dsp::timefx::tape::mac {
namespace {
static_assert(sizeof(float)==4&&sizeof(Float4)==16);
static_assert(std::numeric_limits<float>::is_iec559);
bool environment() noexcept {
    std::uint64_t fpcr;
    asm volatile("mrs %0, fpcr":"=r"(fpcr)::"memory");
    return fpcr==0||fpcr==(std::uint64_t{1}<<24);
}
bool supportedWord(float value) noexcept {
    std::uint32_t bits;std::memcpy(&bits,&value,sizeof(bits));
    const auto exponent=(bits>>23)&255u;
    return !(bits&0x80000000u)&&exponent>=1u&&exponent<=252u;
}
}

bool reciprocalEstimate4(Float4 input,Float4& output) noexcept {
    if(!environment())return false;
    for(const auto value:input)if(!supportedWord(value))return false;
    const float32x4_t operand=vld1q_f32(input.data());
    float32x4_t estimate;
    // Literal ISA operation, not a reciprocal expression or software oracle.
    // Volatile ASM stays on the admitted branch; inspect compiled code later.
    asm volatile("frecpe %0.4s, %1.4s":"=w"(estimate):"w"(operand):"memory");
    Float4 staged;
    vst1q_f32(staged.data(),estimate);
    for(const auto value:staged)if(!supportedWord(value))return false;
    output=staged;
    return true;
}
}
