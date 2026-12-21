#pragma once
#include "RecoveredPreparedMacAmpStereo.hpp"

namespace reloaded::dsp::amps::mac {
// OWN last-accepted RAW snapshot,not Source ABI/defaults/current controls.
// Explicit opaque3 defines all bytes; successes touch physical96+flag1 only.
struct PreparedMacAmpPairControlCache {
    PreparedMacAmpPhysical24 physical{};
    bool valid=false;
    std::array<std::byte,3> opaque{};
};
static_assert(std::is_standard_layout_v<PreparedMacAmpPairControlCache>&&std::is_trivially_copyable_v<PreparedMacAmpPairControlCache>
    &&sizeof(bool)==1&&sizeof(PreparedMacAmpPairControlCache)==100&&offsetof(PreparedMacAmpPairControlCache,valid)==96
    &&offsetof(PreparedMacAmpPairControlCache,opaque)==97);

// Pair staging: L mono lifecycle then R; first false stops; commit BOTH States
// and optional cache only after both succeed. Fresh takes physical24 only:
// no PE Lead slices/prepare. Warm has no cold seed,per qualified mono policy.
// Keep-targets NEVER reads/writes cache,even invalid flag/physical bytes.
// Fresh/batch accept96B requests and flag1,preserving opaque3. No audio tick.
bool applyFreshPreparedMacAmpPairLifecycle(const PreparedMacAmpPhysical24&,
    PreparedMacAmpModels,PreparedMacAmpStatePair&,PreparedMacAmpPairControlCache&,PreparedMacAmpStereoWork&) noexcept;
bool applyWarmPreparedMacAmpPairLifecycle(PreparedMacAmpModels,
    PreparedMacAmpStatePair&,PreparedMacAmpPairControlCache&,PreparedMacAmpStereoWork&) noexcept;
bool applyWarmPreparedMacAmpPairLifecycle(const PreparedMacAmpPhysical24&,
    PreparedMacAmpModels,PreparedMacAmpStatePair&,PreparedMacAmpPairControlCache&,PreparedMacAmpStereoWork&) noexcept;

// Cache coherence with State epoch is a caller obligation. Snapshot validates
// raw flagbyte==1 BEFORE consulting physical,then finite old/new requests.
// Compare float!=,preserving the established OWN snapshot policy: +/-0 emits
// NO setters but adopts new cache bits. Raw selector3->4 IS an event even when
// routing clamps both to2. Changed IDs0..23 apply L then R,once each; no tick,
// force or condition. Unchanged success is NOT readiness/recovery validation.
// Real direct events still use mono eventAPI,including duplicates; invalidate/
// reestablish snapshot cache after external mutations. No Source host policy
// or parameter/property/default inheritance is inferred.
bool setPreparedMacAmpPairSnapshot(const PreparedMacAmpPhysical24&,
    PreparedMacAmpModels,PreparedMacAmpStatePair&,PreparedMacAmpPairControlCache&,PreparedMacAmpStereoWork&) noexcept;

// Full-span overflow/alignment/disjoint guards on State,wholeWork,cache,all6
// models and optionalphysical24 BEFORE copies. physical=cache.physical rejects.
// Models inherit mono's mutual disjointness. Live initialized objects,valid
// references/finite model arithmetic remain caller preconditions. On false,
// all State/cache bytes stay; Work may contain partial progress. Lifecycle/
// snapshots preserve2048B designated audio scratch: stereo.audio256 plus each
// mono.audio128+branches384+LeadAudio.branches256+mixed128. Other staging changes.
// No allocation/locks/large automatic copies/FPCR write; Source stereo,whole
// graph atomicity,FPSR/errno/observer rollback and Native/app GO not qualified.
} // namespace reloaded::dsp::amps::mac
