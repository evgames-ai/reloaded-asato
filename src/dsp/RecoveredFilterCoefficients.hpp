#pragma once
#include "RecoveredEqLeaf.hpp"
#include <array>
#include <cstdint>

namespace reloaded::dsp {

enum class RecoveredFilterType : std::uint32_t {
    lowpassFirst = 0, lowpassSecond = 1,
    highpassFirst = 2, highpassSecond = 3, peak = 4,
    lowShelfFirst = 5, lowShelfSecond = 6,
    highShelfFirst = 7, highShelfSecond = 8, bypass = 9
};

// Types and operation ordering from 0x1405857e0 and its seven helpers.
// Positive finite rate/Q/gain, frequency in (0, rate/2), scalar CRT dispatch0.
// linearGain is an amplitude ratio, not dB. Post scale is not folded into
// coefficients: the original processing applies it with a separate rounding.
EqBiquadCoefficients makeRecoveredFilterCoefficients(RecoveredFilterType,
    float frequency, float q, float linearGain, float sampleRate) noexcept;

// Observed 60-byte filter storage for reference/continuation. Designing new
// coefficients retains all four history fields, exactly as the source setter.
struct RecoveredFilterState {
    float sampleRate = 48000.0f, frequency = 1000.0f, q = 0.70710677f, linearGain = 1.0f;
    RecoveredFilterType type = RecoveredFilterType::bypass;
    float postScale = 1.0f;
    EqBiquadCoefficients coefficients;
    std::array<float, 4> history {};
};
static_assert(sizeof(RecoveredFilterState) == 60);

void setRecoveredFilter(RecoveredFilterState&, RecoveredFilterType,
    float frequency, float q, float linearGain, float postScale) noexcept;
}
