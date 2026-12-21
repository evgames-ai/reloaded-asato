#pragma once
#include "RecoveredPreparedMixedAmp.hpp"

namespace reloaded::dsp::amps::mac {

// Read-only OWN prepared PE input, not another processing owner or Mac ABI.
// The caller prepares/stores this off the audio stack. No large return value.
struct PreparedMixedAmpPeSlice {
    D30MonoState clean;
    LeadMonoState lead;
    std::array<AmpParameterRamp,16> otherPublic;
    AmpParameterRamp leadMaster;
    D30Controls cleanControls;
    LeadControls leadControls;
};
using PreparedMixedAmpPhysical24=std::array<float,24>;
static_assert(std::is_trivially_copyable_v<PreparedMixedAmpPeSlice>
    &&std::is_standard_layout_v<PreparedMixedAmpPeSlice>
    &&sizeof(PreparedMixedAmpPeSlice)==24352);

// OWN finite composition only; not a whole Mac ctor/prepare/restore or app
// publication protocol. Internal profile48k only. All preserved PE Fs must
// already be48k; source Star/Router effects set their Fs48k without converting
// PE state/rate. Physical24 is explicit native physical input, never normalized,
// snapped, default-loaded or inferred from a preset/observation here.
//
// Live initialized objects/exclusive access/correct immutable Star model and
// prepared PE/finite-arithmetic neural domain are preconditions. State, Work
// and all read-only models/physical/slice spans are checked before writes;
// writable spans must be disjoint. Work.staged is the only whole-State copy;
// Work.audio128B is NEVER read/written. False preserves caller State, inputs
// and models bytewise; Work.staged is unspecified. One mono record, not a
// hardware-atomic publication or stereo pair transaction. No heap/locks/FPCR
// change. FPSR/errno/observer rollback excluded.

// Fresh UNSELECTED own sidecars only. Caller State supplies initialized Owner
// metadata/opaque/padding. Copies provided PE slice into Work; explicitly zeros
// Star neural/scratch as OWN storage policy (not a whole source cold claim),
// seeds only Mac operational Owner/Router fields, then applies physical24.
// Does not call a PE prepare or choose a Source preset/selection implicitly.
bool applyFreshPreparedMixedAmpLifecycle(const PreparedMixedAmpPeSlice&,
    const PreparedMixedAmpPhysical24&,const StarModelData&,
    PreparedMixedAmpState&,PreparedMixedAmpWork&) noexcept;

// Warm numerical reprepare with existing public targets, or with a wholly
// staged explicit physical24 batch. Never seed/zero scratch/load defaults or
// prepare PE. Existing accepted events in caller State are not rolled back.
bool applyWarmPreparedMixedAmpLifecycle(const StarModelData&,
    PreparedMixedAmpState&,PreparedMixedAmpWork&) noexcept;
bool applyWarmPreparedMixedAmpLifecycle(const PreparedMixedAmpPhysical24&,
    const StarModelData&,PreparedMixedAmpState&,PreparedMixedAmpWork&) noexcept;

// Shared order: neural prepare(existing raw7) -> Star gain snap(old internal
// audio targets) -> Router snap(existing requested) -> public0..4,Star5..12,
// PE13..22,selector23 force -> Star mono8/inner7+condition/audio2 -> PELead96
// force/controls/all PE conditioners -> typed non-advancing readiness -> commit.
// PE force uses resetAmpParameterToTarget even dirty0; increment/steps survive
// the force, while actual upstream target setters still recompute increments.
// No audio block, recurrent/gain/ring advance, second gain snap or whole PE
// combo prepare/process is used. Old recurrent scratch is preserved unread:
// these core leaves overwrite all128 entries before use. Current conditioning
// and hidden arrays ARE read by cores and are finite-checked at used lengths.
// Opaque/dormant clean alignment/unused Lead tails are never scanned. Models
// remain a caller identity precondition; no RT model hashing. This readiness
// boundary is OWN acceptance, not exhaustive arbitrary-corruption detection.
// Compile -fno-fast-math -ffp-contract=off -fno-builtin-tanhf.
} // namespace reloaded::dsp::amps::mac
