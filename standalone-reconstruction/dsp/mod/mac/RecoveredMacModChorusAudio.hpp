#pragma once
#include "RecoveredMacModChorusAudioPrimitives.hpp"
#include "RecoveredMacModChorusControl.hpp"

namespace reloaded::dsp::mod::mac {
// Prepared OWN storage, not a native constructor/layout or public control map.
// The caller initializes all bytes and supplies every used value explicitly.
struct MacChorusIntensityState {
    float delaySampleRate,baseDelayMilliseconds,depthDelayMilliseconds;
    std::uint32_t negativeDelay,centeredDelay;
    ModBlockRamp baseRamp,depthRamp,thirdRamp;
};
struct MacModChorusAudioState {
    MacChorusIntensityState intensity;
    MacChorusFilterState inputLowpass,outputLowpass,highShelf,highpass;
    MacChorusDelayState delay;
    ModPairGain wet,dry;
    float shapeScale,saturationBaseline;
};
static_assert(std::is_standard_layout_v<MacModChorusAudioState>
              &&std::is_trivially_copyable_v<MacModChorusAudioState>);

// Current C intensity graph, including BOTH target refreshes and their distinct
// F32 multiply order. algorithm0/1 selects observed curves; other values skip
// without reading intensity/state. Finite intensity0..1 and positive finite Fs
// are OWN guards; flags are normalized0/1. Only used ramp targets/current/active
// are changed. false preserves every state byte. No physical layout/defaults.
bool updateMacModChorusIntensity(MacChorusIntensityState&,std::uint32_t algorithm,
                                 float intensity) noexcept;

// Exactly32 audio samples: OLD context -> current rate -> intensity targets ->
// triangle -> base/depth ramps -> shaped read controls -> input filter -> local
// libSystem tanhf saturation -> delay -> output LP/shelf/HP -> pair-gain mix.
// Every FMA and intermediate follows the qualified C arithmetic graph.
// Input, clock, timeline, audio state, shape and optional context are live and
// mutually disjoint. All bytes are initialized; used values/results finite.
// false preserves audio AND all three state objects, including ring/padding.
// All OWN storage is fixed; no explicit allocation, devices, user callbacks or
// FP environment changes. System-runtime first-use allocation is not certified.
bool processMacModChorusPreparedBlock32(float* audio,MacModChorusAudioState&,
    MacModClockState&,MacModClockTimeline&,const ModSourceClock*,float normalizedRate,
    std::uint32_t algorithm,float normalizedIntensity,const MacModChorusShape&) noexcept;

// Qualified prepared numerical C core only. Caller owns filter/delay/gain
// preparation and initial values. No app/profile activation, intensity event
// callbacks, stereo/bank owner, outer bypass fades or native reference admission.
// tanhf is the explicit local system-math profile; static import identity does
// not prove a commercial process's actual binding, FP controls or output.
} // namespace reloaded::dsp::mod::mac
