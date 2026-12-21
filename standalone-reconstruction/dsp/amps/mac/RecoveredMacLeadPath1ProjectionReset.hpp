#pragma once
#include "../RecoveredLeadAlternate.hpp"

namespace reloaded::dsp::amps::mac {

// Borrowed OWN semantic coefficient arrays, not a Source descriptor/object ABI.
struct LeadPath1ProjectionView {
    const std::array<float,4608>& scaleMatrix;
    const std::array<float,4608>& offsetMatrix;
    const std::array<float,144>& scaleBias;
    const std::array<float,144>& offsetBias;
};
template<unsigned Inputs>
LeadPath1ProjectionView leadPath1Projection(const LeadAlternateModelData<Inputs>& m)noexcept{
    return {m.scaleMatrix,m.offsetMatrix,m.scaleBias,m.offsetBias};
}

//16ae8a8..16aeca4: copies biases to targets, then fused32-feature projection
// in three48-target blocks. Targets only; currents/hidden are preserved.
// Caller supplies live initialized model/features/state, state disjoint from
// all inputs, finite model/features and finite intermediate arithmetic.
// Read-only input spans may coincide. No guards, alias fallback or rollback.
void projectLeadPath1Features(const LeadPath1ProjectionView&,
    const std::array<float,32>& features,drives::RecurrentState&)noexcept;

// Exact normal numeric helper16c1f3c..16c22ec (RET16c22e8). Copies target
// biases, zeros both144-word current arrays to+0, then projects32 constants.5
// using FMA in the observed order. Does not read or change hidden, features,
// neural scratch, hyper scratch, raw controls or model. The owning prepare's
// preceding hidden24-zero stores are a separate effect; this API does not do
// them or snap currents to final targets. Subsequent conditioner updates only
// targets. No whole Source constructor/owner/lifecycle qualification follows.
// Caller supplies live initialized exclusive state, disjoint finite model and
// finite projection results; previous state contents need not be finite.
// Both APIs inherit FPCR; no FPSR/errno/store-observer-order qualification,
// allocation, locks, gain changes, file loading or Native/app selection.
// AppleARM64 only, -fno-fast-math -ffp-contract=off; explicit NEON fusion.
void resetLeadPath1Projection(const LeadPath1ProjectionView&,
    drives::RecurrentState&)noexcept;

} // namespace reloaded::dsp::amps::mac
