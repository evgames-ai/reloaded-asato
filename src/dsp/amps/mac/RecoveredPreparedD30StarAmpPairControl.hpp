#pragma once
#include "RecoveredPreparedD30StarAmpLifecycle.hpp"
#include "RecoveredPreparedD30StarAmpStereo.hpp"

namespace reloaded::dsp::amps::mac {
using PreparedD30StarAmpStatePair=std::array<PreparedD30StarAmpState,2>;
using PreparedD30StarAmpLeadPair=std::array<PreparedD30StarAmpLeadSlice,2>;

// OWN last-accepted RAW request cache, not Source defaults/current values/ABI.
// Caller initializes every byte. Commits touch physical96B and valid1B only;
// the three trailing padding bytes survive both successes and rejections.
struct PreparedD30StarAmpPairControlCache {
    PreparedD30StarAmpPhysical24 physical{};
    bool valid=false;
};
static_assert(sizeof(bool)==1&&sizeof(PreparedD30StarAmpPairControlCache)==100
    &&alignof(PreparedD30StarAmpPairControlCache)==4
    &&std::is_standard_layout_v<PreparedD30StarAmpPairControlCache>
    &&std::is_trivially_copyable_v<PreparedD30StarAmpPairControlCache>);

// OWN paired policy over qualified mono lifecycle/setter helpers. State67424B
// and Work135360B must be preallocated/exclusive/off-stack. Writable pair,
// whole Work and cache must be disjoint from one another and all RO inputs/
// six models; physical=cache.physical is rejected. RO inputs may coincide.
// Live types/alignment/accessibility, immutable correct models and their
// prepared arithmetic domain remain caller preconditions, not span guarantees.
//
// Stage L then R, commit BOTH States/cache only after both accept. Any false
// preserves caller pair/cache bytes; Work candidates are unspecified. Neither
// external256B nor two mono128B audio scratches are read/written (512B total).
// No DSP tick/heap/locks/FPCR write, large automatic copy, fallback, Source
// lifecycle inference, graph rollback or concurrent hardware publication.
// FPSR/errno/observer rollback and Source stereo semantics remain excluded.
// Explicit physical24 must be finite, with all downstream leaf guards intact.
// RAW selector23 is NOT narrowed to[0,2] or normalized here: qualified Router
// clamps/floors only on later force/tick. Finite extremes can still reject
// target-current overflow. This does not claim Source UI/preset domain parity.
bool applyFreshPreparedD30StarAmpPairLifecycle(const PreparedD30StarAmpLeadPair&,
    const PreparedD30StarAmpPhysical24&,const StarModelData&,
    PreparedD30StarAmpStatePair&,PreparedD30StarAmpPairControlCache&,
    PreparedD30StarAmpStereoWork&) noexcept;
bool applyWarmPreparedD30StarAmpPairLifecycle(const StarModelData&,
    PreparedD30StarAmpStatePair&,PreparedD30StarAmpPairControlCache&,
    PreparedD30StarAmpStereoWork&) noexcept;
bool applyWarmPreparedD30StarAmpPairLifecycle(const PreparedD30StarAmpPhysical24&,
    const StarModelData&,PreparedD30StarAmpStatePair&,
    PreparedD30StarAmpPairControlCache&,PreparedD30StarAmpStereoWork&) noexcept;

// Keep-targets never reads cache flag/physical and preserves all100B, including
// invalid contents. Fresh/batch establish flag1 after two successes. Snapshot
// byte-checks flag==1 after preflight, before consulting cached physical data;
// this is an OWN defensive guard, not a Source bool representation claim.
//
// Snapshot requires cache coherence with this State epoch. Compare float!= to
// last accepted RAW snapshot: changed IDs0..23 to L, then to R, once each. No
// force/tick/condition/lifecycle. Same clamped route is NOT a dedup key (3->4
// is a real event); +/-0 emit no setters but accepted cache adopts new bits.
// Unchanged success is not readiness/recovery validation. External target
// mutation requires caller invalidation/re-establishment. Rejection does not
// enter cache. No preset conversion or Native/runtime selection is inferred.
bool setPreparedD30StarAmpPairSnapshot(const PreparedD30StarAmpPhysical24&,
    const StarModelData&,PreparedD30StarAmpStatePair&,
    PreparedD30StarAmpPairControlCache&,PreparedD30StarAmpStereoWork&) noexcept;

// C++17; compile -fno-fast-math -ffp-contract=off -fno-builtin-tanhf.
} // namespace reloaded::dsp::amps::mac
