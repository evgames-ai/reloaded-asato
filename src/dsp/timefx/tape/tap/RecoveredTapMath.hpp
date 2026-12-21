#pragma once
namespace reloaded::dsp::timefx::tape::tap {
// Scalar dispatch0 of original142193990, including the subnormal result range.
// For a finite argument below the reviewed reduction range the source calls a
// CRT error reporter then returns0. We reproduce that numeric0, not errno/flags.
bool tapExpWithinNumericDomain(float) noexcept;
float tapExp(float) noexcept;
}
