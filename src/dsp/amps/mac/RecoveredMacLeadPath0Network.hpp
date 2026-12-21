#pragma once
#include "../RecoveredAmpNetwork.hpp"

namespace reloaded::dsp::amps::mac {
// Numeric OWN ports of the normal inline Source965a path0 bodies:
// Front16ab6b8..16acc9c (2x16), Back16acdc0..16ad8f4 (1x16). These addresses
// are not standalone callable functions. No Source/extracted code is run.
// Uses semantic fixed3x16 storage, not Source descriptors/object ABI.
//
// Exactly32 samples, input==output or disjoint audio. Caller supplies live,
// initialized and pairwise-disjoint model/condition/recurrent/audio buffers,
// finite ACTIVE inputs/coefficients/state and finite intermediate arithmetic.
// No validation, partial-overlap handling, reset, repair or late rollback.
// Targets are readonly. Only current scale/offset192 or96, hidden32 or16 and
// scratch128 mutate; unused current/hidden tails remain byte-preserved.
// All scratch is overwritten before consumption; old scratch may contain NaNs.
// Front reads only first768 of each upper array/bias192; Back reads no upper
// weights and bias96. Unused model fields/tails need not be finite.
// Fixed Source step0x3a83126f before every sample, exact fused gate/hidden
// arithmetic, reciprocal estimates/refinements and pairwise output reduction.
// Inherits FPCR; no FP exception/errno/observer-order, whole owner/lifecycle,
// gains/rings/selection/resampling, Original runtime or Native/app claims.
// Apple ARM64, no-fast-math/ffp-contract=off. No allocation, locks or files.
void processLeadPath0FrontNetworkBlock32(const float* input,float* output,
    const NetworkWeights&,NetworkCondition&,NetworkState&) noexcept;
void processLeadPath0BackNetworkBlock32(const float* input,float* output,
    const NetworkWeights&,NetworkCondition&,NetworkState&) noexcept;
} // namespace reloaded::dsp::amps::mac
