#pragma once
#include "RecoveredMacStarCore.hpp"

namespace reloaded::dsp::amps::mac {

// Source-static composition of prepared965a callbacks. These APIs are NOT a
// new original-runtime qualification and do not advance either smoother level.
// Inputs are finite, already clamped physical values: six knobs in [0,1],
// raw mode in [0,2]. No public descriptor quantization is performed here.
// Own guards return false before mutating an output for invalid input.

// StarMono callback16c5490: (value-x0)*(y1-y0)/(x1-x0)+y0, separately rounded
// FMUL before FDIV, no FMA. The result is the inner gain-node TARGET.
bool starGainTargetFromPhysical(float physical, float& nativeTarget) noexcept;

// StarMono seven callbacks -> inner seven TARGETS in MLP order. Identity paths
// preserve raw mode (including fractional values), with no /2 or rounding.
// The conditioner consumes CURRENT values emitted by the inner nodes; using
// these targets as current values requires explicit force/settled semantics.
bool starNativeTargetsFromControls(const StarControls& deliveredPhysical,
                                   StarNativeControls& nativeTargets) noexcept;

// Inner master callback16c5894, only its curve -> dB stage16c58a8..16c59a0.
// Pass the delivered inner CURRENT master. Linear gain (multiply.05/exp10f),
// output gain/ramp, and smoothing state are intentionally separate APIs/tasks.
bool starMasterCompensationDecibels(float deliveredNativeMaster,
                                   float& decibels) noexcept;

} // namespace reloaded::dsp::amps::mac
