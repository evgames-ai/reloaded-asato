#pragma once
#include "../mac_room_v1/Helpers.hpp"
#include <array>
#include <cstdint>

namespace reloaded::dsp::experimental::mac_room_prepare_v1 {

// Semantic OWN view, not Source layout/ABI or a constructor/default policy.
// All three referenced states and this descriptor must be live, initialized,
// disjoint and exclusively owned during a call. They may be members of a
// larger owner. Reference lifetimes remain the caller's responsibility.
//
// Source B=I+1cf28; F=B+12006c; H=B+1201ac. The process-only v89 owner lacks
// H's preparation/control/cache fields, hence the explicit fields below.
struct FDNPrepareState {
    ::reloaded::dsp::experimental::mac_room_v1::RoomNetworkState& network;
    ::reloaded::dsp::experimental::mac_room_v1::PredelayState& predelay;
    ::reloaded::dsp::experimental::mac_room_v1::EarlyState& early;
    float sampleRate;                         // H+0, not a native default.
    float decayParameter;                     // H+8, always written by decay.
    std::uint8_t decayInhibit;                 // H+10, nonzero skips calculation.
    std::array<float,8> gainCache;              // H+b8, before epsilon comparison.
    std::array<float,8> delayMilliseconds;      // H+d8 = F+218, supplied inputs.
};

// H+4/H+c/H+14 ALREADY belong to network.depth/network.spread/
// network.dampingBlend. In particular H+14 is not a separate counter: the
// caller's WZR32 store means dampingBlend=+0. Do not duplicate these fields.

// The existing network.damping[j].sampleRate member is the Source F+28*j
// scale field in THESE entry points. The old member name does not establish
// units or mean this is H's sample rate; the process kernel never reads it.
// No automatic reciprocal-Fs, delay table,96/64 data or public mapping is set.
//
// Exact selected-CF coefficient groups177fc5c and177ff64. They overwrite only
// firstA1/B0/B1 and secondA1/B0/B1 respectively; histories are preserved.
// Arithmetic uses separate binary32 boundaries and explicit fused operations.
// ARM64 RN/qualified FP environment and conforming system-math binding are
// required. These are OWN calls to __exp10f/powf/tanf, never Source addresses.
bool prepareFirstGroup(FDNPrepareState&,float value,float gainParameter) noexcept;
bool prepareSecondGroup(FDNPrepareState&,float value,float gainParameter) noexcept;

// Actual178026c: write decayParameter first; a nonzero inhibit then returns
// without using Fs/tables/targets. On the calculation path, every gainCache[j]
// is stored BEFORE epsilon checking. Changed targets are stored BEFORE timing
// is loaded; current remains untouched. Damping blend/inhibit are preserved.
bool prepareDecay(FDNPrepareState&,float value) noexcept;

// Only caller177544c/5450/545c: clear inhibit and dampingBlend bits to+0,
// then invoke178026c. Does not silently perform the preceding ordinary call.
bool forceDecay(FDNPrepareState&,float value) noexcept;

// Actual1780734 through RET17809f0 ONLY. Clears predelay/early histories,
// four diffuser rings, FDN large ring, and both modulated writeIndex+ring
// regions; preserves all other heads, coefficients, controls and phase.
// Zeroes three damping histories/stage, snaps from gainCache with epsilon,
// installs literal48000 in8 decay timingFs and+0 in8 remaining fields.
// Timing milliseconds, sampleRate/scale fields and gainCache are preserved.
// RoomWork.tapped/feedback are NOT covered by any observed clear.
bool resetFDN(FDNPrepareState&) noexcept;

// false means unsupported OWN storage/finite-intermediate domain. No Source
// validation behavior is inferred. Storage checks precede writes; numeric
// checks are staged. Later failure can leave parameter/cache/earlier stages/target
// advanced. Caller must latch it; no whole-owner rollback or prepare release.
} // namespace reloaded::dsp::experimental::mac_room_prepare_v1
