#pragma once
#include "compressor/RecoveredCompFilters.hpp"

namespace reloaded::dsp::compressor::mac {

// OWN arithmetic leaf for the four retained Comp loops at16c7a58,16c7b14,
//16c7bc4,16c7c8c. A semantic Biquad32State, never a Source owner/ABI view.
// Exact sequence per frame: FMADD/FMADD/FMSUB/FMUL/FNMSUB. Coefficients
// remain readonly; local z1/z2 are published only after32 successful frames.
// Does not prepare coefficients, select a profile, scale, or run Tone/EQ.
//
// Requires macOS ARM64, FPCR exactly0 or01000000, no fast-math and contraction
// off outside explicit instructions. Inherits FPCR unchanged: no FZ scope.
// FPSR may accrue arithmetic flags. The numerical oracle covers normal/zero
// finite arithmetic; hardware FZ/subnormal behavior is not independently
// qualified by those goldens or evidence of the manufacturer's caller mode.
//
// samples is a live, aligned, writable32-float span, disjoint from the whole
// live Biquad32State. The caller owns object validity and exclusive access.
// Structural/initial-domain rejection (including any nonfinite input/state)
// returns false before writes. Later nonfinite arithmetic returns false with
// earlier audio frames retained, failing and remaining frames untouched, and
// the whole state unchanged. No whole-graph rollback is promised. Guards and
// false are OWN support policy, not observed native error-return semantics.
// No allocation, locks, provider, hidden global, fallback, or environment edit.
bool processBiquadBlock32(float* samples,Biquad32State&) noexcept;

} // namespace reloaded::dsp::compressor::mac
