#pragma once
#include "../RecoveredDoubler.hpp"
#if defined(__APPLE__) && defined(__aarch64__)
#include "../../amps/mac/RecoveredMacMonoGain.hpp"
#include "../../amps/mac/RecoveredMacStereoGain.hpp"
#endif
#include <cmath>
#include <cstdint>

namespace reloaded::dsp::doubler::mac_post {

// PRIVATE V9, WRITTEN ONLY. Literal arithmetic from retained CF322 wrapper
// windows; no claim of a complete Mac Doubler or official6b6b code identity.
//
// Raw numeric contracts, matching the reused gain leaves: finite operands AND
// finite intermediates/results, live/disjoint state and audio, 32 writable
// floats per channel, stereo channels disjoint. No allocation/locks/callbacks.
// RN-even FPCR, traps disabled. FPCR is inherited and NEVER changed here.
// Source FZ mode belongs to the caller; fixed Fraction goldens have no
// subnormals. FPSR, errno, NaN/Inf and other rounding modes are not qualified.
// Compile -fno-fast-math -ffp-contract=off. No numeric clamp/guard is added to
// the audio path beyond the crossfade clamp present in the retained wrapper.

inline float blend(float gain, float current, float other) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    const float difference = current - other; // rounded FSUB1706770
    return std::fma(gain, difference, other);  // FMADD1706774
}

inline float crossfadeCoefficient(std::int32_t position, float reciprocal,
                                  bool beginning) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    const float b = beginning ? 1.f : 0.f;
    const float direction = std::fma(b, -2.f, 1.f);
    const float r = static_cast<float>(position) * reciprocal;
    const float upper = std::fmin(r, 1.f);
    const float bounded = r < 0.f ? 0.f : upper;
    return std::fma(bounded, direction, b);
}

struct EnvelopeValues {
    float target, upStep, downStep;
};

// fraction is the existing RNG's top24 bits converted to float and scaled by
// 2^-32. This helper neither generates random values nor changes RNG history.
inline EnvelopeValues envelopeValues(float lower, float upper, float fraction,
                                     float depth, float attackReciprocal,
                                     float releaseReciprocal) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    const float width = upper - lower;
    const float lowerMinusHalf = lower + (-.5f);
    const float r = std::fma(width, fraction, lowerMinusHalf);
    const float delta = r * depth;
    // Under the finite RN contract this is Source FNMUL, including -0.
    const float negativeDelta = -(r * depth);
    const float target = std::fma(r, depth, 1.f);
    const float up = delta * attackReciprocal;
    const float down = negativeDelta * releaseReciprocal;
    return {target, up, down};
}

// Exactly32 gains: gain0=current, gain31 after31 explicit FMAs. The returned
// endpoint is the separate current+step FADD, NOT the last/32nd gain.
inline float envelopeBlock32(float* audio, float current, float selectedStep) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    const float endpoint = selectedStep + current;
    float value = current;
    for (unsigned i = 0; i != 32; ++i) {
        audio[i] = audio[i] * value;
        if (i != 31) value = std::fma(selectedStep, .03125f, value);
    }
    return endpoint;
}

#if defined(__APPLE__) && defined(__aarch64__)
inline void monoGainBlock32(float* audio, DoublerSourceGain& gain) noexcept {
    GainState numeric{gain.current, gain.target, gain.remaining};
    ::reloaded::dsp::amps::mac::processMonoGainBlock32(audio, numeric);
    gain.current = numeric.current;
    gain.target = numeric.target;
    gain.remaining = numeric.remainingSamples;
}

inline void stereoGainBlock32(float* left, float* right, DoublerSourceGain& gain) noexcept {
    GainState numeric{gain.current, gain.target, gain.remaining};
    ::reloaded::dsp::amps::mac::processStereoGainBlock32(left, right, numeric);
    gain.current = numeric.current;
    gain.target = numeric.target;
    gain.remaining = numeric.remainingSamples;
}
#endif

} // namespace reloaded::dsp::doubler::mac_post
