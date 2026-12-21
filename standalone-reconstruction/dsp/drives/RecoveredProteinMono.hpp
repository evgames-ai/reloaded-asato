#pragma once
#include "RecoveredProteinActive.hpp"
#include "../RecoveredRingDelay.hpp"

namespace reloaded::dsp::drives {
struct ProteinParameters {
    float gain = 0.5f, tone = 0.5f, volume = 0.5f, midBoost = 0.5f;
    bool bypassed = false;
};

struct ProteinMonoState {
    ProteinActiveState active;
    RingDelay128State dryDelay;
    GainState dryMagnitude,dryPolarity;
    GainState dryMix {0.0f,0.0f,0.0f},wetMix;
    GainTiming magnitudeTiming {48000.0f,20.0f};
    GainTiming polarityTiming {48000.0f,100.0f};
    GainTiming mixTiming {48000.0f,50.0f};
    float inputGain = 1.0f,midBoost = 0.5f;
    std::uint32_t desiredActive = 1,currentActive = 1,transitioning = 0;
};

float proteinVolumeDecibels(float volume) noexcept;
// Actual type0 lowpass branch5857e0 with fixed recovered frequency8300Hz.
// Produces coefficients with zero delays, unit linear and post gains.
ProteinFilterState makeProteinLowpass(float innerSampleRate) noexcept;
// Actual type4 branch142187c40 and CRT base10; retains existing delay state.
void updateProteinMidBoost(ProteinActiveState&,float innerSampleRate,float control) noexcept;

// Isolated-core composition, not the original global prepare/scheduler.
// Sets recovered filters/weights/gains, zeros delays, snaps selected volume.
// Must be called off the audio thread. Rate is INNER rate, finite >=16600Hz;
// controls finite [0,1]. Original oversampling/channel wrapper is excluded.
void prepareProteinMono(ProteinMonoState&,float innerSampleRate,
                        const ProteinParameters& = {}) noexcept;
// Own block-boundary application of recovered callbacks. MidBoost coefficients
// change immediately here; original generic72-tick coefficient-control ramp
// belongs to the excluded outer scheduler. Volume/bypass smoothers are native.
void setProteinParameters(ProteinMonoState&,const ProteinParameters&) noexcept;
void setProteinBypassed(ProteinMonoState&,bool bypassed) noexcept;

// Full inner mono callback5868a0 from explicit state: ring, bypass, active NN,
// recovered filters, scalar stages and mode changes. Exactly32 writable floats.
void processProteinMonoBlock32(float* samples,ProteinMonoState&) noexcept;
} // namespace reloaded::dsp::drives

namespace reloaded::dsp::drives {
bool prepareProteinMono(ProteinMonoState&,float,const ProteinParameters&,DriveNeuralProfile,const ProteinNeuralBindings&,ProteinNeuralContext&)noexcept;
bool setProteinParameters(ProteinMonoState&,const ProteinParameters&,ProteinNeuralContext&)noexcept;
bool processProteinMonoBlock32(float*,ProteinMonoState&,ProteinNeuralContext&)noexcept;
}
