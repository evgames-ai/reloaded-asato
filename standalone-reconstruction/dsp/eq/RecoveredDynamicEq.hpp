#pragma once
#include "../RecoveredEqLeaf.hpp"
#include "../RecoveredFilterCoefficients.hpp"
#include <array>
#include <cstdint>

namespace reloaded::dsp::eq {
struct DynamicBand {
    float frequency=1000.f,q=0x1.6a0902p-1f,linearGain=1.f;
    RecoveredFilterType type=RecoveredFilterType::bypass;
    float currentFrequency=1000.f,currentQ=0x1.6a0902p-1f,currentGain=1.f;
    std::uint32_t changedFlags=0;
    float smoothing=.005f;
};
static_assert(sizeof(DynamicBand)==36);
struct DynamicEqState {
    std::array<DynamicBand,11> bands;
    EqCascade11State cascade;
};
// Original inline coefficient path57ad70; its tangent argument multiplies
// by1/48000, preserving a rounding distinct from the generic filter designer.
EqBiquadCoefficients makeDynamicCoefficients(RecoveredFilterType,float frequency,float q,float linearGain) noexcept;
void processDynamicEqBlock32(float* left,float* right,DynamicEqState&) noexcept;
}
