#include "RecoveredCompFilters.hpp"

namespace reloaded::dsp::compressor {

void processCompBiquadBlock32(float* samples, Biquad32State& s) noexcept {
    for (unsigned i = 0; i < 32; ++i) {
        const float x = samples[i];
        const float y = x * s.b0 + s.z1;
        s.z1 = (x * s.b1 - y * s.a1) + s.z2;
        s.z2 = x * s.b2 - y * s.a2;
        samples[i] = y;
    }
}

void processCompToneBlock32(const float* input, float* output, Tone32State& s) noexcept {
    if (s.dirty != 0) {
        const float value = s.control, other = 1.0f - value;
        const auto& t = s.circuitTerms;
        if (s.mode == 0) {
            s.b0 = value / ((other * t[2] + t[1]) * value + t[0]);
            s.a1 = 0.0f;
            s.b1 = 0.0f;
        } else {
            const float reciprocal = 1.0f / ((other * t[4] + t[1]) * value + (other * t[3] + t[0]));
            const float scale = reciprocal * other;
            s.b1 = (value * scale) * t[6];
            s.b0 = value * reciprocal - s.b1;
            s.a1 = (value * t[5] - t[3]) * scale;
        }
    }
    s.dirty = 0;
    for (unsigned i = 0; i < 32; ++i) {
        const float x = input[i];
        const float value = (x * s.b0 + s.previousInput * s.b1) - s.previousOutput * s.a1;
        s.previousInput = x;
        s.previousOutput = value;
        output[i] = value;
    }
}

} // namespace reloaded::dsp::compressor
