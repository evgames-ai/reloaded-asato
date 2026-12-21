#pragma once
#include "RecoveredPreparedD30StarAmp.hpp"

namespace reloaded::dsp::amps::mac {

// Read-only OWN prepared LeadPE input. Not a second live processing owner or
// Source ABI. Caller supplies this off the audio stack; no Lead prepare inside.
struct PreparedD30StarAmpLeadSlice {
    LeadMonoState lead;
    std::array<AmpParameterRamp,11> otherPublic; // IDs13..23
    AmpParameterRamp leadMaster;
    LeadControls leadControls;
};
using PreparedD30StarAmpPhysical24=std::array<float,24>;
static_assert(std::is_standard_layout_v<PreparedD30StarAmpLeadSlice>
    &&std::is_trivially_copyable_v<PreparedD30StarAmpLeadSlice>);

// OWN explicit numerical lifecycle composition, internal48k only. Caller
// supplies initialized live exclusive objects, correct immutable Star model
// and valid model/neural arithmetic. LeadPE clocks must already be48k; no
// implicit PE retiming. Physical24 is descriptor-derived EVENT input, not a
// preset mapper, normalized snapshot/cache or source-default loader.
// Writable State/Work must be disjoint from each other and all read-only
// models, physical24 and optional slice spans before stores. Work.staged is
// the only whole-State copy; Work.audio is never read or written. On false,
// caller State and read-only inputs/models are bytewise unchanged. Prior
// accepted caller events remain. Work.staged is unspecified. No fallback.
// Warm batch applies complete owner setters BEFORE the effects. It can reject
// old nonfinite gain currents/Fs that keep-targets can overwrite in presnap;
// these overloads do not promise the same admission domain or increment bytes.

// Fresh unselected OWN storage only: copy Lead slice, zero D30/Star neural
// storage as explicit OWN policy (not a whole Source cold claim), seed their
// operational owners and Router, preserving owner metadata/opaque/padding.
bool applyFreshPreparedD30StarAmpLifecycle(const PreparedD30StarAmpLeadSlice&,
    const PreparedD30StarAmpPhysical24&,const StarModelData&,
    PreparedD30StarAmpState&,PreparedD30StarAmpWork&) noexcept;

// Warm numerical reprepare: no cold seeds, default loads, neural scratch clear
// or LeadPE prepare. D30/Star hidden48 and current conditioning reset through
// their bounded effects; all128 recurrent float words(512B) survive bitwise.
// Lead recurrence,
// current conditioning, scratch and internal ring/history survive. Router
// prepare snap CLEARS ALL THREE OUTER HISTORIES, also warm; it preserves delay,
// index and pending until the subsequent selector force. Targets regenerate.
bool applyWarmPreparedD30StarAmpLifecycle(const StarModelData&,
    PreparedD30StarAmpState&,PreparedD30StarAmpWork&) noexcept;
bool applyWarmPreparedD30StarAmpLifecycle(const PreparedD30StarAmpPhysical24&,
    const StarModelData&,PreparedD30StarAmpState&,PreparedD30StarAmpWork&) noexcept;

// Shared order: optional physical24 setters(no dispatch) -> D30 prepare(oldRaw4)
// + gain presnap(oldAudio) -> Star prepare(oldRaw7)+gain presnap(oldAudio) ->
// Router snap(old requested) -> entire public24 force -> D30 Mono/inner+condition/
// audio forces -> Star Mono/inner+condition/audio forces -> Lead96 force,
// controls and four PE conditioners -> non-advancing readiness -> commit.
// No second gain snap, dummy audio tick, Source slots4/5/restore inference,
// whole ctor/prepare, stereo transaction or Native selection. Forces preserve
// their own increments; dispatched setters may recompute destination increments.
// Used-length readiness ignores metadata, unused Lead tails and overwritten
// old recurrent scratch. Not every poison admitted by one isolated effect is
// admitted by this composition. No heap/locks/FPCR write; FPSR/errno/observer
// order/rollback excluded. Compile no-fast-math,ffp-contract=off,no-builtin-tanhf.
} // namespace reloaded::dsp::amps::mac
