#pragma once
#include "../mac_host_control_v1/HostControl.hpp"

namespace reloaded::dsp::experimental::mac_host_defaults_v1 {
namespace hc=::reloaded::dsp::experimental::mac_host_control_v1;

// OWN selected semantic field subset at the default-empty H constructor's
// immediate normal return. These are named live fields, not Source ABI memory.
// No other H/Base fields, dynamic buffers, resource, function-object bytes,
// parent constructor, prepared clocks or public/cold/plugin state are implied.
// Native equivalence additionally requires the qualified static entry/fixup
// interpretation, normal ABI/guard/lifetime/disjointness and no later mutation.
struct LocalDefaultTargetFields {
    std::uint32_t controlMode=0;
    std::uint8_t flag10=0,flag11=0,flag12=0;
    float mix=1.f,outputFactor=1.f,savedInputFactor=1.f;

    // Bind the SAME caller-owned mix/output/input Base clock range array.
    // This never initializes/resizes/owns clocks, changes Fs/N/time or stores
    // a second range view. Caller preserves fields/ranges lifetime and shape.
    hc::HostTargetState view(hc::ClockRanges& ranges) noexcept {
        return {controlMode,flag10,flag11,flag12,mix,outputFactor,
                savedInputFactor,ranges};
    }
};

// Effective selected default functor entries16424d0/1642414: read the supplied
// float value, one binary32 FMUL by word3fc90fdb, then the qualified _sinf import.
// Calling the platform function is OWN code, never Source/extracted execution.
// Context and state are unused. Finite input/intermediate/result and inherited
// qualified ARM64 RN/FP environment required. false leaves result untouched.
// This admission is not Source rejection/return/FP-status behavior. No claim
// of an observed runtime import/interposition binding or math implementation.
bool defaultMap(void*,float argument,float& result,hc::HostTargetState&) noexcept;

// Selected immediate default H AP+20 entry1641bd8: MOV W0,0;RET. The actual
// integer probe result is written separately from OWN support=true. No flags,
// scalar values or range contents are consumed/mutated. State/context unused.
bool defaultProbe(void*,std::uint32_t& result,hc::HostTargetState&) noexcept;

// Both maps use the same stateless OWN implementation, with independent call
// sites/order retained by forceHostTargets. Do not install these for arbitrary
// current/native H objects: this models only the qualified local defaults.
hc::HostTargetProviders localDefaultProviders() noexcept;
} // namespace reloaded::dsp::experimental::mac_host_defaults_v1
