#pragma once
#include "RecoveredMacLeadPath0Controls.hpp"
#include "RecoveredMacLeadPath0Network.hpp"
#include "RecoveredMacMonoGain.hpp"
#include <cstddef>

namespace reloaded::dsp::amps::mac {
// Explicit remaining prepared-body levels R+1b30/R+13d8. No cold constants,
// final prepare values, public controls or runtime immutability inferred.
struct LeadPath0ActiveLevels {float inputLinear,outputLinear;};

// Initialized OWN semantic storage; no Source ABI, pointer or allocation.
// The Raw21 trace is OWN storage; Source uses its stack for those21 floats.
struct LeadPath0ActiveState {
    LeadNeuralState front{},back{};
    LeadPath0FrontInputFrame frontFrame{};
    GainState outputGain{},polarityGain{};
};
static_assert(sizeof(LeadPath0ActiveState)==11576);
static_assert(offsetof(LeadPath0ActiveState,back)==5696
    &&offsetof(LeadPath0ActiveState,frontFrame)==11392
    &&offsetof(LeadPath0ActiveState,outputGain)==11552
    &&offsetof(LeadPath0ActiveState,polarityGain)==11564);

// Normal prepared body965a16ab664..16ad978, before currentPath is reread:
// input level -> front Raw21/MLP/projection/GRU2x16 -> front postGain -> back
// preGain -> back MLP4/projection/GRU1x16 -> back postGain -> output level ->
// output gain -> polarity gain. Five distinct FMUL passes, step3a83126f per
// sample in both cores. Both conditioners ALWAYS run; an earlier poll/update
// remains separate. In particular this does not call the Back polling wrapper.
// No selection/router, rings, fades, resampling, public poll, prepare or reset.
//
// Exactly32 samples. Audio input==output or disjoint float4-aligned spans.
// All objects initialized/live and otherwise pairwise disjoint, also from
// audio. Structural guards plus finite input,12 raw currents,5 levels, both
// gain states and selected embedding16 are checked BEFORE state/audio writes.
// Each category must FCVTZU to<2 (OWN bounds guard). Active coefficients,
// current scale/offset/hidden and all intermediate arithmetic must be finite;
// those are caller preconditions, not full scans or partially mutating guards.
// Old active targets/features/scratches/frame are overwritten before use;
// inactive model/condition/hidden tails are preserved. No repair or late rollback.
//
// Mutates only output and OWN state11576B. Inherits FPCR; no exception/errno/
// observer-order claim. Static + independent OWN numeric proof only; no whole
// Source owner/lifecycle, Original runtime, Native/app or full-chain admission.
bool processLeadPath0ActiveBlock32(const float* input,float* output,
    const LeadPath0FrontControlValues&,const LeadPath0BackControlValues&,
    LeadPath0ActiveLevels,const LeadFrontModelData&,const LeadBackModelData&,
    LeadPath0ActiveState&) noexcept;
} // namespace reloaded::dsp::amps::mac
