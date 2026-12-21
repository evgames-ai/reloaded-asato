#pragma once
#include "RecoveredPreparedD30StarAmp.hpp"

namespace reloaded::dsp::amps::mac {

// Caller-owned/preallocated OFF-STACK scratch. No initialized DSP history is
// required in Work, but all object bytes/live types must be initialized. Models
// stay shared const. No pointers/ownership/refcounts in persistent scratch.
struct PreparedD30StarAmpStereoWork {
    std::array<PreparedD30StarAmpState,2> candidate;
    std::array<PreparedD30StarAmpWork,2> mono;
    std::array<std::array<float,32>,2> audio;
};
static_assert(std::is_standard_layout_v<PreparedD30StarAmpStereoWork>
    &&std::is_trivially_copyable_v<PreparedD30StarAmpStereoWork>
    &&sizeof(PreparedD30StarAmpStereoWork)==135360
    &&alignof(PreparedD30StarAmpStereoWork)==8
    &&offsetof(PreparedD30StarAmpStereoWork,mono)==67424
    &&offsetof(PreparedD30StarAmpStereoWork,audio)==135104);
static_assert(sizeof(std::array<PreparedD30StarAmpState,2>)==67424);

// OWN paired policy over the frozen mono prepared driver, not original stereo
// atomicity/whole graph rollback. Exactly32 post-Mod samples per channel, both
// writablefloat4aligned spans disjoint from each other, State pair, Work and all
// explicit/fixed RO models. Live initialized/exclusive correct typed objects,
// prepared finite-arithmetic state/domain and immutable correct model identity
// are caller preconditions; guards do not establish arbitrary pointer validity.
//
// Copies State/audio to Work and processes left then right candidates. Stops
// on first false. ONLY if both accept, commits BOTH States and L/R. False leaves
// caller67,424State bytes and256audio bytes unchanged; Work unspecified. No
// fallback/passthrough, lifecycle/setter/dedup/profile or logical-mono policy.
// Exclusive rejection atomicity is not concurrent hardware publication. State
// of an enclosing graph/preamp, FPSR, errno and observers are outside rollback.
// No heap/locks/FPCR change or large stack copies. Logical mono uses the mono
// API. Compile -fno-fast-math -ffp-contract=off -fno-builtin-tanhf for leaves.
bool processPreparedD30StarAmpStereoBlock32(float* left32,float* right32,
    const StarModelData&,std::array<PreparedD30StarAmpState,2>&,
    PreparedD30StarAmpStereoWork&) noexcept;

} // namespace reloaded::dsp::amps::mac
