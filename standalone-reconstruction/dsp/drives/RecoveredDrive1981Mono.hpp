#pragma once

#include "RecoveredDrive1981.hpp"
#include "../RecoveredGain.hpp"
#include "../RecoveredRingDelay.hpp"

namespace reloaded::dsp::drives {

// Public controls of asato_1981_drv, mapped to drive2Gain/Cut/Volume/Active.
// Active is inverted by the recovered parameterActiveToBypass mapping.
// The original parameter layer supplies finite values in [0,1].
struct Drive1981Parameters {
    float drive = 0.5f;
    float cut = 0.5f;
    float volume = 0.5f;
    bool bypassed = false;
};

// Portable semantic state. This is deliberately not the original object's ABI.
// Public state permits exact continuation/checkpoint comparisons in the oracle.
struct Drive1981MonoState {
    RecurrentState recurrent {};
    RingDelay128State dryDelay {};
    GainState dryMagnitude, dryPolarity, wetMagnitude, wetPolarity;
    GainState dryMix { 0.0f, 0.0f, 0.0f }, wetMix;
    GainTiming magnitudeTiming { 48000.0f, 20.0f };
    GainTiming polarityTiming { 48000.0f, 100.0f };
    GainTiming mixTiming { 48000.0f, 50.0f };
    float drive = 0.5f, cut = 0.5f;
    float inputGain = 1.0f, outputGain = 1.0f;
    std::uint32_t desiredActive = 1, currentActive = 1, transitioning = 0;
};

// The exact 11-point piecewise-linear curve in callback 0x140580b50.
float drive1981VolumeDecibels(float volume) noexcept;

// Initializes the isolated mono core from recovered constants and controls.
// This composition is our device/host adaptation, not a port of the original
// whole-module prepare/oversampling/channel scheduler. Call off the audio thread
// once to initialize the recovered static weight cache as well.
// sampleRate is the INNER core rate. It must be positive and finite.
void prepareDrive1981Mono(Drive1981MonoState&, float sampleRate,
                         const Drive1981Parameters& = {}) noexcept;

// Applies changed block-boundary controls without allocating. Native recovered
// smoothers control volume (20ms) and the two-stage bypass transition (50ms).
void setDrive1981Parameters(Drive1981MonoState&, const Drive1981Parameters&) noexcept;

// Raw recovered bypass callback 0x140580f20 (binary control only). A second
// callback while fading first resolves the prior pending transition, as source.
void setDrive1981Bypassed(Drive1981MonoState&, bool bypassed) noexcept;

// Reconstructs the entire inner mono callback 0x140581610. Exactly 32 floats.
// Includes dry ring, conditional NN, 3x8 recurrent network, all six scalar
// gain stages and the bypass state machine. No oversampler or host buffering.
// Compile -fno-fast-math -ffp-contract=off; normal round-to-nearest FP mode.
void processDrive1981MonoBlock32(float* samples, Drive1981MonoState&,
                               const Drive1981Weights&) noexcept;
void processDrive1981MonoBlock32(float* samples, Drive1981MonoState&) noexcept;

} // namespace reloaded::dsp::drives

#include "RecoveredDriveNeuralBackend.hpp"
namespace reloaded::dsp::drives {
bool prepareDrive1981Mono(Drive1981MonoState&,float,const Drive1981Parameters&,DriveNeuralProfile,const Drive1981NeuralBindings&,Drive1981NeuralContext&)noexcept;
bool setDrive1981Parameters(Drive1981MonoState&,const Drive1981Parameters&,Drive1981NeuralContext&)noexcept;
bool processDrive1981MonoBlock32(float*,Drive1981MonoState&,Drive1981NeuralContext&)noexcept;
}
