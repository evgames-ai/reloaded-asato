#pragma once
#include "../RecoveredLeadStages.hpp"

namespace reloaded::dsp::amps::mac {
// Normal numeric prepare subsequences16bf3e4..16bf50c and16bfda8..16bfea4:
// copy biases->targets, zero CURRENT prefixes, then project32 constant .5
// features. Exactly192 front /96 back entries per scale/offset array; tails
// of fixed3x16 NetworkCondition are preserved. No current snap to targets.
//
// This is a semantic OWN reset effect, not whole constructor/prepare/owner.
// Source separately zeroes hidden32/16 before these subsequences; this API
// deliberately does not receive/reset hidden, features or either scratch.
// It does not read actual features or model.initialHidden/NN/embeddings.
// Live initialized disjoint model/condition and finite active projection
// coefficients/intermediates required. Old target/current prefix values can
// be arbitrary; no reads before overwrite. No scan/guards/late rollback.
// Inherits FPCR; no exception/errno/observer-order qualification. No allocation,
// locks, file loading, Original execution or Native/app selection.
void resetLeadPath0FrontProjection(const LeadFrontModelData&,NetworkCondition&) noexcept;
void resetLeadPath0BackProjection(const LeadBackModelData&,NetworkCondition&) noexcept;
} // namespace reloaded::dsp::amps::mac
