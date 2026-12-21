#include "LocalShape0Wave.hpp"

#include <cmath>

namespace reloaded::dsp::mod::local_wave {

float normalizePhase(float source, float offset, PhaseHistory& history) noexcept {
    const float shifted = source - offset;
    const float phase = shifted - ::floorf(shifted);
    history.phase = phase;
    const float previous = history.previous;
    const float fallingDifference = previous - phase;
    if (phase < previous && fallingDifference > 0x1.666666p-1f) {
        history.wrap = 1;
    } else {
        const float risingDifference = phase - previous;
        if (phase > previous && risingDifference > 0x1.666666p-1f)
            history.wrap = -1;
    }
    history.previous = phase;
    return phase;
}

float warpPhase(float phase, float amount) noexcept {
    if (amount == 0.f) return phase;
    if (phase > .5f) {
        const float numerator = 1.f - phase;
        const float reflectedPhase = ::fmaf(phase, -2.f, 1.f);
        const float denominator = ::fmaf(amount, reflectedPhase, -1.f);
        const float quotient = numerator / denominator;
        return quotient + 1.f;
    }
    const float twice = phase + phase;
    const float negativeSum = -1.f - amount;
    const float denominator = ::fmaf(-twice, amount, -negativeSum);
    return phase / denominator;
}

float splitPhase(float phase, float split) noexcept {
    const float numerator = phase - split;
    const float denominator = ::fmaf(-split, 2.f, 2.f);
    const float upper = numerator / denominator + .5f;
    const float twiceSplit = split + split;
    const float lower = phase / twiceSplit;
    return phase >= split ? upper : lower;
}

float sampleWithSine(float source, const Parameters& parameters,
                     PhaseHistory& history, Sine32 sine) noexcept {
    const float phase = normalizePhase(source, parameters.phaseOffset, history);
    const float warped = warpPhase(phase, parameters.warp);
    const float normalized = splitPhase(warped, parameters.split);
    const float angle = local_shape0::affineAngle(normalized);
    const float value = sine(angle);
    return local_shape0::affineOutput(value, parameters.invert);
}

float sampleSystem(float source, const Parameters& parameters,
                   PhaseHistory& history) noexcept {
    return sampleWithSine(source, parameters, history, &::sinf);
}

} // namespace reloaded::dsp::mod::local_wave
