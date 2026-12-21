#include "RecoveredGain.hpp"

#include <cmath>
#include <limits>

namespace reloaded::dsp {

static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559,
              "Recovered kernels require IEEE-754 binary32 floats");

bool setGainTarget(GainState& state, const GainTiming& timing, float target) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    constexpr float epsilon = 0x1.4f8b58p-17f;
    if (!(std::fabs(state.target - target) > epsilon))
        return false;

    const float millisecondSamples = timing.smoothingMilliseconds * timing.sampleRate;
    const float unroundedSamples = millisecondSamples * 0.001f;
    const float wholeSamples = std::floor(unroundedSamples);
    state.target = target;
    const float remainder = std::fmod(wholeSamples, 32.0f);
    float alignedSamples = wholeSamples - remainder;
    if (remainder >= 16.0f)
        alignedSamples = alignedSamples + 32.0f;
    state.remainingSamples = std::round(alignedSamples);
    return true;
}

void resetGainToTarget(GainState& state) noexcept {
    state.current = state.target;
    state.remainingSamples = 0.0f;
}

void renderGainBlock32(float* gains, GainState& state) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    // EXE constants at 0x145cdf7a8, 0x145ce0338, 0x145cdf870.
    constexpr float epsilon = 0x1.4f8b58p-17f; // raw bits 0x3727c5ac
    const float delta = state.target - state.current;

    // The first x86 JBE rejects unordered delta. The second JB accepts an
    // unordered remaining value: !(remaining <= 0), rather than remaining > 0.
    if (std::fabs(delta) > epsilon && !(state.remainingSamples <= 0.0f)) {
        const float scaledDelta = delta * 32.0f;
        const float blockDelta = scaledDelta / state.remainingSamples;
        const float end = state.current + blockDelta;
        const float roundedDelta = end - state.current;
        const float step = roundedDelta * 0.03125f;
        float gain = state.current;
        for (std::size_t i = 0; i < recoveredBlockSize; ++i) {
            gains[i] = gain;
            gain = gain + step;
        }
        // Source helper 0x1416429a8 is fmaxf, verified from its instruction body.
        state.remainingSamples = std::fmax(state.remainingSamples - 32.0f, 0.0f);
        // The source stores the analytically computed block endpoint. It does
        // not store the final repeatedly accumulated gain.
        state.current = end;
    } else {
        state.remainingSamples = 0.0f;
        state.current = state.target;
        for (std::size_t i = 0; i < recoveredBlockSize; ++i)
            gains[i] = state.target;
    }
}

void processGainBlock32(float* samples, GainState& state) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    float gains[recoveredBlockSize];
    renderGainBlock32(gains, state);
    for (std::size_t i = 0; i < recoveredBlockSize; ++i)
        samples[i] = gains[i] * samples[i];
}

} // namespace reloaded::dsp
