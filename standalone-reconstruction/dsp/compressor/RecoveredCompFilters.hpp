#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace reloaded::dsp::compressor {

struct Biquad32State {
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float z1 = 0.0f, z2 = 0.0f;
};

// 0x142188300 is an eight-sample expansion of this DF2T recurrence. Static
// pseudocode reassociates additions; the scalar port follows machine order.
void processCompBiquadBlock32(float* samples, Biquad32State&) noexcept;

struct Tone32State {
    std::array<std::uint8_t, 16> opaquePrefix {};
    std::array<float, 7> circuitTerms {};
    float a1 = 0.0f, b0 = 1.0f, b1 = 0.0f;
    std::uint8_t mode = 0;
    std::array<std::uint8_t, 3> padding {};
    float control = 0.0f;
    std::uint32_t dirty = 0;
    std::array<std::uint8_t, 12> opaqueMiddle {};
    float previousInput = 0.0f, previousOutput = 0.0f;
};
static_assert(sizeof(Tone32State) == 0x58);
static_assert(offsetof(Tone32State, circuitTerms) == 0x10);
static_assert(offsetof(Tone32State, control) == 0x3c);
static_assert(offsetof(Tone32State, previousInput) == 0x50);

// Full chained range 0x14218b150..0x14218b5c3, not only its 26-byte first
// unwind fragment. Recomputes observed coefficients when dirty, clears the
// flag, processes 32 samples. Input and output may be identical or disjoint.
// Coefficient initialization/public parameter callbacks are separate work.
void processCompToneBlock32(const float* input, float* output, Tone32State&) noexcept;

} // namespace reloaded::dsp::compressor
