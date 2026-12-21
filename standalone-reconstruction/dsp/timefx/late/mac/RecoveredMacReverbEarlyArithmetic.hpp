#pragma once

namespace reloaded::dsp::timefx::late::mac::arithmetic {
// Exactly32 supplied finite binary32 values per mutually disjoint block;
// exclusive caller ownership and finite fused results, RNE FPCR0/FZ1.
// One FMA(tap,gain,oldOutput) per channel/sample, L then R per sample.
// No validation, allocation, FPCR/producer/control/state change or fallback.
void accumulateEarlyTapBlock32(float* left,float* right,
    const float* tapLeft,const float* tapRight,float gainLeft,float gainRight) noexcept;
}
