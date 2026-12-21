#pragma once
#include "RecoveredMacLeadPreparedMixer.hpp"

namespace reloaded::dsp::amps::mac {
// Normal numeric prepare16be7d4(L=I+17a8,Fs)..16c1f3c, over OWN semantic
// storage. Models were already bound separately: every network.outputBias
// must have exact+0 bits, corresponding to the Source writes of+0 into its
// mutable model objects. Models are const here and are never changed. No
// Source loader, constructor, control defaults or final body levels inferred.
//
// Order: Front0 reset+real condition, Back0 reset+real condition, Audio2p0
// presnap; Front1 reset+real condition, Back1 reset+real condition, Audio2p1
// presnap; current<-EXISTING requested, both fade presnaps; history512 clear.
// Neutral projection reset is followed by the actual delivered Raw condition,
// not retained as the final targets. Only active hidden32/16/24/24 and current
// coefficient prefixes192/96/144/144 are zeroed. Targets/features/hyperScratch
// update; all recurrent scratches, inactive path0 tails and hidden tails stay.
// Front-frame traces are assembled from existing Raw/selected embeddings.
//
// Presnap reads audio NODE TARGETS and OLD LINEAR TARGETS, converts dB/polarity,
// retains old target bits within epsilon3727c5ac, then current<-selected target
// and remaining<-+0. All six internal/fade sample rates become sampleRate;
// ms is preserved even if nonfinite. Old gain.current/remaining/Fs and node
// current/mode/dirty/steps/increment are not consumed. This is a direct snap,
// not the timed setMacGain* scheduler. Requested signed integer is not clamped.
// Pending, delay, branch, writeIndex, node state, Raw/pre/postGain/levels and
// external Audio2/timings remain untouched. History is exactly ONE512B clear.
//
// Work is caller-preallocated. Six full spans(state,Work,four models) must be
// pairwise disjoint and nonoverflowing before reads/copy. Live initialized
// objects are preconditions. finite Fs, consumed node/linear targets and their
// derived values, Raw/category/selected embeddings are guarded. Active MLP/
// projection coefficients/intermediates finite remains a precondition. No
// whole-model/GRU/history/readiness scan, repair, implicit control tick/force,
// warmup, audio processing, allocation, locks or FPCR modification. Old fields
// overwritten or not read can contain NaN. Entire state/models are preserved
// on every rejection; Work can contain a partial transaction.
bool applyLeadPrepareEffect(float sampleRate,LeadPreparedOwnerModels,
    LeadPreparedMixerState&,LeadPreparedMixerWork&) noexcept;

// DISTINCT caller effect16bc614..16bc6a0, AFTER applyLeadPrepareEffect and
// BEFORE outer Amp3 routing prepare/Public24 force/downstream forces. Only
// external Audio2 output/polarity gains+their Fs change by the same direct
// presnap rule; external nodes are NOT forced. Two disjoint complete state/
// Work spans; finite Fs/consumed targets/derived values; same transaction rule.
// Neither API orders the caller's other prepare/force steps automatically.
// No complete Source lifecycle, Native/app or full-chain qualification follows.
bool snapLeadExternalGainsForPrepare(float sampleRate,
    LeadPreparedMixerState&,LeadPreparedMixerWork&) noexcept;
} // namespace reloaded::dsp::amps::mac
