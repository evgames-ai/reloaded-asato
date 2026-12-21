#pragma once

namespace reloaded::dsp::amps {
// Scalar CRT 0x141644c60 with base fixed at 10, CPU dispatch flag zero.
// Exact finite-domain qualification: exponent [-32,32], default nearest-even
// rounding, contraction disabled. Outside this interval uses platform libm,
// which is deliberately not claimed bit-equivalent to the original CRT.
float pow10ForAudio(float exponent) noexcept;
}
