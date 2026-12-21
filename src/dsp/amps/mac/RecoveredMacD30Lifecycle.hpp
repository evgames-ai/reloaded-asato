#pragma once
#include "RecoveredMacD30Owner.hpp"

namespace reloaded::dsp::amps::mac {

// Two bounded OWN numerical effects, not a Source constructor/whole prepare,
// external reset/release, model loader, router or runtime profile. No implicit
// force stages or audio processing. No OWN heap/locks or FPCR writes. Finite/
// alias/derived guards reject before persistent writes; errno/FPSR/observable
// intermediate effects and full Source-runtime equivalence are not claimed.

// Exactly4 readable, float4-aligned FINITE raw currents; the16B span, model
// and neural must be live/initialized and pairwise disjoint. Model identity and
// valid arithmetic inputs are caller preconditions, not RT hashing/scanning.
// Requires model.network.outputBias BITS+0: selected Source prepare writes+0
// to N+148; this typed effect preserves its const model instead of mutating it.
// Stages D30State, sets hidden48/currentScale288/currentOffset288 to+0, then
// regenerates targets/features16/hyperScratch32 with EXISTING Raw4. Checks all
// regenerated arrays finite before commit. Transient .5 projections from the
// Source prepare are overwritten by its conditioner and are not reproduced.
//
// ALL128 recurrent scratch words are preserved BYTES, never read numerically:
// arbitrary initialized NaN/Inf/subnormal/signedzero bits there are allowed for
// this effect, without admitting them to an active core. Old overwritten arrays
// may also be nonfinite. Does not clear the whole state, change Raw4/model/
// owner, load defaults, copy initialHidden or apply any force stage.
bool applyD30NeuralPrepareEffect(const float* existingRaw4,
    const D30ModelData&,D30State&) noexcept;

// Selected pre-public-force effect16bb07c..16bb110. Reads ONLY OLD Audio0/1
// targets, OLD output/polarity linear targets and explicit finite sampleRate.
// Uses ordinary Mac exp10f(dB*.05), FRINTA polarity and epsilon3727c5ac; close
// targets retain their exact OLD bits. Atomically writes Fs,current=selected
// target,target=selected,remaining+0 for both gains. Preserves ms and every
// other byte. Old Fs/current/remaining and unrelated fields are NOT validated;
// they may have arbitrary initialized bits. No scheduler/fmod/force/reset.
//
// This effect precedes public/Mono/inner/conditioner/audio forces. A later new
// public Output can schedule a ramp; no automatic second snap is supplied.
bool snapD30GainsFromExistingNodeTargets(D30OwnerState&,float sampleRate) noexcept;

// Source-static effects + qualified OWN leaves, without a new Original oracle.
// Compile no-fast-math/ffp-contract=off; conditioner -fno-builtin-tanhf.
} // namespace reloaded::dsp::amps::mac
