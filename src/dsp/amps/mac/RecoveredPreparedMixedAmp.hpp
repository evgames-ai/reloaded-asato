#pragma once
#include "../RecoveredAutomatedAmpCombo.hpp"
#include "RecoveredMacStarOwner.hpp"
#include "RecoveredMacAmpRouting.hpp"
#include <cstddef>
#include <type_traits>

namespace reloaded::dsp::amps::mac {

// OWN prepared mixed profile, not a Mac object ABI, constructor or lifecycle.
// One owner per public ID: PE0..4/13..23, Mac5..12. All fields must be supplied
// explicitly. No implicit preparation, reset, selector choice or history clear.
// clean.alignment is dormant; Lead's internal alignment remains operational.
struct PreparedMixedAmpState {
    D30MonoState clean;
    LeadMonoState lead;
    StarOwnerState starOwner;
    StarCoreState starNeural;
    std::array<AmpParameterRamp,16> otherPublic;
    AmpParameterRamp leadMaster;
    D30Controls cleanControls;
    LeadControls leadControls;
    MacAmpRoutingState router;
};
struct PreparedMixedAmpWork {
    PreparedMixedAmpState staged;
    std::array<float,32> audio;
};
static_assert(std::is_trivially_copyable_v<PreparedMixedAmpState>
    &&std::is_standard_layout_v<PreparedMixedAmpState>
    &&sizeof(PreparedMixedAmpState)==33352&&alignof(PreparedMixedAmpState)==8);
static_assert(std::is_trivially_copyable_v<PreparedMixedAmpWork>
    &&sizeof(PreparedMixedAmpWork)==33480
    &&offsetof(PreparedMixedAmpWork,audio)==33352);

// Accepted, not changed. Real physical events only, serialized with processing.
// No normalization/snap/range rule is added to PE: finite descriptor-derived
// physical values are a caller precondition. Mac setter retains its own guards.
// PE node profile: public3 steps256, other public steps0; modes15/16=2,23=1,
// others0; LeadMaster mode0/steps96. No batch event transaction or polling.
bool setPreparedMixedAmpTarget(PreparedMixedAmpState&,AmpParameterId,
                              float physicalValue) noexcept;

// Exactly32 finite floats, in place. Requires live correctly typed State, Work,
// immutable correctly identified Star model and prepared finite-arithmetic
// neural/model state. Audio/State/Work/models must be mutually disjoint for all
// writable spans. Work is caller-owned, exclusive scratch; no full-state local
// stack copy. On false, caller State and audio are bitwise unchanged; Work is
// unspecified. No fallback, retry, lifecycle, queue, model override for PE or
// runtime profile selection. One mono transaction; two calls are not pair-atomic.
// All conditioning runs inactive; only selected bodies advance recurrence and
// audio gains. PE clean/Lead arithmetic is retained; Star body/owner/router use
// the frozen Mac leaves. Typed operational finite checks exclude metadata,
// dormant clean alignment and unused Lead tails. Not an exhaustive detector of
// arbitrary invalid states. Inherits FPCR; FPSR/errno/observer atomicity excluded.
// No heap/locks. Compile -fno-fast-math -ffp-contract=off -fno-builtin-tanhf.
bool processPreparedMixedAmpBlock32(float* inOut32,const StarModelData&,
    PreparedMixedAmpState&,PreparedMixedAmpWork&) noexcept;

} // namespace reloaded::dsp::amps::mac
