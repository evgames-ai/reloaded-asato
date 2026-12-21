#pragma once
#include <array>

namespace reloaded::dsp::compressor {

// Actual 0x1405fc400 arithmetic: two recurrent layers with eight hidden
// values each and a linear 8->1 projection. This is not the complete pedal.
struct NetworkWeights {
    std::array<float, 24> inputFirst {};
    std::array<float, 192> recurrentFirst {};
    std::array<float, 192> inputSecond {};
    std::array<float, 192> recurrentSecond {};
    std::array<float, 8> output {};
    // Per layer: 24 input biases followed by 24 recurrent biases.
    std::array<float, 96> biases {};
    float outputBias = 0.0f;
};

struct NetworkCondition {
    std::array<float, 96> targetScale {}, targetOffset {};
    std::array<float, 96> currentScale {}, currentOffset {};
};

struct NetworkState {
    std::array<float, 16> hidden {};
    std::array<float, 64> scratch {};
};

// Exactly 32 mono frames, safe in place. All arrays must be initialized from
// a recovered model/condition or an explicitly synthetic test. No allocation.
void processNetworkBlock32(const float* input, float* output,
                           const NetworkWeights&, NetworkCondition&, NetworkState&) noexcept;

} // namespace reloaded::dsp::compressor
