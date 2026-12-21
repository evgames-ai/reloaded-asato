#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace reloaded::dsp::timefx::late {

// Source ABI shared by the two late-reverb networks. The descriptor owns no
// storage. Bind a positive-sized, disjoint writable ring before processing.
struct LateRing {
    std::uint32_t writeIndex, size;
    float* samples;
};
static_assert(sizeof(LateRing)==16);

struct LateFilter {
    float sampleRate, frequency, q, gain;
    std::uint32_t type;
    float scale;
    std::array<float,5> coefficients;
    std::array<float,4> history;
};
static_assert(sizeof(LateFilter)==60);
static_assert(offsetof(LateFilter,coefficients)==24);

// Actual leaves 0x14218d8b0 / 0x14218d2c0 / 0x14218cd00. A read does not
// advance the write index. Modulated reads interpolate from (write-delay+1)
// toward its preceding sample, with a sequentially accumulated block ramp.
// The source's signed modulo requires all computed modulated indices >= 0.
void readLateRingBlock32(float* output,const LateRing&,std::uint32_t delay) noexcept;
void writeLateRingBlock32(LateRing&,const float* input) noexcept;
void readModulatedLateRingBlock32(float* output,const LateRing&,
    std::int32_t delay,float previousModulation,float nextModulation) noexcept;
void processLateFilterBlock32(float* audio,LateFilter&) noexcept;

} // namespace reloaded::dsp::timefx::late
