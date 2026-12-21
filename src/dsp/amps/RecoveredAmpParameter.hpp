#pragma once
#include <cstdint>
namespace reloaded::dsp::amps {
// Semantic fields of the real64-byte parameter object. Counts are uint32,
// in32-sample PROCESSING BLOCKS, not samples or milliseconds. Most amp nodes
// use0; public cleanMaster uses256, internal Star/Vishnu Master use96.
struct AmpParameterRamp {
    std::uint32_t mode=0;
    float target=0.f,current=0.f,increment=0.f;
    std::uint32_t steps=0,remaining=0,dirty=1;
};
// Original57a640. Does not clamp, normalize or coalesce duplicate host events.
void setAmpParameterTarget(AmpParameterRamp&,float nativeTarget) noexcept;
// The inline loop in1405a2e20. true means deliver emittedValue to this node's
// callback. A ramp emits one final exact-target snap AFTER remaining reaches0.
// Missing callback preserves every field, as in the native loop.
bool advanceAmpParameterBlock(AmpParameterRamp&,float& emittedValue,bool callbackPresent=true) noexcept;
// Preparation's snap+callback operation; leaves increment/steps intact.
bool resetAmpParameterToTarget(AmpParameterRamp&,float& emittedValue,bool callbackPresent=true) noexcept;
}
