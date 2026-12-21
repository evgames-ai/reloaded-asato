#pragma once

#include <cstddef>

namespace reloaded::dsp {

inline constexpr std::size_t recoveredBlockSize = 32;

// Portable semantic state, not the original object's ABI layout. Source fields:
// +8 current, +12 target, +16 remaining (all IEEE-754 binary32).
struct GainState {
    float current = 1.0f;
    float target = 1.0f;
    float remainingSamples = 0.0f;
};

// Fields +0 and +4 in the source's 20-byte scalar smoother object.
struct GainTiming {
    float sampleRate = 48000.0f;
    float smoothingMilliseconds = 20.0f;
};

// Reconstructs target setter 0x14057ed70. Changes are compared with the
// previous target (not current). Sample counts round to the nearest block of
// 32 after flooring milliseconds->samples; a remainder of 16 rounds upward.
// Returns whether the original setter's update branch was entered.
bool setGainTarget(GainState&, const GainTiming&, float target) noexcept;

// Source reset copies target to current and clears the countdown.
void resetGainToTarget(GainState&) noexcept;

// Each call emits exactly 32 gain coefficients and advances state by 32 samples.
// Target scheduling and arbitrary-host-block adaptation are separate contracts.
// Compile without fast-math and with floating-point contraction disabled.
void renderGainBlock32(float* gains, GainState& state) noexcept;

// In-place reconstruction of the arithmetic in Windows VA 0x140581f40.
// samples must point to 32 writable floats, disjoint from state.
void processGainBlock32(float* samples, GainState& state) noexcept;

} // namespace reloaded::dsp
