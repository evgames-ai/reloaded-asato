#pragma once
#include "RecoveredAmpNetwork.hpp"
#include "../RecoveredGain.hpp"
#include "../RecoveredRingDelay.hpp"

namespace reloaded::dsp::amps {

struct StarModelData {
    NetworkWeights network;
    std::array<float, 9216> scaleMatrix, offsetMatrix;
    std::array<float, 288> scaleBias, offsetBias;
    std::array<float, 2272> hyperWeights;
    std::array<float, 96> hyperBias;
    std::array<float, 48> initialHidden;
};
struct StarNeuralState {
    NetworkCondition condition {};
    NetworkState recurrent {};
    std::array<float, 32> features {};
    std::array<float, 64> hyperScratch {};
};
struct StarControls {
    float gain = 0.5f, master = 0.3f, treble = 0.5f, middle = 0.5f;
    float bass = 0.5f, presence = 0.5f, mode = 0.0f;
    // Knobs normalized [0,1], mode is the native selector 0/1/2.
    std::array<float, 7> networkOrder() const noexcept;
};
struct StarMonoState {
    StarNeuralState neural {};
    std::array<float, 7> controls {{0.5f,0.5f,0.5f,0.5f,0.5f,0.3f,0.0f}};
    RingDelay128State alignment {};
    GainState outputGain {}, polarityGain {};
    GainTiming outputTiming {48000.f,20.f}, polarityTiming {48000.f,100.f};
    float compensationGain = 1.f;
};

const StarModelData& starModelData() noexcept;
float starGainControl(float normalized) noexcept;
float starCompensationDecibels(float normalized) noexcept;
// Native order: remapped gain, treble, middle, bass, presence, master, mode.
void updateStarCondition(const std::array<float,7>& nativeControls,
                          const StarModelData&, StarNeuralState&) noexcept;
void prepareStarNeural(const std::array<float,7>& nativeControls, StarNeuralState&) noexcept;
void processStarNeuralBlock32(const float* input, float* output, StarNeuralState&) noexcept;
// Active model-1 mono path. Internal sample rate and 32-sample boundary;
// resampler, parameter scheduler and switching between amps are external.
void prepareStarMono(float sampleRate, const StarControls&, float outputDecibels, StarMonoState&) noexcept;
void setStarMonoControls(const StarControls&, StarMonoState&) noexcept;
void setStarMonoOutputDecibels(float decibels, StarMonoState&) noexcept;
void processStarMonoBlock32(float* samples, StarMonoState&) noexcept;
}
