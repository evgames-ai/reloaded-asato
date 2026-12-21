#pragma once
#include "RecoveredModControl.hpp"
#include "RecoveredModDelay.hpp"
#include "../RecoveredFilterCoefficients.hpp"
#include <array>

namespace reloaded::dsp::mod {
struct ModClockState;
struct ModSourceClock;
// 608790 emits the old phase, then advances/wraps the accumulator. These are
// distinct fields in the original and may differ at a block boundary.
struct ModTriangleState {
    float phase=0.f,increment=0.f,reportedPhase=0.f,blend=0.f;
    std::array<float,6> shape{{.5f,2.f,2.f,.55f,.5f/.55f,.5f/(1.f-.55f)}};
};
void renderModTriangleBlock32(float*,ModTriangleState&) noexcept;

// 608fa0/607840: one rendered gain for each pair of audio samples. The
// update advances the old increment16 times before deriving the next one.
struct ModPairGain {
    float current=0.f,increment=0.f,target=0.f,previous=0.f;
    float positiveStep=0.f,negativeStep=0.f,factor=0.f;
};
void setModPairGain(float target,ModPairGain&) noexcept;
void advanceModPairGain(ModPairGain&) noexcept;

// Semantic state of6071c0 and its owned ring, without allocating original
// constructors or host objects. Public Chorus/Vibrato keep algorithm0;
// mixMode0 uses wet+dry, mixMode1 uses only the vibrato level. Algorithm1 is
// a separate private control and is retained rather than conflated with mode.
struct ModChorusState {
    float sampleRate=48000.f,nativeRate=.5f,intensity=.5f,frequency=3.88f;
    std::uint32_t algorithm=0,mixMode=0,clockSamples=0;
    ModTriangleState oscillator;
    ModBlockRamp baseRamp,depthRamp,thirdRamp;
    float baseDelayMilliseconds=.1f,depthDelayMilliseconds=.1f;
    std::uint32_t centeredDelay=0,negativeDelay=0;
    ModDelayState delay;
    std::array<float,4096> ring{};
    RecoveredFilterState highpass,highShelf,inputLowpass,outputLowpass;
    ModPairGain wet,dry;
    float shapeScale=1.f,saturationBaseline=0.f;
    float vibratoLevel=1.f,chorusWetLevel=1.f,chorusDryLevel=1.f;
};

float modRateHertz(float normalizedNativeRate) noexcept;
void setModChorusOutput(float decibels,ModChorusState&) noexcept;
// Actual private callback IDs6/7/8, each recomputes current mix targets.
void setModChorusLevel(std::uint32_t privateParameter,float decibels,ModChorusState&) noexcept;
void setModChorusMixMode(std::uint32_t,ModChorusState&) noexcept;
// Positive sample rate; the observed complete graph calls this at48000.
// Preparation selects/snapshots the requested mix; startup scheduler is
// outside this low-level API. All storage is inline, no allocation.
void prepareModChorus(float sampleRate,float nativeRate,float intensity,
                      float outputDb,std::uint32_t mixMode,ModChorusState&) noexcept;
void processModChorusBlock32(float* monoSamples,ModChorusState&) noexcept;
// External-clock variant; no field/layout change to ModChorusState. Prepare
// clock with the same Fs/previous frequency/phase and mirror clockSamples to
// timer.offsetFrames. Applies context before the current Rate curve, then
// writes final oscillator phase back. The const frame is shared by channels.
void processModChorusClockedBlock32(float* monoSamples,ModChorusState&,
                                  ModClockState&,const ModSourceClock*) noexcept;
}
