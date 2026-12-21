#pragma once
#include "RecoveredMacLeadPath1Controls.hpp"
#include "RecoveredMacLeadPath1BackConditioner.hpp"
#include "RecoveredMacLeadPath1Network.hpp"
#include "RecoveredMacMonoGain.hpp"
#include <cstddef>

namespace reloaded::dsp::amps::mac {

// Remaining normal body scalars R+2678 and R+1f20, supplied explicitly by the
// caller. No constructor constants/defaults/public binding are inferred.
struct LeadPath1ActiveLevels {float inputLinear,outputLinear;};

// OWN initialized semantic storage, not a Source object ABI or cold/warm seed.
// frontFrame includes Source's category/embedding cache AND an OWN84B Raw21
// trace (the actual Source builds Raw21 on its stack). All bytes are defined;
// no callback pointer, allocation or commercial object is held here.
struct LeadPath1ActiveState {
    LeadAlternateState front{},back{};
    LeadPath1NetworkScratch frontScratch{},backScratch{};
    LeadPath1FrontInputFrame frontFrame{};
    GainState outputGain{},polarityGain{};
};
static_assert(sizeof(LeadPath1ActiveState)==6264);
static_assert(offsetof(LeadPath1ActiveState,back)==2784
    &&offsetof(LeadPath1ActiveState,frontScratch)==5568
    &&offsetof(LeadPath1ActiveState,backScratch)==5824
    &&offsetof(LeadPath1ActiveState,frontFrame)==6080
    &&offsetof(LeadPath1ActiveState,outputGain)==6240
    &&offsetof(LeadPath1ActiveState,polarityGain)==6252);

// Exact prepared-body order of965a16ab190..16ab398: input level -> front
// Raw21/MLP/projection/GRU -> front postGain -> back preGain -> back MLP/
// projection/GRU -> back postGain -> output level -> output gain -> polarity.
// Five distinct FMUL stages, both GRUs use exact step3a83126f. Always runs both
// conditioners here; the caller's earlier poll/condition pass is separate.
// No ring/path/model selector, global fade, resampling, public poll or prepare.
//
// Exactly32 samples; input==output or disjoint float4-aligned spans. All other
// input/model/state objects must be initialized/live and pairwise disjoint,
// also disjoint from audio. Own structural guards and finite checks of input,
//12 raw currents, all5 levels, gain states and the selected embedding16 reject
// BEFORE any state/audio write. Categories must FCVTZU to<2 (own bounds guard).
// Finite active coefficients, current scale/bias/hidden and ALL intermediate
// arithmetic remain caller preconditions; no full-model scan or late rollback.
// Old targets/features/scratches/frame are overwritten before consumption;
// unused model initialHidden/back embeddings are not read. No reset/snap.
// Success is not a readiness proof for arbitrary models or states.
//
// Mutates only output and the OWN state6264B, including frame trace. Inherits
// FPCR, no exception flags/errno/observer-order claim. Source-static+OWN proof,
// no Original execution, whole owner/lifecycle or Native/app qualification.
bool processLeadPath1ActiveBlock32(const float* input,float* output,
    const LeadPath1FrontControlValues&,const LeadPath1BackControlValues&,
    LeadPath1ActiveLevels,const LeadAlternateFrontModelData&,
    const LeadAlternateBackModelData&,LeadPath1ActiveState&) noexcept;

} // namespace reloaded::dsp::amps::mac
