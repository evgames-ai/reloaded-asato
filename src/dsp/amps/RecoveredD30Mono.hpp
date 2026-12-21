#pragma once
#include "RecoveredD30.hpp"
#include "../RecoveredGain.hpp"
#include "../RecoveredRingDelay.hpp"

namespace reloaded::dsp::amps {

struct D30Controls {
    float volume = 0.5f, bass = 0.5f, cut = 0.5f, master = 0.5f;
    constexpr std::array<float, 4> networkOrder() const noexcept {
        return {{volume, cut, master, bass}};
    }
};

struct D30MonoState {
    D30State neural {};
    std::array<float, 4> controls {{0.5f, 0.5f, 0.5f, 0.5f}};
    RingDelay128State alignment {};
    GainState outputGain {}, polarityGain {};
    GainTiming outputTiming {48000.0f, 20.0f}, polarityTiming {48000.0f, 100.0f};
    float compensationGain = 1.0f;
};

// Curve from 0x140591dd0, consumed by 0x1405918b0 -> 0x1405961e0.
// This is controlled by network input 2; normalized-domain qualification [0,1].
float d30CompensationDecibels(float normalized) noexcept;

// Exact active model-0 mono path in 0x140596270: alignment, fixed input
// gain, conditioned trained network, compensation, fixed output gain, level
// and polarity smoothers. Original outer resampler, parameter scheduling and
// switching to another amp are separate contracts. sampleRate is the internal
// rate supplied to the gain smoothers, not a claim about host resampling.
void prepareD30Mono(float sampleRate, const std::array<float, 4>& nativeControls,
                    float outputDecibels, D30MonoState& state) noexcept;
void setD30MonoControls(const std::array<float, 4>& nativeControls, D30MonoState& state) noexcept;
void setD30MonoOutputDecibels(float decibels, D30MonoState& state) noexcept;
void processD30MonoBlock32(float* samples, D30MonoState& state) noexcept;

inline void prepareD30Mono(float sampleRate, const D30Controls& controls,
                           float outputDecibels, D30MonoState& state) noexcept {
    prepareD30Mono(sampleRate, controls.networkOrder(), outputDecibels, state);
}
inline void setD30MonoControls(const D30Controls& controls, D30MonoState& state) noexcept {
    setD30MonoControls(controls.networkOrder(), state);
}

} // namespace reloaded::dsp::amps
