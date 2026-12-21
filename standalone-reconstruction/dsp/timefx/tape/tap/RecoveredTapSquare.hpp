#pragma once
namespace reloaded::dsp::timefx::tape::tap {
// Scalar CRT141644c60 with exponent2, for finite tap differences. Qualified
// domain is zero or 2^-20 <= abs(x) <=2000 under round-to-nearest-even.
float tapSquare(float difference) noexcept;
}
