#pragma once
#include "RecoveredMacStarOwner.hpp"

namespace reloaded::dsp::amps::mac {

// Four OWN bounded numerical effects from star-lifecycle-plan-v1. They are
// not a source ctor/wholeModule prepare, external reset/release, router or
// runtime profile. No implicit force stages, model loading or audio processing.
// No heap/locks/FPCR changes. Own finite/alias/derived guards reject before any
// persistent write. Evaluation effects/FPSR/errno/observer order not claimed.

// Fresh live OWN owner only: caller initializes its storage/metadata bytes.
// Replaces operational mode,target,dirty,steps,remaining,increment,current of
// all25nodes; raw7=.5,compensation+0,timings48000/20and100,gains all+0. Source
// audio increments are-0. Preserves default/min/max/skew,opaque ownerBytes and
// reserved14/reserved2d exactly. Discarded old operational values may be NaN.
// No neural argument, zeroing, Source pointers or metadata/default loader.
void seedStarOwnerOperationalDefaults(StarOwnerState&) noexcept;

// Exactly7 readable,float4-aligned FINITE raw currents, disjoint28B span from
// model/neural; model and neural disjoint. Prepared immutable model IDENTITY
// is a caller precondition, not RT hashing; outputBias bits+0 are guarded.
// Stages neural, resets hidden48/currentScale288/currentOffset288 to+0, then
// regenerates targetScale/targetOffset/features/hyperScratch via Mac conditioner.
// Guards finite regenerated arrays BEFORE commit. Preserves recurrentScratch128
// bitwise even for NaN/Inf/subnormal/-0: those bytes are NEVER read numerically.
// Old overwritten neural arrays may also be nonfinite; all object bytes must
// be initialized. This does not admit arbitrary preserved scratch to an active
// core. Features/hyper initial zeros in a cold fixture are OWN policy only.
// Never changes model/raw7/owner/router or applies any force stage.
bool applyStarNeuralPrepareEffect(const float* existingRaw7,
    const StarModelData&,StarCoreState&) noexcept;

// Pre-public-force effect16bc574..604. Read only OLD audio[0/1].target,
// outputGain.target,polarityGain.target and explicit finiteFs. Normal Mac output
// linear and FRINTA polarity -> epsilon3727c5ac target selection; preserve exact
// old target bits when close. Write Fs,current=selectedtarget,target(selected),
// remaining+0 for both gains only AFTER every finite derived check succeeds.
// Does NOT read ms/oldcurrent/remaining/other nodes/scalars to validate them:
// unread fields may contain arbitrary initialized bits and stay unchanged.
// No callback+scheduler+reset, fmod, force or final-target snap is substituted.
bool snapStarGainsFromExistingNodeTargets(StarOwnerState&,float sampleRate) noexcept;

// Only Star GainState subset ofslots4/5: require disjoint12B objects and finite
// targets. Copy exact target bits to current; remaining+0; target untouched.
// Old current/remaining may be nonfinite and are not read. No timing/nodes/
// other-model buffers/routing/neural access or external lifecycle name inferred.
bool snapStarAudioGainStatesToTargets(GainState& output,GainState& polarity) noexcept;

// Qualification of these effects is SOURCE-STATIC+OWNED testing/composition,
// not new original-runtime/lifecycle/whole amp/full-chain admission.
// Compile no-fast-math/ffp-contract=off; conditioner -fno-builtin-tanhf.
} // namespace reloaded::dsp::amps::mac
