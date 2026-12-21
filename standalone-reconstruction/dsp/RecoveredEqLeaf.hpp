#pragma once

#include "RecoveredGain.hpp"
#include <array>

namespace reloaded::dsp {

struct EqBiquadCoefficients {
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
};

struct EqBiquadStageState {
    float z1 = 0.0f, z2 = 0.0f;
    GainState wet { 1.0f, 1.0f, 0.0f };
    GainState dry { 0.0f, 0.0f, 0.0f };
};

// Semantic projection of the actual EQ leaf 0x14057c5d0: eleven shared
// coefficient sets and independent stereo filter/wet/dry states.
struct EqCascade11State {
    std::array<EqBiquadCoefficients, 11> coefficients;
    std::array<std::array<EqBiquadStageState, 11>, 2> channels;
};

// Exact leaf granularity: 4 writable samples in each of two disjoint channels.
// This is not the complete EQ module: the caller updates coefficients between
// 4-frame chunks, performs bank selection, latency alignment and outer mixing.
void processEqCascadeChunk4(float* left, float* right, EqCascade11State&) noexcept;

// Actual coefficient branch 4 in 0x14057ad70, helper 0x142187c40.
// linearGain is a positive amplitude ratio, not dB. Source clamps it to 1e-8.
// The EQ caller supplies 48000.0f as referenceRate; frequency scaling from the
// hardware rate occurs outside this function and is not reconstructed here.
// Positive angles through float(pi) use a recovered scalar CRT sin/cos path;
// outside that bounded EQ domain, trig falls back to the host libm. sqrt uses
// local correctly rounded hardware. Other CRT dispatch profiles are unproved.
EqBiquadCoefficients makeEqType4Coefficients(float frequency, float q,
                                           float linearGain,
                                           float referenceRate = 48000.0f) noexcept;

} // namespace reloaded::dsp
