#pragma once
#include "../RecoveredAmpNetwork.hpp"

namespace reloaded::dsp::amps::mac {

// Semantic typed buffers, not a Source object/carrier ABI. Extracted from
// the qualified Star numerical body at prepared965a16afc04. New call boundaries
// pass retained Star and D30 numerical corpora; OWN typed wiring is tested.
//
// Exactly32 mono samples. Caller supplies live initialized exclusive buffers,
// finite model/state and finite arithmetic in the admitted numerical domain.
// Input==output or disjoint audio spans only; no partial overlap. Weights,
// condition and recurrent must be mutually disjoint and disjoint from audio.
// No guards, normalization, copying of aggregates, hidden reset, lifecycle,
// gains, alignment ring, resampling, model selection, allocation or locks.
// Inherits FPCR; no new FPSR/errno/nonfinite/global-amp qualification.
// Targets are read-only; currents/hidden/scratch mutate in source order.
// AppleARM64, no-fast-math, ffp-contract=off; explicit NEON fused boundaries.
void processMacAmpNetworkBlock32(const float* input, float* output,
                                const NetworkWeights& weights,
                                NetworkCondition& condition,
                                NetworkState& recurrent) noexcept;

} // namespace reloaded::dsp::amps::mac
