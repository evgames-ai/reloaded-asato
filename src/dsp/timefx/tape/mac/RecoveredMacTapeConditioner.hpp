#pragma once
#include <array>

namespace reloaded::dsp::timefx::tape::mac {

// Semantic OWN values, not a Source arena/descriptor ABI or an endpoint factory.
struct ConditionerEndpointSet {
    std::array<float,4> low,mid,high;
};
struct ConditionerEndpoints {
    ConditionerEndpointSet A0,B0,A1,B1;
};
struct ConditionerValues {
    std::array<float,4> A0,B0,A1,B1;
    float previousDrive,dcTarget,dcCurrent;
};

// Pure supplied drive/coefficient arithmetic. No default/factory, dirty gate,
// cold/reset/epoch/caller, model, provider, state/arena binding or allocation.
// Apple ARM64; exact inherited FPCR0/FZ1. The leaf only reads FPCR, never writes
// it. FPSR/errno/traps are outside this OWN contract.
//
// Drive is copied by value. Both reference objects must be live, aligned,
// exclusive to this call and disjoint. Coefficients are readonly. Initial drive
// and all48 coefficients must be finite, including allowed signed zeros and
// subnormals. Every intermediate and both DC candidates must remain finite.
// Old output bytes need not represent finite values. Any false leaves ALL
// output bytes intact; success publishes16 seeds+previousDrive+two equal DC
// values only after full local staging. This is failure-transactional, not an
// inter-thread atomic store or validation of arbitrary/dangling references.
// previousDrive preserves the original supplied bits even when FZ changes
// subnormal operands of the arithmetic. No repair/fallback/clamp is performed.
bool conditionDrive(float drive,const ConditionerEndpoints&,ConditionerValues&) noexcept;

} // namespace reloaded::dsp::timefx::tape::mac
