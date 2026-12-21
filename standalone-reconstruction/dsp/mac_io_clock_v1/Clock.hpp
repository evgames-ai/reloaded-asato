#pragma once
#include "../mac_room_initialization_v1/BasePrepare.hpp"

namespace reloaded::dsp::experimental::mac_io_clock_v1 {
// ONE existing Base owner, not a second gain/clock state or Source ABI cast.
// preserved[0..4] are current,target,increment,lower,upper raw binary32 words.
// timeValue/samples/sampleRate are NEVER consumed or changed by these steps.
using ClockRecord =
    ::reloaded::dsp::experimental::mac_room_initialization_v1::BaseSmoothingRecord;
inline constexpr unsigned clockBlockSize=32;

// Selected finite OWN projection of the input/output clock loops and their
// common post32 completion. Exactly32 floats, in place. Every sample advances
// next=FMAXNM(lower,FMINNM(FADD(increment,current),upper)), stores current FIRST,
// then multiplies this sample by next. No current-first envelope, epsilon,
// physicalGain, unity/zero bypass, count decrement or increment derivation.
// ARM64 NM/signed-zero and inherited qualified RN/FPCR semantics are retained.
// Finite lower>upper is NOT clamped/repaired or rejected: use that exact graph.
//
// After32, compare a fresh increment with0. If nonzero, predict ONE further
// clamped step without storing it or rendering a33rd sample. Only when it
// compares equal to current, snapshot target BITS and copy them to current,
// lower,upper, then store positive-zero increment. Otherwise keep sample32's
// state. Target is not loaded/validated on other branches; this terminal copy
// permits arbitrary payloads, including signed zero/NaN/Inf, without FP math.
// A later invocation must independently admit its reached arithmetic values.
//
// OWN domain: accessible initialized aligned32-float span and live ClockRecord,
// disjoint WHOLE record/audio storage, no concurrent mutation, qualified ARM64
// RN environment. These are semantic owners, not native layout/lifecycle or
// public/default/setter/host/outer-scale proof. Pointer checks do not prove VM
// validity. Shape failure precedes all mutation; numeric checks are staged.
// Each reached current/increment/bound and arithmetic intermediate must be
// finite. Current commits BEFORE this sample's input admission/arithmetic.
// Later false retains prior audio/current writes (including the failed audio
// sample's already-advanced current); the failed audio result is not stored.
// Post32 failure retains all32 rendered samples. No whole-block rollback,
// FP-status/trap equivalence, implicit retry or Source validation/return claim.
bool multiplyClock32(float* samples,ClockRecord&) noexcept;

// SAME clock/order/completion, but sample=FMADD(next,savedInput,oldProcessed)
// with ONE fused rounding. processed and savedInput each contain32 accessible
// floats and must be mutually disjoint and disjoint from the WHOLE record;
// exact/partial input-output alias is explicitly unsupported, not approximated
// by a hidden snapshot. savedInput is never written. The failure-prefix policy
// above applies; no temporary audio/output rollback buffer is introduced.
bool mixClock32(float* processed,const float* savedInput,ClockRecord&) noexcept;
} // namespace reloaded::dsp::experimental::mac_io_clock_v1
