#pragma once
#include "RecoveredTapeDelay.hpp"

namespace reloaded::dsp::timefx::tape {
struct TapeControlParameter {
    std::uint32_t type;
    float defaultValue,minimum,maximum,skew;
    std::uint32_t opaque14;
    std::uint64_t callback,owner;
    float target;
    std::uint32_t flags;
    std::uint32_t blocks,remaining;
    float step,current;
};
static_assert(sizeof(TapeControlParameter)==64);
void setTapeControlTarget(TapeControlParameter&,float) noexcept;
bool advanceTapeControl(TapeControlParameter&,bool force=false) noexcept;

struct TapeDriveTargets {float inputDb,outputDb,compensationDb;};
struct TapeToneTargets {float trebleDb,trebleFrequency,bassDb,bassFrequency,midDb,midFrequency;};
std::array<float,2> recoveredTapeMixTargets(float mix) noexcept;
TapeDriveTargets recoveredTapeDriveTargets(float normalized) noexcept;
TapeToneTargets recoveredTapeToneTargets(float treble,float bass) noexcept;
float recoveredTapeFeedbackPercent(float normalized) noexcept;
float recoveredTapeModulationLevel(float normalized) noexcept;
float recoveredTapeTimeShape(float milliseconds) noexcept;
// Supplied Mac scalar arithmetic only; no native descriptor/delivery binding.
float recoveredMacTapeHeadTargetMilliseconds(float time,float width,float ratio,float d) noexcept;
// Supplied Mac sync scalars only; no native table/tempo producer qualification.
float recoveredMacTapeSyncTimeMilliseconds(float ratio,float tempo) noexcept;

// Original source callbacks61b160..61b5f0 and61b730 on the full0x31b0
// controller object. For forensic comparison and explicit adapters only;
// native code must not execute its recovered callback/owner address fields.
// Indices0..11 and13; tap12 requires a separate timestamp input.
bool applyRecoveredTapeControllerCallback(void* fullController,unsigned index,float value) noexcept;
void initializeRecoveredTapeProfileTables(void* fullController) noexcept;
}
