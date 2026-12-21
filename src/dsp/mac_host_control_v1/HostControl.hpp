#pragma once
#include "../mac_io_clock_v1/Clock.hpp"
#include <array>
#include <span>

namespace reloaded::dsp::experimental::mac_host_control_v1 {
using ClockRecord = ::reloaded::dsp::experimental::mac_io_clock_v1::ClockRecord;
using ClockRanges = std::array<std::span<ClockRecord>,3>;

// The selected inline setter in1643524's THREE range loops. Same owning32B
// Base record as the P95 audio clocks; this does not create another envelope.
// Force tests bit0 ONLY. It copies finite target bits into current/target/
// lower/upper and clears increment to+0, without reading time/N/Fs/old prefix.
// Ordinary equal oldTarget skips ALL other record loads/writes (FP equality,
// including +/-0). Otherwise clamp/store N=FMAXNM(N,1). N==1 or current==T
// snaps. The remaining path stores FSUB/FDIV increment, target and directional
// bounds, then predicts one FADD/FMINNM/FMAXNM step WITHOUT advancing current.
// Snap on stalled prediction ONLY when increment!=0. Rounded +/-0 increment
// keeps that target/bounds/increment, including finite inverted bounds.
// timeValue/Fs never participate. N is not decremented or inferred from time.
//
// OWN support: accessible initialized/aligned record, qualified ARM64 RN/FPCR,
// no concurrent access. Only reached FP comparisons/arithmetic must be finite;
// unused raw metadata/prefix payloads are preserved. Unsupported numeric paths
// return false retaining earlier stores (N, then increment/target/bounds).
// This is OWN admission, not Source validation, return or FP-status behavior.
bool retargetClockRecord(ClockRecord&,float target,std::uint32_t force) noexcept;

// LIVE semantic fields, never Source ABI casts or cached public parameter
// mirrors. controlMode is H+c=I+74, DISTINCT from Base's mode I+2c. flags are
// H+10/+11/+12, mix H+b8, outputFactor H+bc, savedInputFactor H+c0. Names do
// not assert public UI meanings. ranges is the EXACT existing Base.records
// array, ordered saved-input mix/output/input (H58/70/88 = Ic0/d8/f0).
struct HostTargetState {
    std::uint32_t& controlMode;
    std::uint8_t& flag10;
    std::uint8_t& flag11;
    std::uint8_t& flag12;
    float& mix;
    float& outputFactor;
    float& savedInputFactor;
    ClockRanges& ranges;
};
struct HostMap {
    void* context=nullptr;
    // Optional OWN provider for a reached +30 call. Consume returned S0 via
    // result; it is NOT a void notification or necessarily a pure mapping.
    // false is OWN unsupported. It is not a Source callback boolean return.
    bool (*invoke)(void*,float argument,float& result,HostTargetState&) noexcept=nullptr;
};
struct HostTargetProviders {
    HostMap savedInput;
    HostMap output;
    void* probeContext=nullptr;
    // OWN provider for fresh[H.vptr+20]. Required only when both reached
    // flag10/flag12 bit0 are clear. Actual W0 zero/nonzero is a separate out
    // parameter; false is OWN unsupported, NOT the actual probe result.
    bool (*probe)(void*,std::uint32_t& result,HostTargetState&) noexcept=nullptr;
};

// Selected ordinary target-derivation graph1643524. Acquire flag11 ONCE before
// callbacks, preserve its bit0; freshly load fields AFTER each reached call.
// Optional maps consume actual result and fresh factors; modes0/1/2/other are
// distinct (no enum clamp/nonzero-as-bool). Acquire flag10, then only if clear
// flag12, then only if clear invoke probe. Override reloads controlMode after
// calls. Derive ALL three targets before any empty-range check. Finally run
// the exact inline setters on the SAME Base records, mix->output->input.
//
// Providers may mutate live fields and replace range views before these are
// consumed. They must preserve reference/administrative/provider identities,
// normal return, valid object lifetimes and qualified FP environment. Context
// lifetime/extent and VM accessibility are caller premises. No async/reentry.
// Core fields, state/providers/range descriptors and complete nonempty ranges
// must be mutually disjoint. Core shape is checked before calls; fresh range
// shape is checked after them, before record writes. Earlier callback effects
// and earlier record/range writes survive false. No transactional rollback.
// Not Native ctor/default/public/lifecycle/current-vtable/callback binding,
// configuration/mode resource allocation, wrapper/SDK/scale or renderer proof.
bool forceHostTargets(HostTargetState&,const HostTargetProviders&,
                      std::uint32_t force) noexcept;
} // namespace reloaded::dsp::experimental::mac_host_control_v1
