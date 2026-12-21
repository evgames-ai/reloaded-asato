#pragma once
#include "../RecoveredD30.hpp"
#include <array>

namespace reloaded::dsp::amps::mac {

// Raw float slots self+1b8,1bc,1c0,1c4 in that order. This API does not
// associate public controls/names, normalize, clamp, load defaults or prepare.
using D30NativeControls = std::array<float,4>;

// Source-static transcription of prepared965a 16b13e4..16b1dd4 (RET16b1dd0).
// Existing D30ModelData/D30State are semantic storage, NOT a Mac object ABI or
// a demonstrated source-loader binding. Apple ARM64 only; isolated candidate.
// A fixed192-case corpus in FPCR0/FZ1 matches one retained original leaf
// capture. The permanent test checks that scope, without Native admission.
//
// Rejects any nonfinite raw control before mutation. The caller supplies live,
// initialized, pairwise-disjoint controls/model/state and a finite model with
// finite arithmetic/conditioner results in the admitted FP domain. No model
// hashing, derived-value repair, alias fallback or late rollback is supplied.
// Writes hyperScratch32,features16,targetScale288,targetOffset288 only.
// currentScale/currentOffset and the ENTIRE recurrent state are preserved.
// No recurrent/audio processing, resets, gains, lifecycle, OWN allocation/lock.
// Inherits FPCR; no exception-flag/errno/observer-order qualification claimed.
//
// Explicit fused chains and normal libSystem tanhf; future builds require
// -fno-fast-math -ffp-contract=off -fno-builtin-tanhf. This does not select a
// Native profile or establish original-runtime/whole D30/full-chain parity.
bool updateD30Condition(const D30NativeControls&,const D30ModelData&,
                        D30State&) noexcept;

} // namespace reloaded::dsp::amps::mac
