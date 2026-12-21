#pragma once
#include "RecoveredMacStarParameter.hpp"
#include "RecoveredMacGainControls.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace reloaded::dsp::amps::mac {
// OWN semantic fields of normal selector16c3e40, not Source object ABI. The
// two Gain32 current values are NOT advanced here. All fields are explicitly
// caller initialized; zero defaults do not reconstruct cold/warm preparation.
struct LeadPathSelectorControl {
    std::array<GainTiming,2> timing{};
    std::array<GainState,2> fade{};
    std::int32_t requested=0,current=0;
    std::uint8_t pending=0;
    std::array<std::byte,3> opaque{};
};
static_assert(sizeof(LeadPathSelectorControl)==52
    &&offsetof(LeadPathSelectorControl,fade)==16
    &&offsetof(LeadPathSelectorControl,requested)==40
    &&offsetof(LeadPathSelectorControl,current)==44
    &&offsetof(LeadPathSelectorControl,pending)==48);

// Normal control graph: public24 (owned by the caller) -> externalLead13 ->
// Mono12 for each path -> Front8/Back4/Audio2. Audio indices0/1 are path0/1;
// index2 is the external Audio2. These67 nodes hold no Source callback pointer;
// opaque owner/descriptor bytes are never dereferenced. All callbacks exist
// logically. Indices are ordinal, not public knob names inferred from the PE.
struct LeadOwnerControlState {
    std::array<StarParameter64,13> external{};
    std::array<std::array<StarParameter64,12>,2> mono{};
    std::array<std::array<StarParameter64,8>,2> front{};
    std::array<std::array<StarParameter64,4>,2> back{};
    std::array<std::array<StarParameter64,2>,3> audio{};
    LeadPathSelectorControl selector{};
    std::array<std::byte,4> opaqueTail{}; // Define all OWN bytes, no padding.
};
static_assert(std::is_standard_layout_v<LeadOwnerControlState>
    &&std::is_trivially_copyable_v<LeadOwnerControlState>);
static_assert(sizeof(LeadOwnerControlState)==4344
    &&offsetof(LeadOwnerControlState,mono)==832
    &&offsetof(LeadOwnerControlState,front)==2368
    &&offsetof(LeadOwnerControlState,back)==3392
    &&offsetof(LeadOwnerControlState,audio)==3904
    &&offsetof(LeadOwnerControlState,selector)==4288
    &&offsetof(LeadOwnerControlState,opaqueTail)==4340);

// Effects of normal public callbacks13..22 after any external property/unit
// conversion. Source context P=I+1f8; targets E[0,1,5,6,7,8,9,10,11,12].
// This schedules one external target; never ticks the global public24, E13,
// a Mono or audio. It does not expose a new public LeadVolume or selector.
bool forwardLeadPublicCurrent(unsigned publicId13to22,float current,
    LeadOwnerControlState&) noexcept;

// Normal E0..12 callbacks: paired Mono targets (path0 before path1); E3 first
// FCVTAS signed32 then runs selector scheduling; E6 also schedules external
// Audio0 to FRINTA(current)>0 ? -2 : -5; E7 applies the exact3-point taper.
// Resolves the selector's OLD pending before comparing the new requested bit.
// A duplicate E3 callback can therefore commit current/reactivate a gain.
// Scheduling changes target/remaining only, retaining gain-current/timing.
// No fade audio, path commit after rendering, ring/history/prepare is ported.
bool deliverLeadExternalCurrent(unsigned slot0to12,float current,
    LeadOwnerControlState&) noexcept;

// Normal Mono0 and Mono1 callbacks are separately verified byte-identical.
// Slots0..11 -> B1,B0,B3,F7,F6,F5,F4,F3,F2,F1,(F0 thenB2),Audio0.
// These are target setters only, including both ordered deliveries of slot10.
bool deliverLeadMonoCurrent(unsigned path0or1,unsigned slot0to11,float current,
    LeadOwnerControlState&) noexcept;

// One control-stage tick, separate from a Source whole-owner transaction.
// E13 advances/emits ordinal0..12; Mono12 advances/emits0..11 for the explicit
// path. A dirty duplicate retains shared-node restart/increment semantics.
// Force dispatches every node including clean ones, without downstream ticks.
bool advanceLeadExternal13(LeadOwnerControlState&) noexcept;
bool forceLeadExternal13(LeadOwnerControlState&) noexcept;
bool advanceLeadMono12(unsigned path0or1,LeadOwnerControlState&) noexcept;
bool forceLeadMono12(unsigned path0or1,LeadOwnerControlState&) noexcept;

// Live initialized exclusive OWN storage required. Guards reject invalid
// indices, nonfinite delivered current and fields/intermediates required by
// the qualified target/tick/gain leaves. Every rejection preserves ALL4344B.
// Unread node fields and selector timing/current need not be finite. No range
// clamp, imposed mode/steps profile or inferred final prepare values. Source
// cold E0steps96 is not duplicated into public24 or either Mono.
// No inner Front/Back delivery/conditioning, Audio2 polling or full owner/
// lifecycle, Native/app admission or Original-runtime qualification here.
// Apple ARM64; inherits FPCR. No FPSR/errno/observer-order claim; no allocation.
} // namespace reloaded::dsp::amps::mac
