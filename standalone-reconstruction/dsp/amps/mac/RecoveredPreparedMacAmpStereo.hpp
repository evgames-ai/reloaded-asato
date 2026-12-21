#pragma once
#include "RecoveredPreparedMacAmp.hpp"

namespace reloaded::dsp::amps::mac {
using PreparedMacAmpStatePair=std::array<PreparedMacAmpState,2>;
struct PreparedMacAmpStereoWork {
    PreparedMacAmpStatePair candidate{};
    std::array<PreparedMacAmpWork,2> mono{};
    std::array<std::array<float,32>,2> audio{};
};
static_assert(std::is_standard_layout_v<PreparedMacAmpStereoWork>&&std::is_trivially_copyable_v<PreparedMacAmpStereoWork>
    &&sizeof(PreparedMacAmpStatePair)==78448&&sizeof(PreparedMacAmpStereoWork)==249568
    &&offsetof(PreparedMacAmpStereoWork,mono)==78448&&offsetof(PreparedMacAmpStereoWork,audio)==249312);

// OWN pair policy over qualified mono: stage L then R, stop first false, commit
// BOTH State/audio only after both accept. Not Source stereo/wholegraph rollback
// or concurrent hardware publication. Caller preallocates exclusive Work off
// the audio stack; no heap/locks/large automatic State copy/FPCR write.
//
// Exactly32 post-Mod floats per channel. L/R are4-aligned and fully disjoint
// from each other,State pair,wholeWork and ALL six immutable models. Model
// spans are also pairwise disjoint as required by mono. Full-span overflow and
// alias guards precede copies. Live initialized objects/model arithmetic are
// caller preconditions. Logical mono calls monoAPI,not left==right here.
// False preserves78448 State bytes and256 audio bytes; Work may change. Source
// runtime/stereo/Native/app/fullchain and enclosing graph atomicity excluded.
bool processPreparedMacAmpStereoBlock32(float* left32,float* right32,
    PreparedMacAmpModels,PreparedMacAmpStatePair&,PreparedMacAmpStereoWork&) noexcept;
} // namespace reloaded::dsp::amps::mac
