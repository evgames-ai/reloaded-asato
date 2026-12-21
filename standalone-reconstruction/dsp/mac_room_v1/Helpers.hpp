#pragma once
#include "Room.hpp"

namespace reloaded::dsp::experimental::mac_room_v1 {
inline constexpr unsigned helperRingSize=16384,earlyTapCount=16;
struct PredelayState {
    std::uint32_t head,active;
    bool pending;
    std::array<std::uint32_t,2> delaySamples;
    std::array<PhysicalGain,2> gains;
    std::array<float,helperRingSize> history;
};
struct PredelayWork {std::array<RoomBlock,2> delayed;RoomBlock output;};
struct PredelayOwner {PredelayState state;PredelayWork work;};
struct EarlyState {
    std::array<std::array<float,earlyTapCount>,2> weights;
    std::array<std::array<std::int32_t,earlyTapCount>,2> readHeads;
    std::array<std::int32_t,2> writeHeads;
    std::array<std::array<float,helperRingSize>,2> history;
};
struct EarlyWork {std::array<RoomBlock,2> output;RoomBlock tapped;};
struct EarlyOwner {EarlyState state;EarlyWork work;};

// Actual selected-CF169eff0 graph: read+gain both old histories BEFORE input
// writes; evaluate pending after both clocks; write original input, wrap head,
// output FADD(tmp1,tmp0). Delay0 is not a passthrough. Explicit prepared OWN
// state only, not the original layout, constructor, public setter or reset.
// Buffers/State/Work disjoint, initialized, finite used values/results and
// qualified RN FP environment; head<16384,active0/1. No allocation/callback.
// False preserves caller audio; state/work may have advanced. Latch failure.
bool processPredelay32(float*,PredelayState&,PredelayWork&) noexcept;

// Actual selected-CF169f734 graph in the normal disjoint Main buffer domain:
// copy mono32 into BOTH histories first; then zero outputs and accumulate16
// ordered FMAs per channel, with the inclusive16384 head sentinel.
// All3 audio spans,State,Work must be disjoint. Source output/input-overlap
// branches are explicitly unsupported rather than approximated by snapshots.
// False preserves caller output, but history/heads/work may already advance.
bool processEarly32(const float*,float*,float*,EarlyState&,EarlyWork&) noexcept;

// Actual169ecb4 nonalias prepared-input domain only. factor=RN(F*.001f),
// readHead=16320-floor(RN(delay*factor)), with NO silent clamp/mask. Explicit
// safety admission rejects an out-of-range resulting head. Copies16 weights
// each, installs writeHead16384, clears both65536B histories. False preserves
// state; this is not Source constructor/default table or whole-Room prepare.
bool prepareEarly(EarlyState&,float sampleRate,
                  const std::array<float,16>& delaysLeft,const std::array<float,16>& weightsLeft,
                  const std::array<float,16>& delaysRight,const std::array<float,16>& weightsRight) noexcept;

// Install only OWN typed contexts. No Source/extracted addresses are accepted.
bool predelayProvider(void*,RoomBlock&) noexcept;
bool earlyProvider(void*,RoomBlock&,RoomBlock&,RoomBlock&) noexcept;
} // namespace reloaded::dsp::experimental::mac_room_v1
