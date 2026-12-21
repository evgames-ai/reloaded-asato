#pragma once
#include "mod/RecoveredModChorus.hpp"
#include <array>
#include <cstdint>
#include <type_traits>

namespace reloaded::dsp::mod::mac {
// Explicit prepared OWN storage. No defaults, native layout or constructor.
struct MacChorusFilterState {
    float postScale,b0,b1,b2,a1,a2;
    std::array<float,2> history;
};
struct MacChorusDelayState {
    std::array<float,6> coefficients;
    float feedback;
    std::array<float,8> history;
    std::array<std::uint32_t,4> capacities,cursors;
    std::array<float,4096> ring;
};
static_assert(std::is_trivially_copyable_v<MacChorusFilterState>
              &&std::is_standard_layout_v<MacChorusFilterState>);
static_assert(std::is_trivially_copyable_v<MacChorusDelayState>
              &&std::is_standard_layout_v<MacChorusDelayState>);
static_assert(std::is_trivially_copyable_v<ModBlockRamp>
              &&std::is_trivially_copyable_v<ModPairGain>);

// Caller owns initialized, live, exclusive, mutually disjoint state/buffers;
// every audio/control buffer contains32 floats. Pointer extent/validity is a
// precondition; null buffers reject. false preserves ALL state/output/control
// bytes. On success, fields not listed below are preserved, including padding.
// Strict IEEE binary32 RN-even/gradual-underflow, no-fast-math and no implicit
// contraction; only explicit std::fma is fused. No explicit FP-control mutation;
// arithmetic status flags, traps and errno are outside this numerical model.

// active0/1; finite target/factor; finite epsilon>=0. current is used only for
// active1. configuration/coefficient are ignored. Writes current/active only.
// sample1 fuses d*factor+initial; samples2..31 use rounded delta*i+initial.
bool renderMacModChorusRamp32(float* output,ModBlockRamp&) noexcept;

// Fused biquad recursion, followed by a separate32-sample postScale pass.
// Writes audio and history[0..1] only; all used/derived words must be finite.
bool processMacModChorusFilter32(float* audio,MacChorusFilterState&) noexcept;

// capacity[0] is a nonzero power of2<=4096; cursor[0]<capacity[0]. Other
// capacity/cursor words are anyU32 and only receive masked cursor updates.
// Writes audio, decremented control, history[0..3], four cursors and the ring
// cells actually visited by write. history[4..7]/unused ring cells stay opaque.
// control-1 must lie in[-2^31,+2^31) before the checked truncating conversion.
bool processMacModChorusDelay32(float* audio,float* control,MacChorusDelayState&) noexcept;

// Separate live wet/dry gains; negativeStep<=0<=positiveStep. factor/previous
// are ignored. Advances each stored current once by FMA(increment,16,current),
// derives the new increment, then emits16 pairs using15 repeated additions.
// Stored current remains the advanced/snapped initial gain. Writes only wet
// audio and both gains' current/increment; dry input and other bytes persist.
bool mixMacModChorus32(float* wetAudio,const float* dryAudio,
                      ModPairGain& wet,ModPairGain& dry) noexcept;

// Numerical primitives only: no Source/native/public/cold/default identity,
// wrapper/control/intensity/routing/audio-device/provider admission.
} // namespace reloaded::dsp::mod::mac
