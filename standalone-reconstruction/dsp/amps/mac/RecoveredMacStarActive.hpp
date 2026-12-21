#pragma once
#include "RecoveredMacStarCore.hpp"
#include "RecoveredMacMonoGain.hpp"

namespace reloaded::dsp::amps::mac {

// OWNED composition of prepared965a active model1,16aafe8..16ab0f4. This is a
// wiring proof over qualified leaves, NOT a new original-wrapper qualification.
// Caller supplies prepared semantic neural state, native CURRENT7, linear
// compensation, immutable model and both GainStates. No parameter owner,
// normalization, exp10f, ring, selector, automatic prepare/reset/target/snap.
// Exactly32 samples. Input/output may be identical or disjoint, float4 aligned;
// all other argument objects must be mutually disjoint and disjoint from audio.
// Own guards reject invalid pointers/alias, nonfinite input audio/controls/
// compensation/GainStates before any mutation. Model and neural state validity
// and finite results in the admitted finite domain are caller preconditions.
// Does not scan/reset the whole model/neural state. Inherits FPCR; no heap/locks.
// Compile no-fast-math/ffp-contract=off; leaf FMAs remain explicit.
// Changes only output, neural leaf state and the two gain leaf states.
bool processStarActiveBlock32(const float* input,float* output,
    const StarNativeControls& nativeCurrent,float compensationLinear,
    const StarModelData& model,StarCoreState& neural,
    GainState& outputGain,GainState& polarityGain) noexcept;

} // namespace reloaded::dsp::amps::mac
