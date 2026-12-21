#pragma once
#include "RecoveredLateNetworkA.hpp"
#include "RecoveredLateNetworkB.hpp"

namespace reloaded::dsp::timefx::late {
// The original constructors put the ring samples inside each processor.
// B's first sample is at +0x244, overlapping the tail padding of our numeric
// state projection; raw storage keeps that original layout intact.
struct alignas(8) LateNetworkAStorage {std::array<std::uint8_t,0x32e68> bytes;};
struct alignas(8) LateNetworkBStorage {std::array<std::uint8_t,0x2cff8> bytes;};
LateNetworkAState& lateNetworkAState(LateNetworkAStorage&) noexcept;
LateNetworkBState& lateNetworkBState(LateNetworkBStorage&) noexcept;
void bindLateNetworkAStorage(LateNetworkAStorage&) noexcept;
void bindLateNetworkBStorage(LateNetworkBStorage&) noexcept;

// Original constructor profiles 0x140625be0 and 0x142189dc0, on fresh zeroed
// storage. All memory is owned by the caller; construction/reset allocate none.
void initializeLateNetworkA(LateNetworkAStorage&) noexcept;
void initializeLateNetworkB(LateNetworkBStorage&) noexcept;
// Source reset entries 0x140625e90 and 0x142189b70. Ring bindings must be valid.
void resetLateNetworkA(LateNetworkAState&) noexcept;
// Clear the rings, modulation, and filter histories while retaining the prepared filter sections.
void resetLateNetworkAHistory(LateNetworkAState&) noexcept;
void resetLateNetworkB(LateNetworkBState&) noexcept;
} // namespace reloaded::dsp::timefx::late
