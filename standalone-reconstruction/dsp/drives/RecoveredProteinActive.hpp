#pragma once
#include "RecoveredProtein.hpp"
#include "../RecoveredGain.hpp"
#include "../compressor/RecoveredCompFilters.hpp"

namespace reloaded::dsp::drives {
struct ProteinFilterState {
    compressor::Biquad32State biquad;
    float linearGain = 1.0f;
    GainState postGain;
};

// Raw active-core state. Coefficients and scalar gains MUST be prepared by the
// caller; default identity filters do not represent a prepared Protein pedal.
// Storage order follows construction: lowpass8300, peak2277, peak109. Processing
// traverses these in reverse order, as original587140/5873f0.
struct ProteinActiveState {
    RecurrentState recurrent {};
    float tone = 0.5f, gain = 0.5f;
    GainState volumeMagnitude, volumePolarity;
    std::array<ProteinFilterState,3> filters;
    float outputGain = 1.0f;
};

// Complete active arithmetic callback587140 from an explicit prepared state.
// Exactly32 floats. Outer inputGain/ring/bypass and parameter schedule excluded.
void processProteinActiveBlock32(float* samples, ProteinActiveState&,
                                const ProteinWeights&) noexcept;
void processProteinActiveBlock32(float* samples, ProteinActiveState&) noexcept;
} // namespace reloaded::dsp::drives

#include "RecoveredDriveNeuralBackend.hpp"
namespace reloaded::dsp::drives {
bool processProteinActiveBlock32(float*,ProteinActiveState&,ProteinNeuralContext&)noexcept;
}
