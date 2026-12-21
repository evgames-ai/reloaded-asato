#include "RecoveredDrive1981Mono.hpp"
#include "../amps/RecoveredAmpPower.hpp"
#if defined(__APPLE__) && defined(__aarch64__)
#include "../amps/mac/RecoveredMacGainControls.hpp"
#endif
#include <cmath>
#include <cstring>

namespace reloaded::dsp::drives {
namespace {
// Source reset 0x140584c40 copies these 24 binary32 values from 0x14591d450.
#include "Drive1981InitialState.inc"

bool isFading(const GainState& gain) noexcept {
    constexpr float epsilon = 0x1.4f8b58p-17f;
    return std::fabs(gain.target - gain.current) > epsilon
           && !(gain.remainingSamples <= 0.0f);
}
}

float drive1981VolumeDecibels(float volume) noexcept {
    constexpr float positions[] { 0.0f, 0.1f, 0.2f, 0.3f, 0.4f, 0.5f,
                                  0.6f, 0.7f, 0.8f, 0.9f, 1.0f };
    constexpr float decibels[] { -100.0f, -40.7f, -26.8f, -22.4f, -18.5f,
                                 -16.3f, -14.6f, -7.4f, -3.7f, -1.1f, 0.0f };
    for (unsigned i = 1; i < 11; ++i) {
        if (volume <= positions[i]) {
            const float numerator = decibels[i] - decibels[i-1];
            const float distance = volume - positions[i-1];
            const float denominator = positions[i] - positions[i-1];
            const float slope = numerator / denominator;
            const float product = slope * distance;
            return product + decibels[i-1];
        }
    }
    return 0.0f;
}

void prepareDrive1981Mono(Drive1981MonoState& state, float sampleRate,
                         const Drive1981Parameters& parameters) noexcept {
    state = Drive1981MonoState {};
    state.magnitudeTiming.sampleRate = state.polarityTiming.sampleRate =
        state.mixTiming.sampleRate = sampleRate;
    const auto& weights = recoveredDrive1981Weights();
    std::memcpy(state.recurrent.hidden.data(), initialHiddenWords,
                sizeof(state.recurrent.hidden));
    // Source reset starts the two running conditioning vectors at zero. The
    // first block's conditioner establishes targets from the actual controls.
    std::array<float,16> conditioning;
    const float controls[] { parameters.drive, parameters.cut };
    evaluateDrive1981Conditioner(controls, weights.conditioning, conditioning.data());
    updateDrive1981Targets(conditioning.data(), weights.conditioning, state.recurrent);
    state.drive = parameters.drive;
    state.cut = parameters.cut;
    state.inputGain = amps::pow10ForAudio(-0.3f);
    state.outputGain = amps::pow10ForAudio(-0.38f);
    const float volumeDb = drive1981VolumeDecibels(parameters.volume);
    const float amplitude = amps::pow10ForAudio(volumeDb * 0.05f);
    // Explicit isolated-core initialization snaps the selected volume. Full
    // product prepare invokes a wider deferred-callback schedule separately.
    state.wetMagnitude = { amplitude, amplitude, 0.0f };
    state.desiredActive = state.currentActive = parameters.bypassed ? 0u : 1u;
    const float dry = parameters.bypassed ? 1.0f : 0.0f;
    const float wet = parameters.bypassed ? 0.0f : 1.0f;
    state.dryMix = { dry, dry, 0.0f };
    state.wetMix = { wet, wet, 0.0f };
}

void setDrive1981Bypassed(Drive1981MonoState& state, bool bypassed) noexcept {
    if (state.transitioning != 0) {
        if (state.currentActive == 0 && state.desiredActive == 1) {
            state.currentActive = 1;
            setGainTarget(state.wetMix, state.mixTiming, 1.0f);
        }
        if (state.currentActive == 1 && state.desiredActive == 0) {
            state.currentActive = 0;
            setGainTarget(state.dryMix, state.mixTiming, 1.0f);
        }
        state.transitioning = 0;
    }
    const auto active = bypassed ? 0u : 1u;
    if (state.desiredActive != active) {
        state.desiredActive = active;
        if (active == 0 && state.currentActive == 1)
            setGainTarget(state.wetMix, state.mixTiming, 0.0f);
        if (state.desiredActive == 1 && state.currentActive == 0)
            setGainTarget(state.dryMix, state.mixTiming, 0.0f);
        state.transitioning = 1;
    }
}

void setDrive1981Parameters(Drive1981MonoState& state,
                            const Drive1981Parameters& parameters) noexcept {
    state.drive = parameters.drive;
    state.cut = parameters.cut;
    const float decibels = drive1981VolumeDecibels(parameters.volume);
    setGainTarget(state.wetMagnitude, state.magnitudeTiming,
                  amps::pow10ForAudio(decibels * 0.05f));
    if (state.desiredActive != (parameters.bypassed ? 0u : 1u))
        setDrive1981Bypassed(state, parameters.bypassed);
}

void processDrive1981MonoBlock32(float* samples, Drive1981MonoState& state,
                                const Drive1981Weights& weights) noexcept {
    std::array<float,32> dry, wet;
    std::memcpy(dry.data(), samples, sizeof(dry));
    std::memcpy(wet.data(), samples, sizeof(wet));
    processRingDelayBlock32(dry.data(), state.dryDelay);
    if (state.currentActive == 0) {
        processGainBlock32(dry.data(), state.dryMagnitude);
        processGainBlock32(dry.data(), state.dryPolarity);
    }
    if (state.currentActive == 1) {
        for (auto& sample : wet) sample = state.inputGain * sample;
        std::array<float,16> conditioning;
        const float controls[] { state.drive, state.cut };
        evaluateDrive1981Conditioner(controls, weights.conditioning, conditioning.data());
        updateDrive1981Targets(conditioning.data(), weights.conditioning, state.recurrent);
        processRecurrentBlock32(wet.data(), weights.recurrent, state.recurrent);
        processGainBlock32(wet.data(), state.wetMagnitude);
        processGainBlock32(wet.data(), state.wetPolarity);
        for (auto& sample : wet) sample = state.outputGain * sample;
    }
    processGainBlock32(dry.data(), state.dryMix);
    processGainBlock32(wet.data(), state.wetMix);
    for (unsigned i = 0; i < 32; ++i) samples[i] = dry[i] + wet[i];
    if (state.currentActive == 0 && state.desiredActive == 1 && !isFading(state.dryMix)) {
        state.currentActive = 1;
        state.transitioning = 0;
        setGainTarget(state.wetMix, state.mixTiming, 1.0f);
    }
    if (state.currentActive == 1 && state.desiredActive == 0 && !isFading(state.wetMix)) {
        state.currentActive = 0;
        state.transitioning = 0;
        setGainTarget(state.dryMix, state.mixTiming, 1.0f);
    }
}

void processDrive1981MonoBlock32(float* samples, Drive1981MonoState& state) noexcept {
    processDrive1981MonoBlock32(samples, state, recoveredDrive1981Weights());
}
} // namespace reloaded::dsp::drives

