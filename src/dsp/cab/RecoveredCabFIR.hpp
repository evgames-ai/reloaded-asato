#pragma once
#include "RecoveredCabIR.hpp"

namespace reloaded::dsp::cab {
struct FIRState {
    std::array<float,1024> reversedImpulse {};
    std::array<float,2048> history {};
    std::uint32_t index=0;
};
// Original614e90, exactly32 frames. Input/output must be disjoint. Source
// history index is a multiple of32 in [0,2048). No latency is added by this
// FIR leaf. Preserve block decomposition and reduction order; no FMA/fastmath.
void processFIRBlock32(const float* input,float* output,FIRState&) noexcept;
} // namespace reloaded::dsp::cab
