#pragma once
namespace reloaded::dsp::cab {
// Reviewed CRT141644c60 near-one positive-base branch. Domain base
// [0.96875,1.03125], finite exponent and exponent*log(base) in[-80,80].
// Other inputs use host pow without an equivalence claim. FP flags excluded.
float cabPowerNearOne(float base,float exponent) noexcept;
} // namespace reloaded::dsp::cab
