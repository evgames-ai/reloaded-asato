#pragma once
#include "../RecoveredLeadAlternate.hpp"

namespace reloaded::dsp::amps::mac {

// Isolated Source-static math of prepared965a16b1dd4..16b2690 followed by
//16ae8a8..16aeca4. Model2/path1 front association is established by its callers;
// no public knob naming, category conversion or owner callback is performed.
// Input is the already assembled vector: five continuous slots, then embedding16.
using LeadPath1FrontInputs = std::array<float,21>;

// The seven conditioner fields in the existing OWN front model were compared
// bit-for-bit with12,448 words loaded by normal Mac prepare16be7d4. This does
// NOT qualify the model's network/initialHidden fields, a Mac object ABI,
// source lifecycle, audio core, Native profile or complete amp/app fidelity.
//
// Caller provides live, initialized, pairwise-disjoint input/model/state,
// finite conditioner coefficients and finite intermediate arithmetic. Rejects
// any nonfinite input before mutation. No alias/model scan or late rollback.
// Writes only hyperScratch64, features32 and recurrent targetScale/targetBias144
// each. Current scale/bias, hidden state and all other bytes are preserved.
// Inherits FPCR; normal libSystem tanhf, explicit fused accumulations. No FP
// flags, errno, observer/write-order or Original-runtime qualification claimed.
// No allocation, locks, file loading, resets, gain changes or runtime selection.
// Apple ARM64: -fno-fast-math -ffp-contract=off -fno-builtin-tanhf required.
bool updateLeadPath1FrontCondition(const LeadPath1FrontInputs&,
    const LeadAlternateFrontModelData&,LeadAlternateState&) noexcept;

} // namespace reloaded::dsp::amps::mac