// Experimental neural composition. Legacy PE functions above are unchanged.
namespace reloaded::dsp::drives {
namespace {
bool controlsFinite(const Drive1981Parameters& p)noexcept{return std::isfinite(p.drive)&&p.drive>=0.f&&p.drive<=1.f&&std::isfinite(p.cut)&&p.cut>=0.f&&p.cut<=1.f&&std::isfinite(p.volume)&&p.volume>=0.f&&p.volume<=1.f;}
bool invalid(Drive1981NeuralContext& c)noexcept{c.supported=c.prepared=false;return false;}
}
bool prepareDrive1981Mono(Drive1981MonoState& s,float rate,const Drive1981Parameters& p,
                         DriveNeuralProfile profile,const Drive1981NeuralBindings& b,Drive1981NeuralContext& c)noexcept{
 if(!beginDrive1981NeuralPrepare(profile,rate,b,c))return false;
 if(profile==DriveNeuralProfile::windowsPe){prepareDrive1981Mono(s,rate,p);return prepareDrive1981Neural({p.drive,p.cut},s.recurrent,c);}
 if(!controlsFinite(p))return invalid(c);
 s=Drive1981MonoState{};s.magnitudeTiming.sampleRate=s.polarityTiming.sampleRate=s.mixTiming.sampleRate=rate;
 if(!prepareDrive1981Neural({p.drive,p.cut},s.recurrent,c))return false;
 s.drive=p.drive;s.cut=p.cut;s.inputGain=amps::pow10ForAudio(-.3f);s.outputGain=amps::pow10ForAudio(-.38f);
 const float db=drive1981VolumeDecibels(p.volume);
 float amplitude=0.f;
#if defined(__APPLE__) && defined(__aarch64__)
 if(!amps::mac::macLinearGainFromDecibels(db,amplitude))return invalid(c);
#else
 return invalid(c);
#endif
 s.wetMagnitude={amplitude,amplitude,0.f};s.desiredActive=s.currentActive=p.bypassed?0u:1u;
 const float dry=p.bypassed?1.f:0.f,wet=p.bypassed?0.f:1.f;s.dryMix={dry,dry,0.f};s.wetMix={wet,wet,0.f};return true;
}
bool setDrive1981Parameters(Drive1981MonoState& s,const Drive1981Parameters& p,Drive1981NeuralContext& c)noexcept{
 if(!driveNeuralSupported(c))return invalid(c);
 if(c.profile==DriveNeuralProfile::experimentalMacNeural&&!controlsFinite(p))return invalid(c);
 // Existing setters update carriers/gains only; the original producer epoch
 // remains prepare or active callback, not an extra UI-snapshot MLP call.
 setDrive1981Parameters(s,p);return true;
}
bool processDrive1981MonoBlock32(float* audio,Drive1981MonoState& s,Drive1981NeuralContext& c)noexcept{
 if(!driveNeuralSupported(c)||!audio)return invalid(c);
 if(c.profile==DriveNeuralProfile::windowsPe){processDrive1981MonoBlock32(audio,s);return true;}
 std::array<float,32> dry,wet;std::memcpy(dry.data(),audio,sizeof(dry));std::memcpy(wet.data(),audio,sizeof(wet));
 processRingDelayBlock32(dry.data(),s.dryDelay);
 if(s.currentActive==0){if(!processDriveGainBlock32(dry.data(),s.dryMagnitude,c)||!processDriveGainBlock32(dry.data(),s.dryPolarity,c))return false;}
 if(s.currentActive==1){
  for(auto& x:wet)x=s.inputGain*x;
  if(!updateDrive1981Neural({s.drive,s.cut},s.recurrent,c)||!processDrive1981Neural(wet.data(),s.recurrent,c))return false;
  if(!processDriveWetGainBlock32(wet.data(),s.wetMagnitude,c)||!processDriveWetGainBlock32(wet.data(),s.wetPolarity,c))return false;for(auto& x:wet)x=s.outputGain*x;
 }
 if(!processDriveGainBlock32(dry.data(),s.dryMix,c)||!processDriveGainBlock32(wet.data(),s.wetMix,c))return false;
 for(unsigned i=0;i<32;++i)audio[i]=dry[i]+wet[i];
 if(s.currentActive==0&&s.desiredActive==1&&!isFading(s.dryMix)){s.currentActive=1;s.transitioning=0;setGainTarget(s.wetMix,s.mixTiming,1.f);}
 if(s.currentActive==1&&s.desiredActive==0&&!isFading(s.wetMix)){s.currentActive=0;s.transitioning=0;setGainTarget(s.dryMix,s.mixTiming,1.f);}return true;
}
}
