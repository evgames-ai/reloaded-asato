#pragma once
#include "../RecoveredAutomatedAmpCombo.hpp"
#include "RecoveredMacD30Owner.hpp"
#include "RecoveredMacStarOwner.hpp"
#include "RecoveredMacAmpRouting.hpp"
#include <cstddef>
#include <type_traits>

namespace reloaded::dsp::amps::mac {

// Explicit OWN prepared mixed profile: D30 Mac + Star Mac + existing Lead PE.
// Not Source ABI, ctor, whole prepare, stereo transaction or Native selection.
// Caller initializes every byte and supplies all prepared state. No implicit
// defaults, neural reset, gain snap, history clear or selector choice.
// Unique public owners: D30[0..4], Star[5..12], otherPublic[id-13] for13..23.
// Only the outer Router rings D30/Star; Lead retains its declared internal ring.
struct PreparedD30StarAmpState {
    D30OwnerState d30Owner;
    D30State d30Neural;
    StarOwnerState starOwner;
    StarCoreState starNeural;
    LeadMonoState lead;
    std::array<AmpParameterRamp,11> otherPublic;
    AmpParameterRamp leadMaster;
    LeadControls leadControls;
    MacAmpRoutingState router;
};
struct PreparedD30StarAmpWork {
    PreparedD30StarAmpState staged;
    std::array<float,32> audio;
};
static_assert(std::is_standard_layout_v<PreparedD30StarAmpState>
    &&std::is_trivially_copyable_v<PreparedD30StarAmpState>);
static_assert(std::is_standard_layout_v<PreparedD30StarAmpWork>
    &&std::is_trivially_copyable_v<PreparedD30StarAmpWork>
    &&offsetof(PreparedD30StarAmpWork,audio)==sizeof(PreparedD30StarAmpState)
    &&sizeof(PreparedD30StarAmpWork)==sizeof(PreparedD30StarAmpState)+128);

// One real descriptor-derived physical EVENT. No preset/ampLevel conversion,
// clamp/snapshot deduplication, phase dispatch or prepare readiness is implied.
// D30/Star retain their qualified setter guards. Other public modes15/16=2,
//23=1,others0; all11steps0. Lead Master96 is a separate downstream node.
// Accepted, not changed. On rejection State is unchanged. Serialize with audio.
bool setPreparedD30StarAmpTarget(PreparedD30StarAmpState&,AmpParameterId,
                                float physicalValue) noexcept;

// Exactly32 finite float4-aligned samples in place, internal48k only. Caller
// supplies a correctly identified immutable Star model and prepared valid
// finite-arithmetic model/neural states. D30 uses macD30ModelData(). State,
// Work and audio are disjoint from each other and all read-only model spans.
// Work is caller-owned exclusive scratch; no full-state automatic stack copy.
// On false State/audio are bitwise unchanged; Work is unspecified. No fallback.
//
// Entire public24 phase first, then D30 downstream, Star downstream, Lead96+
// controls+four PE conditioners, then Mac rings/body/fades/sum/selector tail.
// Conditioning runs inactive; only selected bodies consume recurrence/audio
// gains. Both Mac body rejection flags propagate to this outer transaction.
// Typed used-field guards preserve opaque metadata and unread Lead tails;
// not an exhaustive invalid-model detector. No new Original runtime oracle,
// whole Mac Lead, fresh/warm lifecycle, stereo/cache or Native qualification.
// Inherits FPCR; FPSR/errno/observer order/atomicity excluded. No heap/locks.
// Compile -fno-fast-math -ffp-contract=off -fno-builtin-tanhf.
bool processPreparedD30StarAmpBlock32(float* inOut32,const StarModelData&,
    PreparedD30StarAmpState&,PreparedD30StarAmpWork&) noexcept;

} // namespace reloaded::dsp::amps::mac
