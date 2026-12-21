#pragma once
#include "../mac_room_v1/Primitives.hpp"
#include <array>
#include <cstdint>

namespace reloaded::dsp::experimental::mac_room_prepare_v1 {
// OWN semantic fields, not the Source60B ABI. The four history words are kept
// separate:169e220 itself preserves them; its callers perform explicit clears.
struct FilterSection {
    float sampleRate,frequency,quality,amplitude,postScale;
    std::uint32_t mode;
    std::array<float,5> coefficients;
    std::array<float,4> history;
};
struct FilterDispatch {std::array<std::uint8_t,10> bytes;};
// Exact ten bytes at selected-CF4f23bc2, qualified static read only. In
// particular mode8 enters560 and mode9 enters54c; arm order is not the enum.
inline constexpr FilterDispatch selectedDispatch{{0x00,0x0d,0x21,0x31,0x49,
                                                   0x65,0x79,0x9f,0xba,0xb5}};
struct FilterMath {
    void* context=nullptr;
    bool (*tangent)(void*,float,float&) noexcept=nullptr;
    // Consumed postcallS0/S1 at1ed3b54: the qualified static import is
    // ___sincosf_stret, local SDK struct{sinval,cosval} under normal A64 ABI.
    bool (*paired)(void*,float,float&,float&) noexcept=nullptr;
};
enum class FilterResult {updated,parametersOnly,unsupported};

// Selected-CF169e220 operation graph. For unsigned mode>9, update only the
// five parameter fields and preserve all coefficients/history, as observed.
// Valid modes use the independently recovered byte dispatch, never arm order.
// Accessible stable disjoint state/dispatch/math storage, finite admitted
// operands/results, RN environment and conforming normal providers required.
// Any mutable provider context must be disjoint from state/dispatch/math;
// its unknown extent cannot be checked through void*. Providers may change
// only that context and output scalars. No Source
// function/object address, allocation, implicit reset or public-mode claim.
// On unsupported arithmetic/provider/dispatch, prefix fields may have changed;
// coefficients/history stay intact. This is an explicit OWN failure boundary.
FilterResult calculateSection(FilterSection&,std::uint32_t mode,float frequency,
                              float quality,float amplitude,float postScale,
                              const FilterDispatch&,const FilterMath&) noexcept;

// OWN system-math composition, not a live Source binding/purity observation.
// __sincosf uses the SDK inline wrapper of __sincosf_stret, preserving the
// paired operation and sin/cos order instead of separate sinf and cosf calls.
bool systemTangent(void*,float angle,float& value) noexcept;
bool systemPaired(void*,float angle,float& sine,float& cosine) noexcept;
inline FilterMath systemFilterMath() noexcept {return {nullptr,systemTangent,systemPaired};}
} // namespace reloaded::dsp::experimental::mac_room_prepare_v1
