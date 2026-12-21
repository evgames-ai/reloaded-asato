#pragma once
#include "RecoveredMacD30Core.hpp"
#include "RecoveredMacMonoGain.hpp"

namespace reloaded::dsp::amps::mac {

// Explicit prepared linear fields loaded by model0 at R+518, R+4d0, R+268.
// Values are supplied by the caller; this does not infer source construction,
// compensation mapping, constants, defaults or public-control binding.
struct D30ActiveLevels {
    float inputLinear;
    float compensationLinear;
    float outputLinear;
};

// OWN typed composition of retained prepared965a16aaef4..16aafdc:
// input scale -> Mac D30 conditioner/core -> compensation -> output scale ->
// Mac output gain -> Mac polarity gain. No ring, selector or model fade.
// Exactly32 samples; input==output or disjoint float4-aligned audio is allowed.
// Raw4/model/neural/two gains must be live, initialized, mutually disjoint and
// disjoint from both audio spans. Levels are copied by value before mutation.
// Own structural/nonfinite input guards reject before any mutation. Valid
// finite model/neural arithmetic and finite INTERMEDIATE results are caller
// preconditions; no full-model scan, late rollback, reset, clamp or repair.
// Changes only output, neural leaf state and both gain leaf states. Inherits
// FPCR; no heap/locks or new Original invocation. Retained leaf agreement does
// not qualify a source loader/owner, whole amp or a Native runtime profile.
bool processD30ActiveBlock32(const float* input,float* output,
    const D30NativeControls& rawCurrent,D30ActiveLevels levels,
    const D30ModelData& model,D30State& neural,
    GainState& outputGain,GainState& polarityGain) noexcept;

} // namespace reloaded::dsp::amps::mac
