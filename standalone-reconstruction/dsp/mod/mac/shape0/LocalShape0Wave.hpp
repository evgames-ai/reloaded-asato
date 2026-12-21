#pragma once

#include "LocalShape0Math.hpp"

#include <cstdint>

namespace reloaded::dsp::mod::local_wave {

// Separate OWN model types, not native/frozen DSP packets. All initial values
// are chosen explicitly by the caller; none represents an admitted cold state.
struct PhaseHistory {
    float phase;
    float previous;
    std::int32_t wrap;
};
struct Parameters {
    float phaseOffset;
    float warp;
    float split;
    std::uint8_t invert;
};
using Sine32 = local_shape0::Sine32;

// Qualified supplied-input domain: source/offset in [-2,2], previous in [0,1],
// warp in (-1,1), split in (0,1), finite binary32, RN-even, FZ off, no traps.
// No validation, clamping, FP environment change or public profile activation.
// Only output values and these explicit history fields are modeled, not FPSR,
// native memory aliases, ABI, provider purity or out-of-domain behavior.
float normalizePhase(float source, float offset, PhaseHistory&) noexcept;
float warpPhase(float normalized, float amount) noexcept;
float splitPhase(float warped, float split) noexcept;

// A valid normal-return callback is required. The explicit invert parameter is
// read after callback completion. This order does not prove a native field join.
float sampleWithSine(float source, const Parameters&, PhaseHistory&, Sine32) noexcept;
float sampleSystem(float source, const Parameters&, PhaseHistory&) noexcept;

} // namespace reloaded::dsp::mod::local_wave
