#pragma once
#include "RecoveredModChorus.hpp"
#include "RecoveredModClock.hpp"

namespace reloaded::dsp::mod {
// Numeric state from6066d0, including62aba0 and the inline clock constructor.
// Uses the existing owned4096-sample ring; original extra rings1..3 remain
// unused/zero in this profile. No framework object, allocation or OS clock.
// Leaves nativeRate/intensity/levels at constructor values1, wet/dry current0,
// and previous free frequency1Hz, before private parameter delivery.
void initializeModChorusSource(ModChorusState&,ModClockState&) noexcept;

// Numeric607040 preparation on a coherent source-shaped state. Retains mix
// gains/ramp targets/control values and reader cursors, clears delay histories
// and ring, redesigns the four filters and phase←resetPhase. Cold construction
// followed by this prepare is qualified at finite Fs22.05..96k; warm reuse or
// different private profiles are not certified by the cold corpus.
void prepareModChorusSource(float sampleRate,ModChorusState&,ModClockState&) noexcept;

// Cold numeric constructor→prepare→private callbacks0..8 in registry order.
// Fixed sync0,note13,algorithm0; finite rate/intensity0..1, output[-24,24]dB,
// mixMode0(Chorus)/1(Vibrato). It preserves the original startup gain ramps.
// This explicit selected-control composition does not construct or qualify
// the outer Mod selector/bypass/public scheduler or full graph lifecycle.
void prepareModChorusSourceSelected(float sampleRate,float nativeRate,
    float intensity,float outputDb,std::uint32_t mixMode,
    ModChorusState&,ModClockState&) noexcept;
}
