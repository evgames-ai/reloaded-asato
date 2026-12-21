#pragma once
#include "../mac_cab_v1/Channel.hpp"
#include "../mac_cab_v1/IRUpdate.hpp"
#include <array>
#include <cstdint>

namespace reloaded::dsp::experimental::mac_room_initialization_v1 {
namespace cab = ::reloaded::dsp::experimental::mac_cab_v1;

// References to ONE existing initialized set of cached controls. These are
// physical values read by1776dac, not a public parameter/default descriptor.
// Source relative offsets per bank P are a8,1a8,1e8,1c8,1cc,1d0,264,278.
// In particular no mirrored pan cache, gain, FIR coefficients/history or IR
// owner is introduced. The stereo byte is the explicit output of this prepare.
struct ChannelBankPrepareControls {
    const float& affineCurrent;
    const float& phaseCurrent;
    const float& stereoCurrent;
    const float& stereoMinimum;
    const float& stereoMaximum;
    const float& stereoSkew;
    const float& panCurrent;
    std::uint8_t& stereoActive;
};
struct ChannelPrepareState {
    cab::ChannelState& channel;
    std::array<std::array<cab::IRState*,2>,cab::channelBanks> ir;
    std::array<ChannelBankPrepareControls,cab::channelBanks> controls;
};

// OWN mathematical providers only, never Source pointers/ABI or arbitrary
// host callbacks. They must implement the declared float32 exp10f/powf calls,
// return normally and preserve all owner/control/view storage and FP policy.
// true supplies a finite output; false is OWN unsupported. The power provider
// is invoked even when skew==1 and its result is subsequently unselected.
struct ChannelPrepareMath {
    bool (*exp10)(float,float&) noexcept=nullptr;
    bool (*power)(float,float,float&) noexcept=nullptr;
};
// macOS current-system implementation (__exp10f/powf). Other platforms return
// explicit unsupported through this provider; there is no approximate fallback.
ChannelPrepareMath systemChannelPrepareMath() noexcept;

// Semantic projection of the closed1776dac..1777678 normal-return body.
// Reuses existing ChannelState plus six distinct IRState owners. No Source
// layout casts, stock asset/default seed, cold/public binding or wholeRoom
// lifecycle is supplied. Parent qualifies the current-CF _bzero import and
// normal binding; under disjoint OWN storage its exact writes are zero fills.
//
// OWN domain: initialized accessible state/references, finite positive Fs,
// finite used scalar arithmetic, normal math providers, qualified RN FP
// environment, no concurrent writers. The six IR owners, ChannelState, stereo
// output bytes and administrative views/math must be mutually disjoint.
// Read-only scalar references may share immutable storage with each other,
// but cannot overlap any mutable owner/output or administrative object.
// Unused pan on a stereo branch is not required finite. Histories/work that
// will be zeroed and fields merely preserved are not scanned for finiteness.
//
// Correct semantic mapping per bank: sharedLevelPhase=P200, panLeft=P214,
// panRight=P228, preRight=P23c, merge=P250. SNAP-to-zero order is panLeft,
// panRight, merge, preRight, followed by the actual closed pan scheduler.
// All3 pan helper instruction graphs were independently matched. SNAP keeps
// an old target within epsilon; pan scheduling does not force current.
//
// IR reset clears micSwitchPending, NOT dirty; preserves coefficientsReady,
// coefficients, controls/caches/customForward/custom and all unrelated fields.
// It assigns loader timing48000/25, independently of Fs; clears histories/work
// and grid motion, and copies requestedMic to currentMic. Final selection
// preserves invalid requested values and delay heads/lags/transitionFlag;
// only the six128-float delay histories are cleared.
//
// Structural admission precedes all mutation. A later numeric/provider failure
// can leave earlier banks/IR owners changed: no rollback or implicit recovery;
// the composing graph must latch false. true is OWN completion, not an
// observed native bool return, live factory, fullCAB or full25 approval.
bool prepareChannel(const ChannelPrepareState&,float sampleRate,
                    const ChannelPrepareMath&) noexcept;
} // namespace reloaded::dsp::experimental::mac_room_initialization_v1
