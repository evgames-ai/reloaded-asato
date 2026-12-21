#pragma once
namespace reloaded::dsp::amps {
// CPU dispatch0 of original CRT142194160, qualified for positive finite float.
// Outside this domain local libm is used; FP flags/errno are not reproduced.
float crtParameterLog(float positive) noexcept;
// CPU dispatch0 of CRT142193990, qualified finite [-100,80], default rounding.
// Outside this interval local libm is used; FP flags/errno are not reproduced.
float crtParameterExp(float exponent) noexcept;
// Original inverse142178ae0, with its float log/div/exp and clamp order.
// Exactness requires finite inputs and the qualified exp interval above.
float remapNormalizedParameter(float normalized,float minimum,float maximum,float skew) noexcept;
// Final native target for the three parameterRemapped Amp Outputs:
//142130f50 uses double CRT log/div/exp, casts proportion to float, applies
// range[-60,12], then142130ed0 snaps to descriptorstep.1f. CPUdispatch0.
// The generic remap above remains the distinct float UI helper142178ae0.
float ampOutputDecibelsFromNormalized(float normalized) noexcept;
}
