#pragma once
#include <array>

namespace reloaded::dsp::amps {

// Semantic projection of the real shared 0x1405a5360 kernel. Model assignment,
// trained weights, conditioning generation and surrounding audio stages are
// separate requirements; zero/default arrays do not represent a usable amp.
struct NetworkWeights {
    std::array<float, 48> input;
    std::array<float, 768> recurrentFirst;
    std::array<float, 1536> inputUpper;
    std::array<float, 1536> recurrentUpper;
    std::array<float, 16> output;
    std::array<float, 288> biases;
    float outputBias = 0.0f;
};

struct NetworkCondition {
    std::array<float, 288> targetScale, targetOffset;
    std::array<float, 288> currentScale, currentOffset;
};

struct NetworkState {
    std::array<float, 48> hidden;
    std::array<float, 128> scratch;
};

// Own rational activation recovered from the PE, not std::tanh. The finite
// input contract is used by the bit-comparison corpus; NaN payloads/FP flags
// are not qualified. No allocation or global state.
float networkTanh(float input) noexcept;

// Exactly 32 mono samples, safe in place. Runs three 16-state GRU-like layers
// and the original 16->1 projection. Model/condition arrays must be initialized.
void processNetworkBlock32(const float* input, float* output,
                           const NetworkWeights&, NetworkCondition&, NetworkState&) noexcept;

} // namespace reloaded::dsp::amps
