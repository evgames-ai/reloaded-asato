#pragma once
#include "../RecoveredAmpResampling.hpp"

namespace reloaded::dsp::amps::mac {
// Optional prepared965a ARM64 arithmetic profile. Existing PE preparation,
// model/state/count/latency helpers remain unchanged. All 14 coefficient arrays
// were identified exactly in prepared data; original numerical proof is pending.
// Own A64 transcription tests are not an original-code or host qualification.
//
// Inherits FPCR; never changes it. No allocation, clock or routing side effect.
// Preconditions: valid prepared legacy modelIndex/phase, count <= 1024, disjoint
// input/output/history, output capacity from ampResamplingOutputCount(count,s).
// count 0 is an owned boundary skip. Qualified original domain is not asserted.
std::size_t processMacResampling(const float* input,std::size_t count,
                                 float* output,ResamplingState&) noexcept;
}
