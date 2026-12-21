#pragma once
#include "RecoveredLeadStages.hpp"
#include "RecoveredLeadAlternate.hpp"
#include "../RecoveredGain.hpp"
#include "../RecoveredRingDelay.hpp"
#include <cstdint>

namespace reloaded::dsp::amps {
struct LeadControls {
    float master=.3f,presence=.5f,bright=1.f,shift=0.f,gain=.5f;
    float bass=.5f,middle=.5f,treble=.5f,volume=.5f;
    // The combo constructor overrides the back stage's fourth input to .25.
    // These are real internal controls, absent from the primary public map.
    float internalContinuous=.25f,internalBoolean=1.f;
};
struct LeadMonoState {
    LeadNeuralState front {},back {};
    LeadAlternateState alternateFront {},alternateBack {};
    LeadControls controls {};
    std::array<float,5> frontControls {};
    std::array<float,4> backControls {};
    std::array<std::uint32_t,3> categories {};
    std::array<float,2> frontGain {},backPreGain {},backPostGain {};
    std::array<GainState,2> outputGain {},polarityGain {},pathFade {};
    GainState shiftGain {},shiftPolarity {};
    GainTiming outputTiming {},polarityTiming {48000.f,100.f},fadeTiming {48000.f,50.f};
    RingDelay128State alignment {};
    std::uint32_t currentPath=0,requestedPath=0,pathTransition=0,alignmentPath=0;
};
float leadRemapGain(float normalized) noexcept;
float leadCompensationDecibels(unsigned curve,float normalized) noexcept;
// Internal Fs must be supplied by the graph. No resampling is implied here.
void prepareLeadMono(float sampleRate,const LeadControls& controls,float outputDecibels,
    unsigned path,LeadMonoState& state) noexcept;
void setLeadMonoControls(const LeadControls& controls,LeadMonoState& state) noexcept;
void setLeadMonoOutputDecibels(float decibels,LeadMonoState& state) noexcept;
void requestLeadMonoPath(unsigned path,LeadMonoState& state) noexcept;
void processLeadMonoBlock32(float* samples,LeadMonoState& state) noexcept;
}
