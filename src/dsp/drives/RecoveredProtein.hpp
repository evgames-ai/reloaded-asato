#pragma once
#include "RecoveredDriveRecurrent.hpp"

namespace reloaded::dsp::drives {
struct ProteinConditionerWeights {
    std::array<float,2112> dense; // 2x32 + 2x32x32
    std::array<float,96> denseBias;
    std::array<float,4608> projectionScale;
    std::array<float,4608> projectionBias;
    std::array<float,144> baseScale;
    std::array<float,144> baseBias;
};
struct ProteinWeights {
    RecurrentWeights recurrent;
    ProteinConditionerWeights conditioning;
};

const ProteinWeights& recoveredProteinWeights() noexcept;
// The recovered control order is TONE then GAIN: callbacks 585a20/585a10
// target NN parameter groups at core+6d0/+710 respectively.
void evaluateProteinConditioner(const float* toneAndGain,
                                const ProteinConditionerWeights&,
                                float* output32) noexcept;
void updateProteinTargets(const float* conditionerOutput32,
                          const ProteinConditionerWeights&,
                          RecurrentState&) noexcept;
// Own initialization composition of recovered network operations. Caller
// supplies finite normalized controls; no filters, volume, bypass or resampler.
void prepareProteinNetwork(float tone,float gain,RecurrentState&) noexcept;
void conditionProteinNetwork(float tone,float gain,RecurrentState&) noexcept;
} // namespace reloaded::dsp::drives
