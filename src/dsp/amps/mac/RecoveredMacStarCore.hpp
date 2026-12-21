#pragma once
#include "../RecoveredStar.hpp"
#include <array>

namespace reloaded::dsp::amps::mac {

// Semantic buffers only: these aliases do not describe the Mach-O ABI.
using StarCoreState = StarNeuralState;
using StarNativeControls = std::array<float, 7>;

// Prepared965a ARM64 conditioner 0x16aeca4. The caller supplies the seven
// physical/native floats in their observed order; public-model conversion and
// original cold initialization are separate, presently unqualified boundaries.
// Rejects nonfinite controls before mutation (own API guard; original oracle
// domain was finite). Uses normal libSystem tanhf and explicit FMA.
bool updateStarCondition(const StarNativeControls&, const StarModelData&,
                         StarCoreState&) noexcept;

// Prepared965a ARM64 0x16afc04: exactly 32 finite mono samples, safe in place.
// The supplied model/state must be initialized explicitly. No allocation,
// locks, hidden reset, public controls, gains, alignment, resampling or mixer.
// Inherits caller FPCR. Qualified against isolated original numeric leaves for
// fixed finite cold/warm corpus in FPCR0 and FZ1; exception flags and whole amp
// are outside that qualification. This file does not select any runtime profile.
void processStarCoreBlock32(const float* input, float* output,
                            const StarModelData&, StarCoreState&) noexcept;

} // namespace reloaded::dsp::amps::mac
