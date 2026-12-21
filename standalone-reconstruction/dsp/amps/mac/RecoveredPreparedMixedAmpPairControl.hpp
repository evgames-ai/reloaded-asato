#pragma once
#include "RecoveredPreparedMixedAmpLifecycle.hpp"
#include "RecoveredPreparedMixedAmpStereo.hpp"

namespace reloaded::dsp::amps::mac {

using PreparedMixedAmpStatePair=std::array<PreparedMixedAmpState,2>;
using PreparedMixedAmpPePair=std::array<PreparedMixedAmpPeSlice,2>;

// OWN accepted-request cache, not Source defaults, model/current values or ABI.
// The caller owns/initializes all object bytes. Invalid cache contents are not
// an admitted physical snapshot. Padding is preserved by field-only commits.
struct PreparedMixedAmpPairControlCache {
    PreparedMixedAmpPhysical24 physical{};
    bool valid=false;
};
static_assert(std::is_standard_layout_v<PreparedMixedAmpPairControlCache>
    &&std::is_trivially_copyable_v<PreparedMixedAmpPairControlCache>
    &&sizeof(PreparedMixedAmpPairControlCache)==100
    &&alignof(PreparedMixedAmpPairControlCache)==4);

// OWN paired control/lifecycle transaction over the frozen mono helpers.
// Work133,920B and State66,704B live OFF-STACK, exclusively owned by the caller.
// All objects must be live/initialized/aligned; models have their existing
// immutable identity/finite-arithmetic preconditions. Span checks do not prove
// VM validity, object lifetime, arbitrary-corruption readiness or Source ABI.
// States/whole Work/cache are mutually disjoint and disjoint from all inputs
// and six RO models. Input over cache (even physical=cache.physical) rejects.
// RO inputs may overlap each other. No pointer/ownership is retained.
//
// Stage L then R and commit both States/cache only after both mono calls accept.
// Any false preserves all caller State/cache bytes; Work staging unspecified.
// Work.audio and BOTH Work.mono[*].audio are NEVER read/written. No audio,
// lifecycle inference, physical default/normalization/snap/profile choice, heap,
// locks, FPCR writes, large stack copy or concurrent publication guarantee.
// FPSR/errno/observer/whole-graph rollback and original stereo semantics excluded.
// Explicit physical arrays must be finite, selector23 in[0,2] (OWN narrowing;
// the frozen router clamp is unchanged). All other leaf guards remain intact.

bool applyFreshPreparedMixedAmpPairLifecycle(const PreparedMixedAmpPePair&,
    const PreparedMixedAmpPhysical24&,const StarModelData&,
    PreparedMixedAmpStatePair&,PreparedMixedAmpPairControlCache&,
    PreparedMixedAmpStereoWork&) noexcept;

// Keep-targets preserves cache bytewise, including invalid. No physical values
// are inferred. Fresh/batch establish a valid cache from explicit accepted data.
bool applyWarmPreparedMixedAmpPairLifecycle(const StarModelData&,
    PreparedMixedAmpStatePair&,PreparedMixedAmpPairControlCache&,
    PreparedMixedAmpStereoWork&) noexcept;
bool applyWarmPreparedMixedAmpPairLifecycle(const PreparedMixedAmpPhysical24&,
    const StarModelData&,PreparedMixedAmpStatePair&,
    PreparedMixedAmpPairControlCache&,PreparedMixedAmpStereoWork&) noexcept;

// Ordinary snapshot requires a valid cache coherent with this State epoch.
// External target mutation requires caller invalidation/re-establishment.
// Compare float!= against the last ACCEPTED snapshot: changed IDs0..23 to L,
// then changed IDs0..23 to R, once each. Never lifecycle/force/tick/condition.
// +/-0 compare equal: no events or State changes, but accepted cache keeps the
// new bits. Unchanged success is not readiness/recovery validation. A rejected
// snapshot does not enter the cache and can be retried. Inherits caller FPCR.
bool setPreparedMixedAmpPairSnapshot(const PreparedMixedAmpPhysical24&,
    const StarModelData&,PreparedMixedAmpStatePair&,
    PreparedMixedAmpPairControlCache&,PreparedMixedAmpStereoWork&) noexcept;

// C++17; frozen numeric dependencies require -fno-fast-math -ffp-contract=off
// -fno-builtin-tanhf. This helper never selects a Native/runtime profile.
} // namespace reloaded::dsp::amps::mac
