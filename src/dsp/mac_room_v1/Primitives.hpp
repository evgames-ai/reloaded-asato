#pragma once
#include "../mac_cab_v1/Arithmetic.hpp"
#include "../mac_cab_v1/PhysicalGain.hpp"
#include <array>
#include <cstdint>

namespace reloaded::dsp::experimental::mac_room_v1 {
using PhysicalGain=::reloaded::dsp::experimental::mac_cab_v1::PhysicalGain;
inline constexpr unsigned blockSize=32;
// Semantic OWN storage, never Source ABI or a native constructor/default seed.
// Callers explicitly initialize all fields from an admitted descriptor.
struct DiffuserState {
    float coefficient;
    std::int32_t writeIndex,readIndex;
    std::array<float,256> ring;
};
struct DampingState {
    float sampleRate,previousInput,previousOutput,previousIntermediate;
    float secondA1,secondB0,secondB1,firstA1,firstB0,firstB1;
};
struct BiquadPairState {
    std::array<std::array<float,5>,2> coefficients;
    std::array<std::array<float,2>,2> z;
    std::array<float,2> postScale;
    PhysicalGain outputGain;
};

// Selected-CF Main's explicit operations, documented in v87
// MAIN_PROCESS_REVIEW, not the separated PE arithmetic. RN is required;
// inherit FPCR, with flags/errno/traps outside qualification. Accessible,
// initialized, nonconcurrent storage is a caller premise. Float spans aligned.
// Diffuser supports disjoint or EXACT input/output alias, never partial alias;
// buffers must be disjoint from State. Indices0..255; negative indices reject.
// Damping is in place. Biquad stereo spans/state disjoint. Local false preserves
// output and state; this does not promise whole-network rollback.
bool processDiffuser32(const float*,float*,DiffuserState&) noexcept;
bool processDamping32(float*,DampingState&) noexcept;
bool processBiquadPair32(float*,float*,BiquadPairState&) noexcept;

// Pure two-piece byte copies, including all payload bits; no float arithmetic
// or scan of an entire large ring. capacity>=32, head0..capacity (inclusive).
// Exactly fitting the end leaves head==capacity, matching the observed
// sentinel. A later copy starts at0 and advances to32. Buffer, ring and head
// spans must be disjoint. Pointer checks do not establish VM accessibility.
// False preserves destination/ring/head. No allocation or callbacks.
bool readRing32(const float*,std::uint32_t capacity,std::int32_t& head,float*) noexcept;
bool writeRing32(float*,std::uint32_t capacity,std::int32_t& head,const float*) noexcept;
} // namespace reloaded::dsp::experimental::mac_room_v1
