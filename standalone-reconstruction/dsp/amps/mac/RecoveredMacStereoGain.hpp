#pragma once
#include "../../RecoveredGain.hpp"

namespace reloaded::dsp::amps::mac {

// OWN C++ transcription of prepared965a1670e1c..1671070: one common32-value
// coefficient vector and ONE state advance, applied to two distinct channels.
// Semantic GainState12B, not the source object's20B ABI. Exactly32 writable
// floats per channel; float4 alignment suffices. Both audio spans and State
// must be disjoint, finite and in the finite-arithmetic admitted domain.
//
// Inherits FPCR. No allocation, locks, callback, mapping or prepare. The31
// coefficient updates use explicit FMA; the next-block endpoint uses FADD.
// FP exception/errno order, NaN/Inf and overlapping spans are outside scope.
// Static source + OWN A64/qualified Mono arithmetic comparisons only: the
// original Stereo leaf has NOT been executed. No app profile is selected.
// Compile without fast-math and with contraction disabled.
void processStereoGainBlock32(float* left32,float* right32,GainState&) noexcept;

} // namespace reloaded::dsp::amps::mac
