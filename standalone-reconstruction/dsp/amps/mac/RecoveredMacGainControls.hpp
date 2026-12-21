#pragma once
#include "../../RecoveredGain.hpp"

namespace reloaded::dsp::amps::mac {

// Semantic result, not an original ABI return value (source callbacks are void).
enum class GainControlUpdate { rejected, unchanged, updated };

// Source-static/OWNED A64 profile of the target portion of16a8d04/16a8da4.
// Compares against PREVIOUS TARGET with epsilon bits3727c5ac. A duplicate
// preserves target bits and remaining, even when current differs. A changed
// target computes remaining from (Fs*.001f)*milliseconds, then the observed
// floor/fmod32/half16/round-away sequence. Negative finite timing is not clamped.
// Only target and remaining may change; current and timing are untouched.
//
// OWN guards: nonfinite operational inputs/intermediates are rejected before
// any mutation. A duplicate does not inspect timing/current/remaining. Timing
// is inspected only for an actual change. These guards are not source clamps.
// Inherits FPCR; no MSR, allocation, clock or locks. Compile without fast-math
// and with contraction disabled. Tested locally at FPCR0 and FZ1; NaN/Inf,
// exception flags, interposition and whole StarMono are outside qualification.
GainControlUpdate setMacGainLinearTarget(GainState&,const GainTiming&,
                                         float linearTarget) noexcept;

// Output callback16a8d04: FMUL(dB,bits3d4ccccd), ordinary Apple libSystem
// ::__exp10f, then the target scheduler above. Not PE pow10, std::pow or a fit.
// No public min/max/snap or normalized-property mapping is applied here.
GainControlUpdate setMacGainDecibels(GainState&,const GainTiming&,
                                    float decibels) noexcept;

// Polarity callback16a8da4: FRINTA(value)>0 ? -1 : +1, then same scheduler.
// +.5 selects-1; values below+.5, including negative values/zeros, select+1.
GainControlUpdate setMacGainPolarity(GainState&,const GainTiming&,
                                    float value) noexcept;

// Separate numeric composition; output stays bitwise unchanged on rejection.
// Zero produced by ordinary system underflow is accepted. Apple libSystem is
// an explicit dependency, not an approximation of its implementation.
bool macLinearGainFromDecibels(float decibels,float& linearGain) noexcept;

struct StarMasterLinear {
    float nativeCurrent=0.f;
    float compensationDecibels=0.f;
    float linearGain=0.f;
};

// Optional composition of the frozen current-only Master curve16c5894 with
// the observed FMUL.05/normal__exp10f tail. Preserves finite raw current bits,
// extrapolates below0 and uses final y=0 above1 per that curve. Rejects a
// nonfinite derived dB/gain before modifying output. Does not write native7,
// schedule a parameter, reset state or claim the full original callback.
bool macStarMasterLinearFromCurrent(float current,StarMasterLinear&) noexcept;

} // namespace reloaded::dsp::amps::mac
