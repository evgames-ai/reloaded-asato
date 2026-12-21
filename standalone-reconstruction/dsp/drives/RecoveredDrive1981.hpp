#pragma once
#include "RecoveredDriveRecurrent.hpp"

namespace reloaded::dsp::drives {
struct Conditioner1981Weights {
    std::array<float, 544> dense;
    std::array<float, 48> denseBias;
    std::array<float, 2304> projectionScale;
    std::array<float, 2304> projectionBias;
    std::array<float, 144> baseScale;
    std::array<float, 144> baseBias;
};
struct Drive1981Weights {
    RecurrentWeights recurrent;
    Conditioner1981Weights conditioning;
};

const Drive1981Weights& recoveredDrive1981Weights() noexcept;
// Port of a lane of original SIMD tanh 142191950, distinct from the rational
// approximation used inside the recurrent gates.
float driveConditionerTanh(float value) noexcept;
void evaluateDrive1981Conditioner(const float* driveAndCut,
                                 const Conditioner1981Weights& weights,
                                 float* output16) noexcept;
void updateDrive1981Targets(const float* conditionerOutput16,
                           const Conditioner1981Weights& weights,
                           RecurrentState& state) noexcept;
} // namespace reloaded::dsp::drives
