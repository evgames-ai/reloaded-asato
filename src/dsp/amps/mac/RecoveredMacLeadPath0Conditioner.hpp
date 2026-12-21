#pragma once
#include "../RecoveredLeadStages.hpp"

namespace reloaded::dsp::amps::mac {
using LeadPath0FrontInputs=std::array<float,21>;
using LeadPath0BackInputs=std::array<float,4>;

// Normal Source965a16aa730/16aa9a0 calls the same MLP21/MLP4 leaves already
// inspected for path1, followed by DIFFERENT projections: front192 and back96
// targets (96 per recurrent layer). Raw21 is already assembled; no category
// conversion, callbacks, poll/force, public names or gains occur here.
//
// OWN semantic storage is the existing fixed3x16 LeadNeuralState, not Source
// ABI. Writes hyperScratch64,features32 and only the first192/96 targetScale
// and targetOffset floats. Preserves ALL current coefficients, hidden48,
// networkScratch128 and unused target tails. No initialization/reset/snap.
// Each MLP21/4->32->32->32 uses96 normal libSystem tanhf calls and explicit
// fused accumulations, then projection in ascending feature order.
//
// Initialized/live, pairwise-disjoint input/model/state and finite ACTIVE
// coefficients/intermediate arithmetic are caller preconditions. All raw
// inputs are checked finite before mutation. No model scan or late rollback;
// unused NN fields,initialHidden and back embeddings are not read. Inherits
// FPCR; no exception/errno/observer-order claims, allocation, locks or files.
// Source-static + OWN math proof, no Original execution/lifecycle/Native GO.
// Apple ARM64 with no-fast-math,ffp-contract=off,fno-builtin-tanhf required.
bool updateLeadPath0FrontCondition(const LeadPath0FrontInputs&,
    const LeadFrontModelData&,LeadNeuralState&) noexcept;
bool updateLeadPath0BackCondition(const LeadPath0BackInputs&,
    const LeadBackModelData&,LeadNeuralState&) noexcept;
} // namespace reloaded::dsp::amps::mac
