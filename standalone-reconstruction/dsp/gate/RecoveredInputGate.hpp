#pragma once
#include "../RecoveredGain.hpp"
#include <cstddef>
#include <cstdint>

namespace reloaded::dsp::gate {
struct GateSmoother {GainTiming timing{48000.f,10.f};GainState gain{0.f,0.f,0.f};};
struct InputGateState {
    float sampleRate=48000.f,releaseScale=.001f;
    float meanMeterA=0.f,meanMeterB=0.f,meanCoefficientA=0.f,meanCoefficientB=0.f;
    float meanMillisecondsA=10.8f,meanMillisecondsB=10.1f,meanHistoryA=0.f,meanHistoryB=0.f;
    float threshold=0.f,slope=3.5f,rawGain=1.f;
    GateSmoother thresholdSmoother,slopeSmoother;
    std::int32_t releaseSamples=48000;
    std::uint32_t flags=0;
    float thresholdScale=0.f,thresholdOffset=0.f;
    float meterMinimum=1.f,meterSampleRate=48000.f;
    std::uint32_t meterElapsed=0,meterHoldSamples=48000;
    float meterHoldSeconds=1.f,meterReset=1.f;
};
static_assert(sizeof(InputGateState)==132);
static_assert(offsetof(InputGateState,thresholdSmoother)==0x34);
static_assert(offsetof(InputGateState,slopeSmoother)==0x48);
static_assert(offsetof(InputGateState,releaseSamples)==0x5c);
static_assert(offsetof(InputGateState,meterMinimum)==0x6c);
// Mathematical core of constructor6169b0 on fresh zero-backed storage.
// No module wrapper, pointers, imports or application initialization.
void initializeInputGate(InputGateState&) noexcept;
// Original6159c0. Retains state fields that the source does not reset.
bool prepareInputGate(InputGateState&,float sampleRate) noexcept;
// Callback616b80's two piecewise curves and10ms targets. DSP normalized range,
// separate from the model's dB range[-96,0]. Returns false without mutation for
// invalid normalized input. Original initial/automation ramp is retained.
bool setInputGateThresholdNormalized(InputGateState&,float normalized) noexcept;
// Constructor -> prepare -> threshold callback order observed in616160.
bool resetInputGate(InputGateState&,float sampleRate,float normalized) noexcept;
// Exact615ad0 core: overwrites32detector samples with32gain coefficients.
// Finite bounded audio detector, valid prepared means/counters and controls.
void renderInputGateGainBlock32(float* detectorInOut,InputGateState&) noexcept;
// Active mixer branch616d00: input1 is detector, input0 is multiplied by gains.
// Exactly32; audio/detector disjoint or identical. Generic bypass is separate.
void processInputGateBlock32(float* audio,const float* detector,InputGateState&) noexcept;
} // namespace reloaded::dsp::gate
