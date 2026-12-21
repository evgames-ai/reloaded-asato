#pragma once
#include "RecoveredMacLeadPreparedOwner.hpp"
#include "../../RecoveredRingDelay.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace reloaded::dsp::amps::mac {
// OWN Lead submixer state. Source R=I+7f8 is the WHOLE Amp3 dispatcher;
// L=I+17a8=R+fb0 is its Lead subobject. One128-float history is shared by the
// two copies of Lead input: delayedBranch chooses which copy passes through
// it. The three OUTER Amp3 model-alignment histories are not held here.
// Source R26b8/26bc/26c0/26c4 = delay/branch/writeIndex/history.
struct LeadPreparedMixerState {
    LeadPreparedOwnerState owner{};
    RingDelay128State alignment{};
    std::uint32_t delayedBranch=0;
    std::array<std::byte,4> opaque{}; // Define all bytes, no hidden padding.
};
static_assert(std::is_standard_layout_v<LeadPreparedMixerState>
    &&std::is_trivially_copyable_v<LeadPreparedMixerState>);
static_assert(sizeof(LeadPreparedMixerState)==22920
    &&offsetof(LeadPreparedMixerState,alignment)==22392
    &&offsetof(LeadPreparedMixerState,delayedBranch)==22912
    &&offsetof(LeadPreparedMixerState,opaque)==22916);

// Caller-preallocated transaction/audio workspace. No heap or borrowed input
// pointer is retained. Work may change on a rejected call. Every consumed
// Work byte is overwritten first; no Source constructor or cold seed inferred.
struct LeadPreparedMixerWork {
    LeadPreparedMixerState staged{};
    std::array<std::array<float,32>,2> branches{};
    std::array<float,32> mixed{};
};
static_assert(sizeof(LeadPreparedMixerWork)==23304
    &&offsetof(LeadPreparedMixerWork,branches)==22920
    &&offsetof(LeadPreparedMixerWork,mixed)==23176);

// Complete normal Lead numeric subprogram of965a16ab0f4..16ada64, with the
// already qualified body intervals reused. Input is the32-sample Lead branch
// AFTER the outer Amp3 alignment boundary. This function never advances the
// outer global rings/model fades or global public24/Owner control stage.
//
// Copies input twice; write-before-read RingDelay128 on delayedBranch0/1;
// current==0 runs Active0, then current is reread; current==1 runs Active1.
// Other signed current values run neither body, as the normal branch program.
// Under this exclusive OWN state and fixed bodies, neither body changes the
// selector. No foreign callback/thread mutation is admitted by this contract.
// Both fades always process, in order0 then1. Sum is PATH1+PATH0, without an
// initial+0 accumulation. Post-audio handoff checks old fade completion and
// requested0/1, regardless of pending; incoming fade is scheduled for1 and
// its body starts next block. External Lead output/polarity gains apply ONCE
// after this mix. Gain objects are shared with owner.controls.selector and
// the existing ActiveStates; there are no duplicate operational gains.
//
// Exactly32 float4-aligned samples. input==output or disjoint audio. Full
// owner/Work/four model spans are mutually disjoint and disjoint from audio;
// eight structural span/overflow checks happen before copying/reading. Live
// initialized objects/model references are caller preconditions. Guards:
// ring index<128, branch<2, finite input, both fades/external GainState fields,
// post-ring samples and the selected Active's qualified preflight. Any late
// body or incoming scheduling rejection preserves the entire state and both
// input/output; Work may contain a partial transaction. Timings are inspected
// only when incoming scheduling actually changes target.
//
// Model/active GRU state and finite intermediate arithmetic remain inherited
// caller preconditions; no full-model/history scan, repair or implicit reset.
// Unread history cells/models/unchosen body fields may contain NaN. No control
// poll or prepare, stereo/driver/Native admission, Original-runtime or whole
// Amp3/full-chain qualification. AppleARM64; no allocation, locks, FPCR change
// or FPSR/errno/observer-order claims. Compile no-fast-math/ffp-contract=off.
bool processPreparedLeadMixerBlock32(const float* input,float* output,
    LeadPreparedOwnerModels,LeadPreparedMixerState&,LeadPreparedMixerWork&) noexcept;
} // namespace reloaded::dsp::amps::mac
