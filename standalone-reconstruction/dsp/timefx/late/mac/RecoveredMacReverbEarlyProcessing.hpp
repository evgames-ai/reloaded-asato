#pragma once
#include "../../RecoveredEarlyReflections.hpp"

namespace reloaded::dsp::timefx::late::mac {
// Private experimental-Mac caller only. Existing OWN mono/predelay/copy/head
// policy remains; only the16 stereo-tap accumulations use qualified FMA graphs.
// PE/cold/prepare/reset/target producers and native ABI remain separate.
void processMacReverbEarlyBlock32(float* left,float* right,
    EarlyReflectionsState& state) noexcept;
}
