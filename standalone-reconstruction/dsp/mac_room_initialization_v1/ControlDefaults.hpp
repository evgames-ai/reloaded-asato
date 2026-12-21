#pragma once
#include "../mac_cab_v1/Arithmetic.hpp"
#include <span>

namespace reloaded::dsp::experimental::mac_room_initialization_v1 {
// Semantic inputs to actual176f938..176f964, not a Source descriptor ABI or
// public parameter-ID mapping. Q38=candidate,Q3c=lower,Q40=upper,Q44=step.
struct ControlDefault {
    float candidate,lower,upper,step;
};
// Positive step: roundAway(RN(RN(candidate-lower)/step)), then one FMA
// with step/lower. Always FMINNM upper then FMAXNM lower. Nonpositive step
// bypasses quantization. Finite admitted operands/results and ARM64 RN FP
// environment required; false preserves output, not Source validation policy.
bool projectControlDefault(const ControlDefault&,float& output) noexcept;

struct DefaultSlot {
    const ControlDefault* descriptor;
    float value;
    void* context;
    bool (*apply)(void*,float) noexcept;
};
// Explicit OWN view of the fresh vector traversal176f91c..176f988. Stores a
// projected value before invoking an optional OWN callback, visits every slot
// in ascending order, and does not silently force the vector size to31.
// Slot/descriptors are accessible stable initialized storage. Descriptors and
// mutable contexts must be disjoint from slot storage; callbacks may mutate
// only their own owned context, not descriptors/slots or future callbacks.
// Null descriptor/unsupported arithmetic/callback false stops the traversal;
// previous values/callback effects and this slot's pre-callback store remain.
// No Source function pointer, vector ABI, native factory, final cold/default
// values or live public binding is supplied by this API.
bool applyControlDefaults(std::span<DefaultSlot>) noexcept;
} // namespace reloaded::dsp::experimental::mac_room_initialization_v1
