#pragma once
#include "../../RecoveredGain.hpp"

namespace reloaded::dsp::amps::mac {

// Arithmetic candidate from prepared965a ARM64 leaf169fad8..169fca0.
// OWNED/source-static qualification only until a separate original oracle is
// reviewed and run. No scheduler, prepare, callbacks, timing or runtime profile.
// Exactly32 writable floats, in place; float4 alignment suffices. GainState is
// the shared SEMANTIC type, not the original20B object's ABI. State and audio
// must be disjoint, finite, and produce finite results in the admitted corpus.
// Inherits FPCR. NaN/Inf, exception flags and state/audio overlap are outside
// this contract. No allocation/locks. Compile no-fast-math/ffp-contract=off;
// the31 coefficient updates explicitly use FMA, separate from endpoint FADD.
void processMonoGainBlock32(float* inOut32,GainState&) noexcept;

} // namespace reloaded::dsp::amps::mac
