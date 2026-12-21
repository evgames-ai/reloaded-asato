#pragma once
#include "../RecoveredAutomatedAmpCombo.hpp"
#include "RecoveredMacD30Owner.hpp"
#include "RecoveredMacStarOwner.hpp"
#include "RecoveredMacLeadPreparedMixer.hpp"
#include "RecoveredMacAmpRouting.hpp"

namespace reloaded::dsp::amps::mac {
struct PreparedMacAmpModels {
    const StarModelData& star;
    LeadPreparedOwnerModels lead;
}; // D30 uses the independently qualified macD30ModelData().

// A single public24 owner: D30.publicD30[0..4],Star.publicStar[5..12],
// otherPublic[id-13] for13..23. Lead.external[0] is the downstream Master96,
// not another public13. No PE Lead/controls/gains or second routing state.
struct PreparedMacAmpState {
    D30OwnerState d30Owner{};D30State d30Neural{};
    StarOwnerState starOwner{};StarCoreState starNeural{};
    LeadPreparedMixerState lead{};
    std::array<StarParameter64,11> otherPublic{};
    MacAmpRoutingState router{};
};
struct PreparedMacAmpWork {
    PreparedMacAmpState staged{};
    std::array<float,32> audio{};
    std::array<std::array<float,32>,3> branches{};
    LeadPreparedOwnerWork leadControl{};
    LeadPreparedMixerWork leadAudio{};
};
using PreparedMacAmpPhysical24=std::array<float,24>;
static_assert(std::is_standard_layout_v<PreparedMacAmpState>&&std::is_trivially_copyable_v<PreparedMacAmpState>);
static_assert(std::is_standard_layout_v<PreparedMacAmpWork>&&std::is_trivially_copyable_v<PreparedMacAmpWork>);

// Explicit physical event, including duplicates, without dispatch. IDs5..11
// retain existing Star setter bounds; no new clamp/property/preset conversion.
// Public13..23 have Source modes0,0,2,2,0,0,0,0,0,0,1 and steps0.
bool setPreparedMacAmpTarget(PreparedMacAmpState&,AmpParameterId,float) noexcept;

// Fresh OWN storage: zero D30/Star neural and the two Lead ActiveStates as an
// explicit OWN initialization policy, preserving owner metadata/opaque. Seed
// operational D30/Star/Lead/Router plus275B public13..23, then physical24 events.
// This does not execute the Source factory/default-loop/virtual helpers.
bool applyFreshPreparedMacAmpLifecycle(const PreparedMacAmpPhysical24&,
    PreparedMacAmpModels,PreparedMacAmpState&,PreparedMacAmpWork&) noexcept;

// Warm: no cold/default/NN storage seed. Optional physical24 setters precede
// numerical effects and may reject old values ignored by keep-targets presnap.
// Both clear all FOUR histories (3outer+1Lead), but preserve warm ring index,
// delay,branch and recurrent scratches/tails. Hidden/current active coefficients
// reset; features/targets regenerate. No dummy audio/warmup or final resnap.
bool applyWarmPreparedMacAmpLifecycle(PreparedMacAmpModels,
    PreparedMacAmpState&,PreparedMacAmpWork&) noexcept;
bool applyWarmPreparedMacAmpLifecycle(const PreparedMacAmpPhysical24&,
    PreparedMacAmpModels,PreparedMacAmpState&,PreparedMacAmpWork&) noexcept;

// Shared lifecycle order: D30prepare/presnap -> Starprepare/presnap ->
// Leadprepare -> Leadexternal presnap -> outerRouter snap(existingrequested)
// -> WHOLEpublic24 force -> D30downstream -> Stardownstream -> LeadOwnerforce.
// Internal48k only. All models have finite used coefficients/intermediates;
// their outputBias+0 requirements are inherited. No Source whole ctor/restore
// or runtime inheritance, stereo/driver/Native/app/fullchain qualification.

// Exactly32 finite float4-aligned in-place samples. Entirepublic24 poll, then
// downstreamD30/Star/Lead (all conditions even inactive), then3outer histories,
// ONE selected body,3fades,+0->0->1->2 sum and post-audio handoff. Lead body
// owns exactly one additional internal ring and applies its external gains once.
// Checked body/tail failures propagate to the transaction; no void callback
// can swallow a refusal. Readiness checks consume only active lengths; no full
// weights scan, unused scratch/tail scan, event dedup or repair.
bool processPreparedMacAmpBlock32(float*,PreparedMacAmpModels,
    PreparedMacAmpState&,PreparedMacAmpWork&) noexcept;

// Live initialized exclusive State/Work and readonly model/input references
// are caller preconditions. Full-span overflow/disjoint checks precede copies;
// all model spans and optional physical24/audio spans are mutually disjoint.
// Every false preserves ALL State/audio/readonly bytes; Work may contain partial
// staged progress. Work audio/branches are unused/preserved during lifecycle.
// Finite active NN arithmetic remains a precondition, not exhaustive validation.
// No allocation/locks/FPCR writes; no FPSR/errno/foreign observer-order claims.
// Compile no-fast-math,ffp-contract=off,no-builtin-tanhf/no-builtin-__exp10f.
} // namespace reloaded::dsp::amps::mac
