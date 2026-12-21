#pragma once
#include <array>

namespace reloaded::dsp::drives {

// Reconstructed arithmetic contract of Windows VA 0x140584440. The original
// descriptor/pointer ABI is intentionally separate from these portable arrays.
struct RecurrentWeights {
    std::array<float, 24> input;
    std::array<float, 8 * 24> recurrentFirst;
    std::array<float, 2 * 8 * 24> inputHigher;
    std::array<float, 2 * 8 * 24> recurrentHigher;
    std::array<float, 8> output;
    std::array<float, 3 * 48> biases;
    float outputBias = 0.0f;
};

struct RecurrentState {
    std::array<float, 3 * 48> targetScale {};
    std::array<float, 3 * 48> targetBias {};
    std::array<float, 3 * 48> scale {};
    std::array<float, 3 * 48> bias {};
    std::array<float, 3 * 8> hidden {};
};

// Exactly 32 samples; caller owns target scheduling and parameter conditioning.
// No allocation or generic substitute distortion. Compile with no fast-math/FMA.
void processRecurrentBlock32(float* samples, const RecurrentWeights& weights,
                             RecurrentState& state) noexcept;
float recurrentRationalTanh(float value) noexcept;

} // namespace reloaded::dsp::drives
