#pragma once
#include "../RecoveredLeadAlternate.hpp"

namespace reloaded::dsp::amps::mac {
using LeadPath1BackInputs=std::array<float,4>;

// Source-static16adf88..16ae8a8 +16ae8a8..16aeca4, actual model2/path1 back
// association from normal callers. Raw4 is already assembled: no public knob
// names, scaling, clamps, smoothing, owners or callbacks are inferred here.
// All13 numeric fields of the semantic back model were compared statically
// (12,913 words). OWN initialHidden/unused embeddings are not Source fields.
// Caller supplies initialized pairwise-disjoint input/model/state, finite
// coefficients and finite arithmetic. Rejects any nonfinite raw input before
// mutation. No model scan, alias fallback or late rollback. The Source SIMD
// and scalar first layers agree per output in this disjoint finite domain.
// Writes hyperScratch64,features32,targetScale144,targetBias144 only. Currents,
// hidden and all other bytes are preserved. Inherits FPCR; normal libSystem
// tanhf; no exception flags/errno/write-observer qualification, reset, gains,
// allocation, locks, file loading, Original runtime or Native/app selection.
// AppleARM64: -fno-fast-math -ffp-contract=off -fno-builtin-tanhf required.
bool updateLeadPath1BackCondition(const LeadPath1BackInputs&,
    const LeadAlternateBackModelData&,LeadAlternateState&)noexcept;
} // namespace reloaded::dsp::amps::mac
