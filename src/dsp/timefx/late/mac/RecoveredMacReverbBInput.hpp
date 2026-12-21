#pragma once

namespace reloaded::dsp::timefx::late::mac::arithmetic {
// Supplied ordinary values only; no native ABI, control or producer binding.
// Exactly32 finite used operands/intermediates/results, fixed RN FPCR0/FZ1,
// signed zero/subnormals admitted. All buffers are mutually disjoint and
// disjoint from live state, with exclusive ownership and float alignment.
// right enters after its local filter scale; left is already shared-scaled.
// All32 rounded right products remain observable outputs. Only the last8
// mono lanes fuse the original local-right value with the shared scale.
// No heap or FPCR writes; no exception/FPSR/fault/publication-cadence claim.
void finishBInputBlock32(float* mono,const float* leftShared,
                         float* rightLocalInOut,float sharedScale) noexcept;
// Distinct disjoint input/output blocks; one addition per mono cell, no seed.
void doubleBInputBlock32(float* diffuse,const float* mono) noexcept;
} // namespace reloaded::dsp::timefx::late::mac::arithmetic
