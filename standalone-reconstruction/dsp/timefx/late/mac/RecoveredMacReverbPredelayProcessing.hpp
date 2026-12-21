#pragma once
#include "../../RecoveredEarlyReflections.hpp"

namespace reloaded::dsp::timefx::late::mac {
// Private OWN typed view:32 disjoint writable floats,exclusive valid state,
// writeIndex<16384,activeHead<2,finite used values/results,RNE FPCR0/FZ1.
// Applies the existing MacMono leaf to each smoother snapshot;publishes only
// current/remaining there. The later handoff retains the OWN target setter.
// No native ABI,cold,opaque1ed3d28 or whole-predelay equivalence is claimed.
void processMacReverbPredelayBlock32(float* samples,CrossfadePredelay& state) noexcept;
}
