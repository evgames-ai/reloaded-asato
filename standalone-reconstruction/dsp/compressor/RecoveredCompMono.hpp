#pragma once
#include "RecoveredCompModel.hpp"
#include "RecoveredCompNeuralBackend.hpp"
#include "RecoveredCompFilters.hpp"
#include "../RecoveredGain.hpp"
#include "../RecoveredRingDelay.hpp"
#include "../amps/RecoveredAmpParameter.hpp"

namespace reloaded::dsp::compressor {

// The five native handlers in145ed02d0, in registry order. Volume drives a
// potentiometer after multiplication by.99; it is not a decibel parameter.
struct CompMonoControls {
    float compression=.5f, eq=.5f, volume=.5f, blend=.5f, bypass=0.f;
};
enum class CompMonoParameter : unsigned { compression,eq,volume,blend,bypass };

// Semantic projection of5f9620. Separate scales deliberately retain the
// source's separate binary32 rounding steps, even when both default to1.
struct CompWetState {
    CompState neural;
    float compression=.5f, fixedLevel=1.f;
    Biquad32State highpass, upperShelf, lowerShelf, lowpass;
    float highpassScale=1.f, highpassAfterScale=1.f;
    float upperScale=1.f, lowerScale=1.f, lowpassScale=1.f, lowpassAfterScale=1.f;
    GainState upperLevel,lowerLevel;
    GainTiming shelfTiming {48000.f,10.f};
    GainState filteredFade {1.f,1.f,0.f},dryFade {0.f,0.f,0.f};
    GainTiming eqFadeTiming {48000.f,50.f};
    std::uint32_t eqBypassCurrent=0,eqBypassRequested=0,eqBypassPending=0;
    RingDelay128State eqAlignment;
    Tone32State tone;
};

struct CompMonoState {
    CompWetState wet;
    GainState bypassMagnitude,bypassPolarity;
    GainTiming bypassMagnitudeTiming {48000.f,20.f},bypassPolarityTiming {48000.f,100.f};
    float wetInputLevel=1.f,blend=.5f;
    GainState blendDry {.5f,.5f,0.f},blendWet {.5f,.5f,0.f};
    GainTiming blendTiming {48000.f,10.f};
    RingDelay128State blendAlignment,alignment;
    std::uint32_t alignmentPath=0,currentPath=1,requestedPath=1,pending=0;
    GainState bypassFade {0.f,0.f,0.f},compressedFade {1.f,1.f,0.f};
    GainTiming fadeTiming {48000.f,50.f};
    CompMonoControls controls;
    std::array<amps::AmpParameterRamp,5> parameters,wetParameters;
    amps::AmpParameterRamp compressionParameter,toneParameter,upperGainParameter,lowerGainParameter;
    float upperGainDb=0.f,lowerGainDb=0.f;
};

// Preparation performs no allocation. The graph supplies48000Hz in the
// recovered global wrapper. Other positive rates are useful for local oracle
// tests; supplying a device rate does not reproduce that global resampler.
void prepareCompMono(float sampleRate,const CompMonoControls&,CompMonoState&) noexcept;
// Deliver actual parameter events. Repeated events while a node is dirty can
// restart its ramp, as in57a640; callers must not resend every knob each block.
void setCompMonoParameter(CompMonoParameter,float nativeValue,CompMonoState&) noexcept;
void setCompMonoControls(const CompMonoControls&,CompMonoState&) noexcept;
void processCompMonoBlock32(float* samples,CompMonoState&) noexcept;

// Independently reviewed arithmetic/control layers, exposed for composition
// and isolated reference tests. These do not advance parameter automation.
void processCompWetBlock32(float* samples,CompWetState&) noexcept;
void processCompMonoAudioBlock32(float* samples,CompMonoState&) noexcept;
void requestCompMonoBypass(float nativeBypass,CompMonoState&) noexcept;
void requestCompEqBypass(bool bypass,CompWetState&) noexcept;
void advanceCompMonoParameters(CompMonoState&) noexcept;

// Explicit backend overloads. The legacy void APIs above remain PE-only.
// Mac failures latch the separate context and return false; caller must not
// process/recover through a PE fallback. No numeric-state layout is changed.
bool prepareCompMono(float sampleRate,const CompMonoControls&,CompMonoState&,
                     CompNeuralProfile,CompNeuralBackendContext&) noexcept;
bool setCompMonoParameter(CompMonoParameter,float nativeValue,CompMonoState&,CompNeuralBackendContext&) noexcept;
bool setCompMonoControls(const CompMonoControls&,CompMonoState&,CompNeuralBackendContext&) noexcept;
bool advanceCompMonoParameters(CompMonoState&,CompNeuralBackendContext&) noexcept;
bool processCompWetBlock32(float*,CompWetState&,CompNeuralBackendContext&) noexcept;
bool processCompMonoAudioBlock32(float*,CompMonoState&,CompNeuralBackendContext&) noexcept;
bool processCompMonoBlock32(float*,CompMonoState&,CompNeuralBackendContext&) noexcept;
}
