#pragma once
#include "../../drives/RecoveredDriveRecurrent.hpp"

namespace reloaded::dsp::amps::mac {

using LeadPath1NetworkScratch=std::array<float,64>;

// Source-static numeric core16a2078..16a3288 of prepared965a, associated by
// actual callers with the two model2/path1 stages. Exactly32 mono samples,
// GRU3x8, explicit persistent scratch64. This is OWN semantic storage, not a
// Source pointer-descriptor ABI, loader, reset or lifecycle implementation.
// The front's1,137 numeric model words were compared statically. No back-model
// identity, source-runtime or whole amp/app equivalence follows from this API.
//
// Caller supplies live initialized exclusive objects, finite weights/state/
// input/conditionStep and finite intermediate arithmetic. Audio may be exactly
// in-place or disjoint; no partial overlap. Model/state/scratch/audio must be
// mutually disjoint except exact input==output. No validation or late rollback.
// Targets are read-only; current coefficients, hidden24 and all scratch64 are
// updated. conditionStep is the Source s0 argument; observed callers pass the
// exact .001f word0x3a83126f. It is never clamped, normalized or fitted here.
// Inherits FPCR. No FPSR/exception/errno/observer-order qualification, gains,
// oversampling, owner callbacks, allocation, locks, Native or app selection.
// AppleARM64 only: no-fast-math, ffp-contract=off, explicit NEON FP boundaries.
void processLeadPath1NetworkBlock32(const float* input,float* output,
    const drives::RecurrentWeights&,drives::RecurrentState&,
    LeadPath1NetworkScratch&,float conditionStep) noexcept;

} // namespace reloaded::dsp::amps::mac
