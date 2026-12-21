#pragma once

#include "../RecoveredGain.hpp"
#include "../RecoveredEqLeaf.hpp"
#include "../amps/RecoveredAmpParameter.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

namespace reloaded::dsp::tuner {

// Processor+230, exposed by 140617820. Index 0=C, 9=A; 12 is invalid.
struct TunerSnapshot {
    // The numeric constructor marks its initial C/440/0 packet valid. The first
    // publication can invalidate it; valid alone is not a startup-signal test.
    std::uint32_t valid=1;
    float frequency=440.f;
    std::int32_t noteIndex=0;
    float cents=0.f;
};
static_assert(sizeof(TunerSnapshot)==16);

struct TunerControls {
    float enabled=1.f, mute=0.f, referenceFrequency=440.f;
};

// Scalar fields retain the detector's observed offsets. Vector words are
// reserved zeros in portable storage; all three buffers below are owned inline.
// No native pointer or executable address is retained by the portable DSP.
struct TunerDetectorCore {
    float goodThreshold=.04f, localThreshold=.18f;
    std::array<std::uint64_t,9> reservedVectorWords{};
    std::array<std::int32_t,24> candidates{};                 // +50
    std::int32_t pendingPeriod=-1, pendingCount=0, requiredCount=2;
    std::uint32_t resetNote=1;                                // +bc, low byte
    float frequency=440.f, slowBase=.018f, slowScale=.035f;
    float fastBase=.06f, fastScale=.251f, previousFraction=0.f;
    std::array<std::int32_t,3> hops{{315,261,287}};
    std::int32_t hopIndex=0;
    float previousFrequency=440.f;
    std::uint32_t reservedEc=0;
    std::uint64_t filled=0;
    double sampleRate=44100.;
    std::uint32_t interpolate=1;                             // +100, low byte
    float referenceFrequency=440.f;
    std::int32_t noteIndex=12;
    float cents=0.f;
    std::int32_t period=0, age=5;
    float semitones=0.f, previousSemitones=0.f, olderSemitones=0.f;
    std::int32_t maximumAge=5;
    float energy=0.f, energyThreshold=.009f;
    float recentFrequency=0.f, olderFrequency=0.f;
    float pendingFrequency=0.f, olderPendingFrequency=0.f;
    std::int32_t medianCount=0;
    std::uint32_t newLongPeriod=0;                            // +144, low byte
};
static_assert(offsetof(TunerDetectorCore,candidates)==0x50);
static_assert(offsetof(TunerDetectorCore,filled)==0xf0);
static_assert(offsetof(TunerDetectorCore,period)==0x110);
static_assert(offsetof(TunerDetectorCore,newLongPeriod)==0x144);
static_assert(sizeof(TunerDetectorCore)==0x148);

struct TunerDetectorState {
    TunerDetectorCore core;
    std::array<float,624> window{}, difference{}, normalized{};
};

struct TunerState {
    TunerDetectorState detector;
    TunerControls controls;
    std::array<amps::AmpParameterRamp,3> parameters;
    GainState muteGain;
    GainTiming muteTiming{48000.f,10.f};
    EqBiquadCoefficients inputFilter;
    std::array<float,2> filterHistory{};
    TunerSnapshot snapshot;
    double analysisSampleRate=12000.;
    std::int32_t decimation=4, publicationCounter=0, publicationInterval=400;
    std::uint32_t enabled=1, mute=0;
};

// The app graph supplies 48 kHz blocks through its recovered global resampler.
// prepare establishes the requested controls, snaps mute gain and clears owned
// analysis storage. Only 48000 Hz is supported by this recovered graph route.
// Other rates prepare a disabled, unmuted 48 kHz pass-through state; the host
// must resample first. This boundary check is portable host policy, not a claim
// about the original wrapper outside its graph domain.
// Does not execute the allocating commercial constructor.
void prepareTuner(float sampleRate,const TunerControls&,TunerState&) noexcept;
// Queues native controls; processTunerBlock32 delivers them in registry order.
void setTunerControls(const TunerControls&,TunerState&) noexcept;
// Exactly 32 in-place mono samples. Analysis precedes the smoothed mute gain.
// Call on a disposable copy for analysis while physical output remains off.
void processTunerBlock32(float* samples,TunerState&) noexcept;
const TunerSnapshot& tunerSnapshot(const TunerState&) noexcept;

// Isolated recovered arithmetic, also exposed for state/leaf qualification.
// Input count is bounded to 0..32. Qualified detector Fs: 6000..12000 Hz.
// Interpolation tests use periods1..559. Note updates use positive finite
// frequency, or a negative sentinel to invalidate; zero/NaN are not qualified.
void prepareTunerDetector(float sampleRate,float reference,TunerDetectorState&) noexcept;
void processTunerDetector(const float*,std::uint32_t count,TunerDetectorState&) noexcept;
float interpolateTunerPeriod(std::uint32_t period,const TunerDetectorState&) noexcept;
void updateTunerNote(float frequency,TunerDetectorState&) noexcept;
float tunerLog2(float positive) noexcept;

} // namespace reloaded::dsp::tuner
